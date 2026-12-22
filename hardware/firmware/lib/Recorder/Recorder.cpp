#include "Recorder.h"
#include "driver/i2s.h"
#include <SPI.h>
#include "Settings.h"
#include "Util.h"
#include "WallClock.h"

Recorder recorder;

void Recorder::initBuffers()
{
  sdMutex_ = xSemaphoreCreateMutex();
  audioBuf_ = xStreamBufferCreate(cfg::BIG_BUF, 1);
  writeBlock_ = cfg::BIG_BLOCK;
  if (!audioBuf_)
  {
    audioBuf_ = xStreamBufferCreate(cfg::SMALL_BUF, 1);
    writeBlock_ = cfg::SMALL_BLOCK;
  }
  Serial.printf("[Node%d] audio buffer %s, free heap %u\n", settings.nodeId(), audioBuf_ ? "ok" : "FAILED", ESP.getFreeHeap());
}

bool Recorder::setupMic()
{
  i2s_config_t i2s = {
      .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
      .sample_rate = cfg::SAMPLE_RATE,
      .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
      .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
      .communication_format = I2S_COMM_FORMAT_STAND_I2S,
      .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
      .dma_buf_count = 8,
      .dma_buf_len = (int)cfg::I2S_SAMPLES,
      .use_apll = false,
      .tx_desc_auto_clear = false,
      .fixed_mclk = 0};
  i2s_pin_config_t pins = {
      .bck_io_num = cfg::MIC_SCK_PIN,
      .ws_io_num = cfg::MIC_WS_PIN,
      .data_out_num = I2S_PIN_NO_CHANGE,
      .data_in_num = cfg::MIC_SD_PIN};
  if (i2s_driver_install(I2S_NUM_0, &i2s, 0, NULL) != ESP_OK)
    return false;
  if (i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK)
    return false;
  i2s_zero_dma_buffer(I2S_NUM_0);
  return true;
}

void Recorder::beginHardware()
{
  const int id = settings.nodeId();
  sdReady_ = SD.begin(cfg::SD_CS_PIN, SPI, 4000000); // 4 MHz: ความเร็วที่ทดสอบแล้วว่าเขียนต่อเนื่องได้
  if (sdReady_)
  {
    uint8_t cardType = SD.cardType();
    const char *typeStr = cardType == CARD_MMC ? "MMC" : cardType == CARD_SD ? "SDSC"
                                                     : cardType == CARD_SDHC ? "SDHC"
                                                                             : "UNKNOWN";
    Serial.printf("[Node%d] SD card type: %s, size: %lluMB, used: %lluMB, free: %lluMB\n", id, typeStr,
                  SD.cardSize() / (1024 * 1024), SD.usedBytes() / (1024 * 1024),
                  (SD.totalBytes() - SD.usedBytes()) / (1024 * 1024));
  }
  else
  {
    Serial.printf("[Node%d] SD.begin() failed — check wiring/CS pin/card seating\n", id);
  }
  micReady_ = setupMic();
  Serial.printf("[Node%d] SD:%s I2S:%s\n", id, sdReady_ ? "OK" : "FAIL", micReady_ ? "OK" : "FAIL");
}

void Recorder::startTasks()
{
  // capture อยู่ core 1 priority สูงกว่า loop() (เว็บ) จะได้อ่านไมค์ทันเสมอ, writer อยู่ core 0 ร่วมกับ WiFi แต่ priority ต่ำกว่า
  xTaskCreatePinnedToCore(captureEntry, "Capture", 4096, this, 4, NULL, 1);
  xTaskCreatePinnedToCore(writerEntry, "Writer", 8192, this, 2, NULL, 0);
}

// --- WAV ---
static void writeLE16(File &f, uint16_t v)
{
  f.write(v & 0xff);
  f.write((v >> 8) & 0xff);
}
static void writeLE32(File &f, uint32_t v)
{
  f.write(v & 0xff);
  f.write((v >> 8) & 0xff);
  f.write((v >> 16) & 0xff);
  f.write((v >> 24) & 0xff);
}
void Recorder::writeWavHeader(File &f, uint32_t dataBytes)
{
  f.seek(0);
  f.write((const uint8_t *)"RIFF", 4);
  writeLE32(f, 36 + dataBytes);
  f.write((const uint8_t *)"WAVE", 4);
  f.write((const uint8_t *)"fmt ", 4);
  writeLE32(f, 16);
  writeLE16(f, 1);
  writeLE16(f, 1);
  writeLE32(f, cfg::SAMPLE_RATE);
  writeLE32(f, cfg::SAMPLE_RATE * 2);
  writeLE16(f, 2);
  writeLE16(f, 16);
  f.write((const uint8_t *)"data", 4);
  writeLE32(f, dataBytes);
}

// --- ไฟล์ ---
bool Recorder::openNextAudioFile()
{
  filePath_ = folder_ + "/audio_" + String(fileIndex_++) + ".wav";
  csvPath_ = folder_ + "/data_" + String(fileIndex_ - 1) + ".csv";
  File csv = SD.open(csvPath_, FILE_WRITE);
  if (csv)
  {
    csv.println("Timestamp_ms,Temperature_C,Humidity_pct,Epoch"); // Epoch = 0 ถ้านาฬิกายังไม่ถูกตั้ง
    csv.close();
  }
  file_ = SD.open(filePath_, FILE_WRITE);
  if (!file_)
    return false;
  wavBytes_ = 0;
  File meta = SD.open(folder_ + "/meta.txt", FILE_APPEND);
  if (meta)
  {
    meta.println("File_" + String(fileIndex_ - 1) + "_start=" + wallClock.iso());
    meta.close();
  }
  writeWavHeader(file_, 0);
  file_.flush(); // ให้ไฟล์ปรากฏในการ์ดตั้งแต่เปิด
  lastFlushMs_ = millis();
  return true;
}

// เขียนเสียงลงไฟล์ปัจจุบัน (เปิดไฟล์ใหม่เมื่อยังไม่มี, ตัดไฟล์ทุก MAX_FILE_SIZE) ต้องถือ lock อยู่แล้ว
bool Recorder::writeAudioImpl(const uint8_t *data, size_t n)
{
  if (!fileOpen_)
  {
    if (!openNextAudioFile())
      return false;
    fileOpen_ = true;
    lastFlushMs_ = millis();
    Serial.println("[Node" + String(settings.nodeId()) + "] Writing: " + filePath_);
  }

  // SD card ทำ internal housekeeping เป็นครั้งคราว ทำให้ write เดี่ยวๆ พลาดชั่วคราวได้ (ไม่ใช่การ์ดเสีย) — retry ก่อนตัดจบ session
  bool ok = false;
  for (int attempt = 0; attempt < 3 && !ok; attempt++)
  {
    if (attempt > 0)
    {
      // write พลาด → close/reopen บังคับให้ driver คำนวณตำแหน่ง/cluster ใหม่ (ทดสอบแล้วว่า retry เฉยๆ ไม่ช่วยหลัง write แรกพัง)
      Serial.println("[Node" + String(settings.nodeId()) + "] SD write retry " + String(attempt) + " (reopen)");
      file_.close();
      // ห้ามใช้ FILE_APPEND: append mode เขียนต่อท้ายเสมอ ทำให้ seek(0) ตอนเขียน header ไม่มีผล
      file_ = SD.open(filePath_, "r+");
      if (!file_ || !file_.seek(44 + wavBytes_))
        break;
    }
    ok = file_.write(data, n) == n;
  }
  if (!ok)
    return false;

  wavBytes_ += n;
  if (millis() - lastFlushMs_ >= cfg::FLUSH_INTERVAL_MS)
  {
    lastFlushMs_ = millis();
    writeWavHeader(file_, wavBytes_);
    file_.seek(44 + wavBytes_); // กลับไปท้ายข้อมูลก่อนเขียนก้อนถัดไป
    file_.flush();              // อัปเดตขนาดไฟล์ใน FAT ด้วย
  }
  if (wavBytes_ >= cfg::MAX_FILE_SIZE)
  {
    writeWavHeader(file_, wavBytes_);
    file_.close();
    Serial.println("Split: opening next file");
    if (!openNextAudioFile())
    {
      fileOpen_ = false;
      return false;
    }
  }
  return true;
}

bool Recorder::writeAudio(const uint8_t *data, size_t n)
{
  if (sdFailed_)
    return false;
  if (writeAudioImpl(data, n))
    return true;
  sdFailed_ = true;
  return false;
}

// เทเสียงที่ค้างใน buffer ลงไฟล์ ต้องถือ lock อยู่แล้ว
void Recorder::drain()
{
  size_t n;
  while ((n = xStreamBufferReceive(audioBuf_, block_, writeBlock_, 0)) > 0)
    if (!writeAudio(block_, n))
    {
      xStreamBufferReset(audioBuf_);
      break;
    }
}

// --- ควบคุมการอัด ---
// Label มาจาก settings.stage() ของ node นี้เสมอ ไม่รับจาก request/broadcast เพราะแต่ละ node อาจอยู่คนละบ่อ/คนละ stage
bool Recorder::start()
{
  if (recording_)
    return true;
  if (!sdReady_ || !micReady_)
    return false;
  if (!lock())
    return false;

  label_ = sanitizeLabel(settings.stage());
  fileIndex_ = 0;
  filePath_ = ""; // writer เปิดไฟล์เมื่อได้เสียงก้อนแรก
  csvPath_ = "";  // กัน logger เขียนทับไฟล์ของ session ก่อนหน้าตอนยังไม่มีไฟล์ใหม่
  const String base = "/node" + String(settings.nodeId()) + "_" + label_ + "_" + (wallClock.isSet() ? wallClock.fileStamp() : String(millis()));
  folder_ = base;
  // ชื่อมีความละเอียดแค่วินาที: ถ้าซ้ำ (Stop แล้ว Record ใหม่ทันที หรือนาฬิกาถอย) ต่อท้ายเลขแทนการทับของเดิม
  for (int dup = 2; SD.exists(folder_) && dup < 100; dup++)
    folder_ = base + "_" + String(dup);
  SD.mkdir(folder_);

  File meta = SD.open(folder_ + "/meta.txt", FILE_WRITE);
  if (meta)
  {
    meta.println("Node=" + String(settings.nodeId()));
    meta.println("Label=" + label_);
    meta.println("Start_ms=" + String(millis()));
    meta.println("Start_time=" + wallClock.iso()); // unset = ยังไม่ได้ซิงก์เวลา เวลาในไฟล์นี้อ้างอิงไม่ได้
    meta.println("Audio=raw");                      // ไม่มี gain/trigger: sample = I2S >> 16
    meta.close();
  }

  fileOpen_ = false;
  sdFailed_ = false;
  // ไมค์เดินอยู่ตลอด DMA จึงมีเสียงเก่าค้างก่อนกด Record ทิ้งไป (capture ยังไม่อ่านตอนนี้ จึงหยุด/เริ่มได้ปลอดภัย)
  i2s_stop(I2S_NUM_0);
  i2s_zero_dma_buffer(I2S_NUM_0);
  i2s_start(I2S_NUM_0);
  xStreamBufferReset(audioBuf_);
  dropped_ = 0;
  lastFlushMs_ = millis();
  startMs_ = millis();
  recording_ = true;
  unlock();
  Serial.println("[Node" + String(settings.nodeId()) + "] Recording started");
  return true;
}

void Recorder::stop()
{
  if (!recording_)
    return;
  if (!lock())
    return;
  if (!recording_) // stop อีกตัวมาถึงก่อนระหว่างรอ lock
  {
    unlock();
    return;
  }
  recording_ = false;
  drain(); // เสียงที่ค้างใน buffer ต้องลงไฟล์ก่อนปิด
  if (fileOpen_)
  {
    writeWavHeader(file_, wavBytes_);
    file_.close();
    fileOpen_ = false;
  }
  File meta = SD.open(folder_ + "/meta.txt", FILE_APPEND);
  if (meta)
  {
    meta.println("End_ms=" + String(millis()));
    meta.println("End_time=" + wallClock.iso());
    meta.println("DroppedBytes=" + String(dropped_));
    meta.close();
  }
  unlock();
  Serial.println("[Node" + String(settings.nodeId()) + "] Stopped");
}

void Recorder::service()
{
  if (startAt_ && wallClock.isSet() && wallClock.now() >= startAt_)
  {
    startAt_ = 0;
    start();
  }
  if (stopAt_ && wallClock.isSet() && wallClock.now() >= stopAt_)
  {
    stopAt_ = 0;
    stop();
  }
}

void Recorder::logEnvironment(float temp, float hum)
{
  if (!cfg::DHT_SD_LOGGING || !recording_ || !sdReady_ || csvPath_.length() == 0 || !lock())
    return;
  File f = SD.open(csvPath_, FILE_APPEND);
  if (f)
  {
    f.printf("%lu,%.2f,%.2f,%lu\n", millis(), temp, hum, wallClock.epochOrZero());
    f.close();
  }
  unlock();
}

// --- tasks ---
void Recorder::captureLoop()
{
  for (;;)
  {
    if (!recording_)
    {
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    size_t bytesRead = 0;
    if (i2s_read(I2S_NUM_0, i2sRaw_, sizeof(i2sRaw_), &bytesRead, portMAX_DELAY) != ESP_OK || bytesRead == 0)
      continue;
    const size_t samples = bytesRead / sizeof(i2sRaw_[0]);
    float sumSq = 0.0f;
    for (size_t i = 0; i < samples; i++)
    {
      pcm_[i] = static_cast<int16_t>(i2sRaw_[i] >> 16);
      sumSq += (float)pcm_[i] * pcm_[i];
    }
    rms_ = sqrtf(sumSq / samples);
    if (!recording_) // Stop อาจมาระหว่างที่ i2s_read ยัง block อยู่
      continue;
    const size_t bytes = samples * sizeof(pcm_[0]);
    const size_t sent = xStreamBufferSend(audioBuf_, pcm_, bytes, 0);
    if (sent < bytes)
      dropped_ += bytes - sent;
  }
}

void Recorder::writerLoop()
{
  for (;;)
  {
    vTaskDelay(pdMS_TO_TICKS(100));
    if (xStreamBufferBytesAvailable(audioBuf_) < writeBlock_)
      continue;
    if (!lock())
      continue;
    bool ok = true;
    while (ok && recording_ && xStreamBufferBytesAvailable(audioBuf_) >= writeBlock_)
    {
      size_t n = xStreamBufferReceive(audioBuf_, block_, writeBlock_, 0);
      ok = writeAudio(block_, n);
    }
    unlock();
    if (!ok)
    {
      Serial.println("SD write failed, stopping");
      stop();
    }
  }
}
