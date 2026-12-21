#include <Arduino.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <SD.h>
#include <SPI.h>
#include <WebServer.h>
#include <WiFi.h>
#include "driver/i2s.h"
#include <DHT.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <Preferences.h>
#include <Update.h>

namespace
{
  // ==========================================
  // Config — เปลี่ยนก่อน flash แต่ละ node
  // ==========================================
  constexpr bool IS_MAIN_NODE = true;  // false สำหรับ secondary
  constexpr int NODE_ID = 0;           // 0 = main, 1, 2 = secondary

  // Growth stage ของบ่อที่ node นี้ติดตั้งอยู่ (1 บ่อ = 1 stage) — เลือก/แก้ได้ผ่านหน้าเว็บของ node นั้นๆ
  // โดยไม่ต้อง reflash (เก็บใน NVS ผ่าน Preferences) ค่านี้คือ default ตอน flash ครั้งแรกเท่านั้น
  // ใช้เลข 1-4 แทนชื่อ stage ไปก่อน เพราะ taxonomy ยัง unconfirmed จากผู้เชี่ยวชาญ
  constexpr char DEFAULT_STAGE_LABEL[] = "background";
  constexpr const char *STAGE_OPTIONS[] = {"background", "1", "2", "3", "4"};
  constexpr size_t STAGE_OPTIONS_COUNT = 5;

  // --- Pins ---
  constexpr int MIC_WS_PIN = 42;
  constexpr int MIC_SCK_PIN = 41;
  constexpr int MIC_SD_PIN = 40;
  constexpr int SD_CS_PIN = 10;
  constexpr int DHT_PIN = 14;
  constexpr bool DHT_ENABLED = true;
  constexpr bool DHT_SD_LOGGING = true; // ปิดชั่วคราวเพื่อแยกปัญหาว่าการเปิดไฟล์ CSV แทรกกลางไฟล์เสียงที่กำลังเขียน ทำให้ write fail หรือเปล่า
  DHT dht(DHT_PIN, DHT11);

  // --- Audio ---
  constexpr uint32_t SAMPLE_RATE = 22050; // ตรงกับ Python pipeline (sr=22050)
  constexpr size_t I2S_SAMPLES = 1024;
  constexpr uint32_t MAX_FILE_SIZE = 100UL * 1024 * 1024;

  // --- WiFi ---
  constexpr char AP_SSID[] = "Cricket-Audio";
  constexpr char AP_PASSWORD[] = "12345678";
  constexpr char MAIN_NODE_IP[] = "192.168.4.1";

  // --- Multi-node (main only) ---
  constexpr int MAX_SECONDARY = 2;
  String secondaryIPs[MAX_SECONDARY];   // index = NODE_ID - 1
  String secondaryStage[MAX_SECONDARY]; // stage ล่าสุดที่ secondary push มา
  float secondaryTemp[MAX_SECONDARY] = {0};
  float secondaryHumidity[MAX_SECONDARY] = {0};
  bool secondaryRecording[MAX_SECONDARY] = {false};
  bool secondarySdReady[MAX_SECONDARY] = {false};
  int secondaryCount = 0;

  // --- State ---
  WebServer server(80);
  File recordingFile;
  String currentFolder;
  String recordingPath;
  String dhtLogPath;
  String recordingLabel = "default";
  Preferences stagePrefs;
  String currentStageLabel;          // stage ปัจจุบันของ node นี้ โหลดจาก NVS ตอน boot, แก้ผ่าน /stage/set
  volatile bool isRecording = false; // session ทั้งหมด (ตั้งแต่กด start ถึง stop) ไม่ใช่แค่ตอนกำลังเขียนไฟล์
  volatile bool burstActive = false; // true ตอนมีไฟล์เสียงเปิดเขียนอยู่
  bool sdReady = false;
  bool i2sReady = false;
  uint32_t wavDataBytes = 0;
  int audioFileIndex = 0;
  uint32_t recordStartMs = 0;
  uint32_t lastFlushMs = 0;
  constexpr uint32_t FLUSH_INTERVAL_MS = 10000; // แบตหมด/ไฟดับ จะเสียเสียงไม่เกินช่วงนี้
  SemaphoreHandle_t sdMutex;

  unsigned long lastDhtReadTime = 0;
  constexpr unsigned long DHT_INTERVAL = 10000;
  float lastTemperature = 0.0f;
  float lastHumidity = 0.0f;
  float lastRms = 0.0f; // ค่า RMS ล่าสุดจาก audioTask ใช้โชว์กราฟระดับเสียง

  // --- History สำหรับกราฟบนเว็บ ---
  // Temp/Humidity เปลี่ยนช้า เก็บทุก 10s ย้อนหลัง ~15 นาที
  constexpr size_t ENV_HISTORY_LEN = 90;
  constexpr unsigned long ENV_HISTORY_INTERVAL = 10000;
  unsigned long lastEnvHistoryPushMs = 0;
  float tempHistory[ENV_HISTORY_LEN] = {0};
  float humidityHistory[ENV_HISTORY_LEN] = {0};
  size_t envHistoryIdx = 0;
  size_t envHistoryFilled = 0;

  // เสียงเปลี่ยนเร็วกว่ามาก เก็บทุก 1s ย้อนหลัง ~5 นาที ให้กราฟดู real-time กว่า
  constexpr size_t RMS_HISTORY_LEN = 300;
  constexpr unsigned long RMS_HISTORY_INTERVAL = 1000;
  unsigned long lastRmsHistoryPushMs = 0;
  float rmsHistory[RMS_HISTORY_LEN] = {0};
  size_t rmsHistoryIdx = 0;
  size_t rmsHistoryFilled = 0;

  void pushEnvHistory()
  {
    tempHistory[envHistoryIdx] = lastTemperature;
    humidityHistory[envHistoryIdx] = lastHumidity;
    envHistoryIdx = (envHistoryIdx + 1) % ENV_HISTORY_LEN;
    if (envHistoryFilled < ENV_HISTORY_LEN)
      envHistoryFilled++;
  }

  void pushRmsHistory()
  {
    rmsHistory[rmsHistoryIdx] = lastRms;
    rmsHistoryIdx = (rmsHistoryIdx + 1) % RMS_HISTORY_LEN;
    if (rmsHistoryFilled < RMS_HISTORY_LEN)
      rmsHistoryFilled++;
  }

  int32_t i2sRaw[I2S_SAMPLES];
  int16_t pcmBuffer[I2S_SAMPLES];

  // --- WAV Helpers ---
  void writeLE16(File &f, uint16_t v)
  {
    f.write(v & 0xff);
    f.write((v >> 8) & 0xff);
  }
  void writeLE32(File &f, uint32_t v)
  {
    f.write(v & 0xff);
    f.write((v >> 8) & 0xff);
    f.write((v >> 16) & 0xff);
    f.write((v >> 24) & 0xff);
  }
  void writeWavHeader(File &f, uint32_t dataBytes)
  {
    f.seek(0);
    f.write((const uint8_t *)"RIFF", 4);
    writeLE32(f, 36 + dataBytes);
    f.write((const uint8_t *)"WAVE", 4);
    f.write((const uint8_t *)"fmt ", 4);
    writeLE32(f, 16);
    writeLE16(f, 1);
    writeLE16(f, 1);
    writeLE32(f, SAMPLE_RATE);
    writeLE32(f, SAMPLE_RATE * 2);
    writeLE16(f, 2);
    writeLE16(f, 16);
    f.write((const uint8_t *)"data", 4);
    writeLE32(f, dataBytes);
  }

  String sanitizeLabel(const String &label)
  {
    String s = label;
    s.replace(' ', '_');
    s.replace('/', '_');
    s.replace('\\', '_');
    return s.length() == 0 ? "default" : s;
  }

  String makeAudioPath() { return currentFolder + "/audio_" + String(audioFileIndex++) + ".wav"; }
  String makeDhtPath() { return currentFolder + "/data_" + String(audioFileIndex - 1) + ".csv"; }

  bool openNextAudioFile()
  {
    recordingPath = makeAudioPath();
    dhtLogPath = makeDhtPath();
    File dhtF = SD.open(dhtLogPath, FILE_WRITE);
    if (dhtF)
    {
      dhtF.println("Timestamp_ms,Temperature_C,Humidity_pct");
      dhtF.close();
    }
    recordingFile = SD.open(recordingPath, FILE_WRITE);
    if (!recordingFile)
      return false;
    wavDataBytes = 0;
    writeWavHeader(recordingFile, 0);
    recordingFile.flush(); // ให้ไฟล์ปรากฏในการ์ดตั้งแต่เปิด
    lastFlushMs = millis();
    return true;
  }

  // --- Recording Control ---
  // Label มาจาก currentStageLabel ของ node นี้เสมอ (ตั้งผ่าน /stage/set) ไม่รับ label จาก request/broadcast
  // เพราะแต่ละ node อาจอยู่คนละบ่อ/คนละ stage กัน
  bool startRecording()
  {
    if (isRecording)
      return true;
    if (!sdReady || !i2sReady)
      return false;

    if (xSemaphoreTake(sdMutex, portMAX_DELAY) != pdTRUE)
      return false;

    recordingLabel = sanitizeLabel(currentStageLabel);
    audioFileIndex = 0;
    recordingPath = ""; // audioTask เปิดไฟล์เมื่อได้ chunk แรก
    dhtLogPath = "";    // กัน DHT logger เขียนทับไฟล์ของ session ก่อนหน้าตอนยังไม่มีไฟล์ใหม่
    currentFolder = "/node" + String(NODE_ID) + "_" + recordingLabel + "_" + String(millis());
    SD.mkdir(currentFolder);

    File meta = SD.open(currentFolder + "/meta.txt", FILE_WRITE);
    if (meta)
    {
      meta.println("Node=" + String(NODE_ID));
      meta.println("Label=" + recordingLabel);
      meta.println("Start_ms=" + String(millis()));
      meta.println("Audio=raw"); // ไม่มี gain/trigger: sample = I2S >> 16
      meta.close();
    }

    burstActive = false;
    recordStartMs = millis();
    isRecording = true;
    xSemaphoreGive(sdMutex);
    Serial.println("[Node" + String(NODE_ID) + "] Recording started");
    return true;
  }

  void stopRecording()
  {
    if (!isRecording)
      return;
    if (xSemaphoreTake(sdMutex, portMAX_DELAY) != pdTRUE)
      return;
    isRecording = false;
    if (burstActive)
    {
      writeWavHeader(recordingFile, wavDataBytes);
      recordingFile.close();
      burstActive = false;
    }
    File meta = SD.open(currentFolder + "/meta.txt", FILE_APPEND);
    if (meta)
    {
      meta.println("End_ms=" + String(millis()));
      meta.close();
    }
    xSemaphoreGive(sdMutex);
    Serial.println("[Node" + String(NODE_ID) + "] Stopped");
  }

  // --- Audio Task (Core 0) ---
  // อัดต่อเนื่องแบบ raw ตั้งแต่ start จนถึง stop
  void recordAudioChunk()
  {
    if (!isRecording)
      return;
    size_t bytesRead = 0;
    if (i2s_read(I2S_NUM_0, i2sRaw, sizeof(i2sRaw), &bytesRead, portMAX_DELAY) != ESP_OK || bytesRead == 0)
      return;

    const size_t samplesRead = bytesRead / sizeof(i2sRaw[0]);
    float sumSq = 0.0f;
    for (size_t i = 0; i < samplesRead; i++)
    {
      pcmBuffer[i] = static_cast<int16_t>(i2sRaw[i] >> 16);
      sumSq += (float)pcmBuffer[i] * pcmBuffer[i];
    }

    float rms = sqrtf(sumSq / samplesRead);
    lastRms = rms;

    const size_t bytesToWrite = samplesRead * sizeof(pcmBuffer[0]);

    if (xSemaphoreTake(sdMutex, portMAX_DELAY) != pdTRUE)
      return;
    if (!isRecording) // Stop อาจมาระหว่างที่ i2s_read ยัง block อยู่
    {
      xSemaphoreGive(sdMutex);
      return;
    }

    if (!burstActive)
    {
      if (!openNextAudioFile())
      {
        xSemaphoreGive(sdMutex);
        return;
      }
      burstActive = true;
      Serial.println("[Node" + String(NODE_ID) + "] Writing: " + recordingPath);
    }

    // SD card ทำ internal housekeeping เป็นครั้งคราว ทำให้ write เดี่ยวๆ พลาดชั่วคราวได้ (ไม่ใช่การ์ดเสียจริง) — retry ก่อนตัดจบ session
    bool writeOk = false;
    for (int attempt = 0; attempt < 3 && !writeOk; attempt++)
    {
      if (attempt > 0)
      {
        // write พลาด → close/reopen แบบ append บังคับให้ driver คำนวณตำแหน่ง/cluster ใหม่ แทนที่จะ retry
        // ตำแหน่งเดิมที่ state อาจค้างเพี้ยนอยู่ (ทดสอบแล้วว่า retry เฉยๆ ไม่ช่วยหลัง write แรกพัง)
        Serial.println("[Node" + String(NODE_ID) + "] SD write retry " + String(attempt) + " (reopen)");
        recordingFile.close();
        // ห้ามใช้ FILE_APPEND: append mode เขียนต่อท้ายเสมอ ทำให้ seek(0) ตอนเขียน header ไม่มีผล
        recordingFile = SD.open(recordingPath, "r+");
        if (!recordingFile || !recordingFile.seek(44 + wavDataBytes))
          break;
      }
      writeOk = recordingFile.write(reinterpret_cast<uint8_t *>(pcmBuffer), bytesToWrite) == bytesToWrite;
    }
    if (!writeOk)
    {
      Serial.println("SD write failed, stopping");
      xSemaphoreGive(sdMutex);
      stopRecording();
      return;
    }

    wavDataBytes += bytesToWrite;
    if (millis() - lastFlushMs >= FLUSH_INTERVAL_MS)
    {
      lastFlushMs = millis();
      writeWavHeader(recordingFile, wavDataBytes);
      recordingFile.seek(44 + wavDataBytes); // กลับไปท้ายข้อมูลก่อนเขียน chunk ถัดไป
      recordingFile.flush();                 // อัปเดตขนาดไฟล์ใน FAT ด้วย
    }
    if (wavDataBytes >= MAX_FILE_SIZE)
    {
      writeWavHeader(recordingFile, wavDataBytes);
      recordingFile.close();
      Serial.println("Split: opening next file");
      if (!openNextAudioFile())
      {
        burstActive = false;
        isRecording = false;
      }
    }
    xSemaphoreGive(sdMutex);
  }

  // Debug: เขียนข้อมูลปลอมลง SD รัวๆ จังหวะเดียวกับตอนอัดจริง แต่ไม่แตะ I2S เลย — ใช้แยกว่าปัญหาเกิดจาก
  // I2S ชนกับ SPI ตอนทำงานพร้อมกัน หรือ SD เขียนต่อเนื่องหนักๆ ไม่ไหวเองล้วนๆ (เปิดใช้ผ่าน TEST_SD_ONLY)
  constexpr bool TEST_SD_ONLY = false;
  void testSdOnlyTask(void *)
  {
    if (!sdReady)
    {
      Serial.println("[TEST] SD not ready, aborting test");
      vTaskDelete(NULL);
    }
    SD.remove("/sdtest.bin");
    File f = SD.open("/sdtest.bin", FILE_WRITE);
    if (!f)
    {
      Serial.println("[TEST] open failed");
      vTaskDelete(NULL);
    }

    memset(pcmBuffer, 0xAA, sizeof(pcmBuffer));
    uint32_t writes = 0, fails = 0, recovered = 0;
    uint32_t startMs = millis();
    while (millis() - startMs < 60000) // ทดสอบ 60 วิ
    {
      bool ok = f.write(reinterpret_cast<uint8_t *>(pcmBuffer), sizeof(pcmBuffer)) == sizeof(pcmBuffer);
      writes++;
      if (!ok)
      {
        fails++;
        // write พลาด → close/reopen แบบ append บังคับให้ driver คำนวณตำแหน่ง/cluster ใหม่ แล้วลองอีกที
        f.close();
        f = SD.open("/sdtest.bin", FILE_APPEND);
        bool ok2 = f && f.write(reinterpret_cast<uint8_t *>(pcmBuffer), sizeof(pcmBuffer)) == sizeof(pcmBuffer);
        if (ok2)
          recovered++;
        Serial.printf("[TEST] write #%u failed (fail count: %u, recovered: %s)\n", writes, fails, ok2 ? "yes" : "no");
      }
      vTaskDelay(46 / portTICK_PERIOD_MS); // เลียนแบบจังหวะ i2s chunk จริง (~1024 samples @ 22050Hz)
    }
    Serial.printf("[TEST] Recovered %u / %u fails via reopen\n", recovered, fails);
    f.close();
    Serial.printf("[TEST] Done: %u writes, %u fails\n", writes, fails);
    vTaskDelete(NULL);
  }

  void audioTask(void *)
  {
    for (;;)
    {
      recordAudioChunk();
      vTaskDelay(1);
    }
  }

  // --- Multi-node Broadcast (Main only) ---
  void broadcastToSecondaries(const String &path)
  {
    for (int i = 0; i < secondaryCount; i++)
    {
      HTTPClient http;
      String url = "http://" + secondaryIPs[i] + path;
      http.begin(url);
      http.setConnectTimeout(2000);
      http.setTimeout(2000);
      int code = http.GET();
      Serial.println("Sync -> " + url + " [" + String(code) + "]");
      http.end();
    }
  }

  // --- Web Handlers ---
  void sendJsonStatus()
  {
    String ip = IS_MAIN_NODE ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
    String json = "{";
    json += "\"recording\":" + String(isRecording ? "true" : "false") + ",";
    json += "\"bursting\":" + String(burstActive ? "true" : "false") + ",";
    json += "\"elapsedMs\":" + String(isRecording ? millis() - recordStartMs : 0) + ",";
    json += "\"file\":\"" + recordingPath + "\",";
    json += "\"bytes\":" + String(wavDataBytes) + ",";
    json += "\"ip\":\"" + ip + "\",";
    json += "\"sdReady\":" + String(sdReady ? "true" : "false") + ",";
    json += "\"i2sReady\":" + String(i2sReady ? "true" : "false") + ",";
    json += "\"label\":\"" + recordingLabel + "\",";
    json += "\"stage\":\"" + currentStageLabel + "\",";
    json += "\"temp\":" + String(lastTemperature, 1) + ",";
    json += "\"humidity\":" + String(lastHumidity, 1) + ",";
    json += "\"node\":" + String(NODE_ID) + ",";
    json += "\"isMain\":" + String(IS_MAIN_NODE ? "true" : "false") + ",";
    json += "\"nodes\":" + String(secondaryCount + 1) + ",";
    json += "\"secondaries\":[";
    for (int i = 0; i < secondaryCount; i++)
    {
      if (i > 0)
        json += ",";
      json += "{\"node\":" + String(i + 1) +
              ",\"ip\":\"" + secondaryIPs[i] + "\"" +
              ",\"stage\":\"" + secondaryStage[i] + "\"" +
              ",\"temp\":" + String(secondaryTemp[i], 1) +
              ",\"humidity\":" + String(secondaryHumidity[i], 1) +
              ",\"recording\":" + String(secondaryRecording[i] ? "true" : "false") +
              ",\"sdReady\":" + String(secondarySdReady[i] ? "true" : "false") +
              "}";
    }
    json += "]}";
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", json);
  }

  // History สำหรับวาดกราฟ (~15 นาทีย้อนหลัง) — เรียงจากเก่าไปใหม่
  void handleHistory()
  {
    String json = "{\"temp\":[";
    size_t envStart = (envHistoryFilled < ENV_HISTORY_LEN) ? 0 : envHistoryIdx;
    for (size_t n = 0; n < envHistoryFilled; n++)
    {
      if (n > 0)
        json += ",";
      json += String(tempHistory[(envStart + n) % ENV_HISTORY_LEN], 1);
    }
    json += "],\"humidity\":[";
    for (size_t n = 0; n < envHistoryFilled; n++)
    {
      if (n > 0)
        json += ",";
      json += String(humidityHistory[(envStart + n) % ENV_HISTORY_LEN], 1);
    }
    json += "],\"rms\":[";
    size_t rmsStart = (rmsHistoryFilled < RMS_HISTORY_LEN) ? 0 : rmsHistoryIdx;
    for (size_t n = 0; n < rmsHistoryFilled; n++)
    {
      if (n > 0)
        json += ",";
      json += String(rmsHistory[(rmsStart + n) % RMS_HISTORY_LEN], 0);
    }
    json += "],\"envIntervalMs\":" + String(ENV_HISTORY_INTERVAL) +
            ",\"rmsIntervalMs\":" + String(RMS_HISTORY_INTERVAL) + "}";
    // เปิด CORS เพราะหน้า dashboard ของ main จะ fetch /history ของ secondary ข้าม IP โดยตรง (ไม่ผ่าน proxy)
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", json);
  }

  // Main node: start own recording then broadcast to secondaries
  void handleStart()
  {
    startRecording();
    if (IS_MAIN_NODE)
      broadcastToSecondaries("/sync/start");
    sendJsonStatus();
  }

  // Main node: stop own recording then broadcast to secondaries
  void handleStop()
  {
    stopRecording();
    if (IS_MAIN_NODE)
      broadcastToSecondaries("/sync/stop");
    sendJsonStatus();
  }

  // Secondary nodes: called by main via broadcast — ใช้ currentStageLabel ของตัวเอง ไม่รับ label จาก main
  void handleSyncStart()
  {
    startRecording();
    sendJsonStatus();
  }
  void handleSyncStop()
  {
    stopRecording();
    sendJsonStatus();
  }

  // Main node: secondary calls this on boot (and on reconnect) to register its IP
  void handleRegister()
  {
    if (!server.hasArg("ip") || !server.hasArg("node"))
    {
      server.send(400, "text/plain", "Missing ip or node");
      return;
    }
    String ip = server.arg("ip");
    int nid = server.arg("node").toInt();
    if (nid < 1 || nid > MAX_SECONDARY)
    {
      server.send(400, "text/plain", "Invalid node");
      return;
    }

    int slot = nid - 1;
    if (secondaryIPs[slot] != ip)
    {
      secondaryIPs[slot] = ip;
      if (slot >= secondaryCount)
        secondaryCount = slot + 1;
      Serial.println("Registered node" + String(nid) + " -> " + ip);
    }
    server.send(200, "text/plain", "OK");
  }

  // Main node: secondary push stage/temp/humidity ของตัวเองมาให้ periodically (ทุก DHT_INTERVAL)
  void handleNodeStatus()
  {
    if (!server.hasArg("node"))
    {
      server.send(400, "text/plain", "Missing node");
      return;
    }
    int nid = server.arg("node").toInt();
    if (nid < 1 || nid > MAX_SECONDARY)
    {
      server.send(400, "text/plain", "Invalid node");
      return;
    }

    int slot = nid - 1;
    if (server.hasArg("stage"))
      secondaryStage[slot] = sanitizeLabel(server.arg("stage"));
    if (server.hasArg("temp"))
      secondaryTemp[slot] = server.arg("temp").toFloat();
    if (server.hasArg("humidity"))
      secondaryHumidity[slot] = server.arg("humidity").toFloat();
    if (server.hasArg("recording"))
      secondaryRecording[slot] = server.arg("recording") == "1";
    if (server.hasArg("sdReady"))
      secondarySdReady[slot] = server.arg("sdReady") == "1";
    server.send(200, "text/plain", "OK");
  }

  // ทุก node: ดู/แก้ growth stage ของบ่อที่ node นี้ติดตั้งอยู่ — เก็บใน NVS ไม่ต้อง reflash
  void handleGetStage()
  {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", "{\"stage\":\"" + currentStageLabel + "\"}");
  }

  void handleSetStage()
  {
    if (!server.hasArg("value"))
    {
      server.send(400, "text/plain", "Missing value");
      return;
    }
    String value = sanitizeLabel(server.arg("value"));

    bool valid = false;
    for (size_t i = 0; i < STAGE_OPTIONS_COUNT; i++)
      if (value == STAGE_OPTIONS[i])
      {
        valid = true;
        break;
      }
    if (!valid)
    {
      server.send(400, "text/plain", "Unknown stage value");
      return;
    }

    currentStageLabel = value;
    stagePrefs.putString("stage", currentStageLabel);
    Serial.println("[Node" + String(NODE_ID) + "] Stage set to: " + currentStageLabel);
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", "{\"stage\":\"" + currentStageLabel + "\"}");
  }

  void handleFiles()
  {
    String json = "[";
    bool first = true;
    if (sdReady && xSemaphoreTake(sdMutex, portMAX_DELAY) == pdTRUE)
    {
      File root = SD.open("/");
      File folder = root.openNextFile();
      while (folder)
      {
        if (folder.isDirectory())
        {
          File file = folder.openNextFile();
          while (file)
          {
            if (!first)
              json += ",";
            json += "{\"name\":\"/" + String(folder.name()) + "/" + String(file.name()) + "\",\"size\":" + String(file.size()) + "}";
            first = false;
            file = folder.openNextFile();
          }
        }
        folder = root.openNextFile();
      }
      xSemaphoreGive(sdMutex);
    }
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", json + "]");
  }

  // ส่งแค่ 30 วินาทีแรก: ไฟล์เต็ม 100MB จะทำให้ web server ค้างหลายนาที — ต้องถือ sdMutex อยู่แล้วตอนเรียก
  void sendWavPreview(File &f)
  {
    uint8_t buf[1024];
    if (f.read(buf, 44) != 44)
    {
      server.send(404, "text/plain", "Not a WAV file");
      return;
    }
    uint32_t left = min<uint32_t>(f.size() - 44, 30 * SAMPLE_RATE * 2);
    for (int i = 0; i < 4; i++)
    {
      buf[4 + i] = (36 + left) >> (8 * i);
      buf[40 + i] = left >> (8 * i);
    }
    server.setContentLength(44 + left);
    server.send(200, "audio/wav", "");
    server.sendContent(reinterpret_cast<const char *>(buf), 44);
    while (left > 0 && server.client().connected())
    {
      int n = f.read(buf, min<uint32_t>(left, sizeof(buf)));
      if (n <= 0)
        break;
      server.sendContent(reinterpret_cast<const char *>(buf), n);
      left -= n;
    }
  }

  // ลบไฟล์เดียว และลบโฟลเดอร์ session เมื่อว่างแล้ว
  void handleDelete()
  {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    String path = server.arg("file");
    if (!path.startsWith("/node") || path.indexOf("..") >= 0)
    {
      server.send(400, "text/plain", "Bad file name");
      return;
    }
    if (!sdReady || xSemaphoreTake(sdMutex, portMAX_DELAY) != pdTRUE)
    {
      server.send(503, "text/plain", "SD not mounted");
      return;
    }
    if (isRecording) // เช็คตอนถือ mutex แล้ว กัน start แทรกระหว่างเช็คกับลบ
    {
      xSemaphoreGive(sdMutex);
      server.send(409, "text/plain", "Stop recording first");
      return;
    }
    bool ok = SD.remove(path);
    if (ok)
      SD.rmdir(path.substring(0, path.lastIndexOf('/'))); // ไม่สำเร็จเองถ้ายังมีไฟล์อยู่
    xSemaphoreGive(sdMutex);
    server.send(ok ? 200 : 404, "text/plain", ok ? "OK" : "Not found");
  }

  void handleDownload()
  {
    if (!server.hasArg("file"))
    {
      server.send(400, "text/plain", "Missing file param");
      return;
    }
    if (!sdReady)
    {
      server.send(503, "text/plain", "SD not mounted");
      return;
    }
    String path = server.arg("file");
    if (!path.startsWith("/"))
      path = "/" + path;
    if (xSemaphoreTake(sdMutex, portMAX_DELAY) == pdTRUE)
    {
      File f = SD.open(path, FILE_READ);
      if (!f)
      {
        xSemaphoreGive(sdMutex);
        server.send(404, "text/plain", "Not found");
        return;
      }
      server.sendHeader("Access-Control-Allow-Origin", "*"); // หน้าเว็บ main fetch ไฟล์ของ secondary มาเล่น
      if (server.hasArg("preview"))
        sendWavPreview(f);
      else
        server.streamFile(f, "application/octet-stream");
      f.close();
      xSemaphoreGive(sdMutex);
    }
  }

  // OTA firmware update ผ่านหน้าเว็บ (อัป .bin ที่ build มาจาก `pio run` ตรงๆ ไม่ต้องเสียบ USB)
  // ปฏิเสธถ้ากำลังอัดเสียงอยู่ เพราะ Update.write() แย่ง flash bandwidth กับ SD write ต่อเนื่อง เสี่ยงไฟล์เสีย
  void handleUpdateResult()
  {
    server.sendHeader("Connection", "close");
    server.sendHeader("Access-Control-Allow-Origin", "*");
    if (isRecording)
    {
      Update.abort(); // ไม่งั้น Update.begin() รอบหน้าจะปฏิเสธจนกว่าจะ reboot
      server.send(409, "text/plain", "Rejected: recording in progress, stop first");
      return;
    }
    server.send(200, "text/plain", Update.hasError() ? "FAIL" : "OK -- rebooting...");
    delay(500);
    ESP.restart();
  }

  void handleUpdateUpload()
  {
    HTTPUpload &upload = server.upload();
    if (upload.status == UPLOAD_FILE_START)
    {
      if (isRecording)
      {
        Serial.println("[Node" + String(NODE_ID) + "] OTA rejected: recording in progress");
        return;
      }
      Serial.println("[Node" + String(NODE_ID) + "] OTA start: " + upload.filename);
      if (!Update.begin(UPDATE_SIZE_UNKNOWN))
        Update.printError(Serial);
    }
    else if (upload.status == UPLOAD_FILE_WRITE)
    {
      if (isRecording)
        return;
      if (Update.write(upload.buf, upload.currentSize) != upload.currentSize)
        Update.printError(Serial);
    }
    else if (upload.status == UPLOAD_FILE_END)
    {
      if (isRecording)
        return;
      if (Update.end(true))
        Serial.println("[Node" + String(NODE_ID) + "] OTA success: " + String(upload.totalSize) + " bytes");
      else
        Update.printError(Serial);
    }
  }

  void handleIndex()
  {
    static const char page[] PROGMEM = R"HTML(
<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<meta name="color-scheme" content="light dark">
<script>
try { document.querySelector('meta[name="color-scheme"]').content = localStorage.getItem('color-scheme') || 'light dark'; } catch (e) {}
</script>
<title>Cricket recorder</title>
<style>
@font-face {
  font-family: "JetBrains Mono";
  src: url(data:font/woff2;base64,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) format("woff2");
  font-weight: 100 800;
  font-style: normal;
  font-display: block;
  unicode-range: U+0020-007E, U+00A0, U+00B0, U+00D7, U+2013-2014, U+2022, U+2026;
}
:root{--base:#E6E9E8;--surface:#F6F7F6;--ink:#1D2225;--muted:#586166;--line:#C6CCCA;--tally:#C9281D;--tally-ink:#fff;--ok:#2A7548;--warn:#8F5B0A;--warn-bg:#F6E7C8;--vf:#0E1214;--vf-ink:#F2F4F3;--focus:#1F5FD1;--small:.8125rem}
@media (prefers-color-scheme:dark){:root{--base:#161B1D;--surface:#1F2528;--ink:#E5E9E7;--muted:#9AA3A7;--line:#343D41;--tally:#F0483C;--tally-ink:#1A0503;--ok:#63C08A;--warn:#E7AE52;--warn-bg:#3A2C12;--focus:#7FA8FF}}
/* theme button pins a scheme by rewriting the meta tag */
:root:has(meta[content="light"]){color-scheme:light;--base:#E6E9E8;--surface:#F6F7F6;--ink:#1D2225;--muted:#586166;--line:#C6CCCA;--tally:#C9281D;--tally-ink:#fff;--ok:#2A7548;--warn:#8F5B0A;--warn-bg:#F6E7C8;--focus:#1F5FD1}
:root:has(meta[content="dark"]){color-scheme:dark;--base:#161B1D;--surface:#1F2528;--ink:#E5E9E7;--muted:#9AA3A7;--line:#343D41;--tally:#F0483C;--tally-ink:#1A0503;--ok:#63C08A;--warn:#E7AE52;--warn-bg:#3A2C12;--focus:#7FA8FF}
*{box-sizing:border-box}
[hidden]{display:none!important}
body{margin:0;background:var(--base);color:var(--ink);font:1rem/1.6 "JetBrains Mono",ui-monospace,Menlo,Consolas,monospace;font-variant-numeric:tabular-nums}
button,select,input{font:inherit;color:inherit}
:focus-visible{outline:3px solid var(--focus);outline-offset:2px}
.app{display:grid;gap:1rem;max-width:80rem;margin:0 auto;padding:.75rem 1rem 2rem;align-items:start}
.col{display:grid;gap:1rem;min-width:0}
@media (max-width:899px){.head{order:-2}.col:last-child{order:-1}}
@media (min-width:900px){.app{grid-template-columns:minmax(0,1fr) minmax(22rem,28rem);align-items:stretch}.col{grid-template-rows:auto 1fr}.head{grid-column:1/-1}}
.head{display:flex;flex-wrap:wrap;align-items:center;gap:.5rem 1rem}
h1{margin:0;font-size:1.25rem}
h2{margin:0 0 .5rem;font-size:1rem}
.conn{margin-left:auto;color:var(--muted);font-size:var(--small)}
.conn::before{content:"";display:inline-block;width:.55rem;height:.55rem;border-radius:50%;background:var(--ok);margin-right:.4rem}
.conn[data-state=off]::before{background:var(--muted)}
.btn{min-height:2.5rem;padding:0 .85rem;border:1px solid var(--line);border-radius:.75rem;background:var(--base);font-size:var(--small);cursor:pointer}
.btn:hover{border-color:var(--muted)}
.btn:disabled{opacity:.4;cursor:not-allowed}
.scope canvas{color:#9AA3A7}
.scope{margin:0;position:relative;aspect-ratio:16/9;background:var(--vf);color:var(--vf-ink);border-radius:.375rem;overflow:hidden;outline:0 solid var(--tally);transition:outline-width .16s ease-out}
body[data-rec=on] .scope{outline-width:6px}
.scope canvas{position:absolute;left:0;top:2.5rem;width:100%;height:calc(100% - 2.5rem)}
.scope-top{position:absolute;left:0;right:0;display:flex;justify-content:space-between;align-items:center;gap:.5rem;padding:.6rem .75rem;font-size:var(--small);white-space:nowrap}
.scope-top{top:0}
.tally{visibility:hidden;background:var(--tally);color:var(--tally-ink);font-weight:700;padding:.1rem .6rem;border-radius:.25rem}
body[data-rec=on] .tally{visibility:visible}
.panel{background:var(--surface);border-radius:.5rem;padding:1rem 1.1rem}
.rec-row{display:flex;align-items:center;justify-content:space-between;gap:.75rem;container-type:inline-size}
.rec-btn{flex:none;display:inline-flex;align-items:center;gap:.65rem;min-height:3.5rem;padding:0 1.4rem 0 1.1rem;border:2px solid var(--tally);border-radius:999px;background:transparent;font-size:1.25rem;font-weight:700;cursor:pointer}
.rec-btn i{width:1.4rem;height:1.4rem;border-radius:50%;background:var(--tally);transition:border-radius .14s ease-out}
body[data-rec=on] .rec-btn{background:var(--tally);color:var(--tally-ink)}
body[data-rec=on] .rec-btn i{width:1.1rem;height:1.1rem;border-radius:.2rem;background:var(--tally-ink)}
.rec-btn:disabled{opacity:.45;cursor:not-allowed}
.clock{text-align:right;line-height:1.2}
.clock strong{display:block;font-size:min(2.75rem,9cqi);font-weight:600}
.clock span{color:var(--muted);font-size:var(--small)}
body[data-rec=off] .clock strong{color:var(--muted)}
.notice{margin:.75rem 0 0;padding:.6rem .75rem;border-radius:.375rem;background:var(--warn-bg);font-size:var(--small)}
.env{display:grid;grid-template-columns:1fr 1fr;gap:1rem}
.env b{display:block;font-size:1.75rem;line-height:1.2}
.env>div{display:flex;flex-direction:column;min-width:0}
.plot{position:relative;flex:1;min-height:9rem;color:var(--muted)}
.plot canvas{position:absolute;inset:0;width:100%;height:100%}
.node{border-top:1px solid var(--line);padding:.6rem 0}
.node:first-of-type{border-top:0}
summary{cursor:pointer;font-weight:600;padding:.25rem 0}
::selection{background:var(--focus);color:#fff}
summary small{display:block;font-weight:400;color:var(--muted);font-size:var(--small);padding-left:1.2rem}
.bad{color:var(--warn);font-weight:700}
.body{padding:.75rem 0 .25rem;display:grid;gap:.75rem;font-size:var(--small)}
.row{display:flex;flex-wrap:wrap;gap:.5rem;align-items:center}
select{min-height:2.5rem;border:1px solid var(--line);border-radius:.75rem;background:var(--base);padding:0 .6rem}
dl{margin:0;display:grid;grid-template-columns:auto minmax(0,1fr);gap:.2rem 1rem}
dt{color:var(--muted)}dd{margin:0;overflow-wrap:anywhere}
ul{list-style:none;margin:0;padding:0}
li{padding:.25rem 0}
.files details{background:var(--base);border:1px solid var(--line);border-radius:.5rem;padding:.5rem .75rem}
.files summary{overflow-wrap:anywhere}
.file-row{display:flex;flex-wrap:wrap;align-items:center;gap:.5rem .75rem;padding:.4rem 0;border-top:1px solid var(--line)}
.file-row a{margin-right:auto}
.file-row audio{width:100%;order:1}
.del{color:var(--tally)}
.file-row a{color:inherit;overflow-wrap:anywhere}
.file-row a[aria-disabled=true]{opacity:.4;pointer-events:none}
.file-row span{color:var(--muted);white-space:nowrap}
input[type=file]{max-width:100%}
.drop{border:2px dashed var(--line);border-radius:.75rem;padding:.75rem;margin-top:.5rem}
.drop.over{border-color:var(--focus)}
#tip{position:fixed;z-index:1;pointer-events:none;white-space:nowrap;background:var(--ink);color:var(--base);padding:.25rem .6rem;border-radius:.375rem;font-size:var(--small)}
#flashing{border:0;border-radius:.75rem;padding:1.25rem;background:var(--surface);color:var(--ink);width:min(24rem,calc(100vw - 2rem))}
#flashing::backdrop{background:rgb(0 0 0/.6)}
progress{width:100%;accent-color:var(--tally)}
/* wide screens: the page stays put and only the node list scrolls */
@media (min-width:900px) and (min-height:600px){
.app{height:100dvh;grid-template-rows:auto minmax(0,1fr);padding-bottom:1rem}
.col{min-height:0;grid-template-rows:minmax(0,3fr) minmax(0,2fr)}
.col:last-child{grid-template-rows:auto minmax(0,1fr)}
.col:last-child>.panel:last-child{overflow-y:auto;align-self:stretch;scrollbar-width:thin}
.scope{aspect-ratio:auto;min-height:0}
.env{min-height:0}
.env>div{min-height:0}
.plot{min-height:0}
}
@media (prefers-reduced-motion:reduce){*{transition:none!important}}
</style>
</head>
<body data-rec="off">
<main class="app">
  <header class="head">
    <h1>Cricket recorder</h1>
    <span class="conn" id="conn" data-state="off" role="status">Connecting</span>
    <button type="button" class="btn" id="themeBtn">Switch theme</button>
  </header>

  <div class="col">
    <figure class="scope" aria-label="Sound level over the last 5 minutes">
      <canvas id="scope" role="img" aria-label="Sound level graph"></canvas>
      <div class="scope-top"><span class="tally">REC</span><span id="source"></span><span id="level">-- dBFS</span></div>
    </figure>
    <section class="panel env">
      <div><h2>Temperature</h2><b id="temp">--</b><div class="plot"><canvas id="tempLine" role="img" aria-label="Temperature graph"></canvas></div></div>
      <div><h2>Humidity</h2><b id="hum">--</b><div class="plot"><canvas id="humLine" role="img" aria-label="Humidity graph"></canvas></div></div>
    </section>
  </div>

  <div class="col">
    <section class="panel" aria-label="Recording">
      <div class="rec-row">
        <button type="button" class="rec-btn" id="recBtn" disabled><i aria-hidden="true"></i><span id="recLabel">Record</span></button>
        <div class="clock"><strong id="clock">00:00:00</strong><span id="recSub">Not recording</span></div>
      </div>
      <p class="notice" id="notice" role="status" hidden></p>
    </section>
    <section class="panel">
      <h2>Nodes</h2>
      <div id="nodes"></div>
    </section>
  </div>
</main>

<div id="tip" hidden></div>

<dialog id="flashing" aria-labelledby="flashText">
  <p id="flashText" role="status"></p>
  <progress></progress>
  <p>Keep the node powered on.</p>
  <button type="button" class="btn" id="flashClose" hidden>Close</button>
</dialog>

<template id="nodeTpl">
  <details class="node">
    <summary><span class="name"></span><small></small></summary>
    <div class="body">
      <div class="row">
        <label>Label <select class="stage"><option>background</option><option>1</option><option>2</option><option>3</option><option>4</option></select></label>
        <button type="button" class="btn save">Save label</button><span class="saveMsg" role="status"></span>
      </div>
      <dl>
        <dt>Writing to</dt><dd class="file">--</dd>
        <dt>Size</dt><dd class="bytes">--</dd>
        <dt>Address</dt><dd class="ip">--</dd>
        <dt>Hardware</dt><dd class="hw">--</dd>
      </dl>
      <details>
        <summary>Files</summary>
        <div class="row"><button type="button" class="btn reload">Refresh</button></div>
        <p class="hint" hidden>Stop recording to download. Downloading pauses audio capture.</p>
        <ul class="files"></ul>
      </details>
      <details>
        <summary>Firmware update</summary>
        <div class="row drop"><span>Drop a .bin file here, or</span><input type="file" class="bin" accept=".bin" aria-label="Firmware file (.bin)"><button type="button" class="btn flash">Flash firmware</button></div>
        <p class="otaMsg" role="status"></p>
      </details>
    </div>
  </details>
</template>

<script>
const $ = (s, el = document) => el.querySelector(s);
let recording = false, busy = false, startedAt = 0;
const nodes = new Map();
let view = null; // node whose graphs are shown; null = this device
const viewed = () => view && view.el.isConnected && view.el.open ? view : null;

async function get(url, ms = 3000) {
  const c = new AbortController(), t = setTimeout(() => c.abort(), ms);
  try { const r = await fetch(url, { signal: c.signal }); if (!r.ok) throw new Error(await r.text()); return await r.json(); }
  finally { clearTimeout(t); }
}
const hms = s => [s / 3600, s / 60 % 60, s % 60].map(n => String(Math.floor(n)).padStart(2, '0')).join(':');
const size = b => b > 1048575 ? (b / 1048576).toFixed(1) + ' MB' : Math.ceil(b / 1024) + ' KB';
const db = rms => 20 * Math.log10(Math.max(rms, 1) / 32768);

// data is oldest to newest, one point every stepMs; the x axis counts back from now
function line(canvas, data, min, max, color, ticks, stepMs, unit) {
  const d = window.devicePixelRatio || 1, w = canvas.clientWidth, h = canvas.clientHeight;
  canvas.width = w * d; canvas.height = h * d;
  const c = canvas.getContext('2d'); c.scale(d, d);
  const left = 44, right = w - 8, top = 10, bottom = h - 22;
  const y = v => bottom - (Math.min(max, Math.max(min, v)) - min) / (max - min || 1) * (bottom - top);
  const ink = getComputedStyle(canvas).color;
  c.font = '11px monospace'; c.fillStyle = c.strokeStyle = ink; c.lineWidth = 1;
  c.beginPath(); c.moveTo(left, top); c.lineTo(left, bottom); c.lineTo(right, bottom); c.stroke();
  c.textAlign = 'right'; c.textBaseline = 'middle';
  for (const g of ticks) { c.fillText(g, left - 6, y(g)); c.globalAlpha = .2; c.fillRect(left, y(g), right - left, 1); c.globalAlpha = 1; }
  c.textAlign = 'left'; c.textBaseline = 'top'; c.fillText(unit, 4, bottom + 6);
  canvas.chart = null;
  if (data.length < 2) return;
  canvas.chart = { data, left, width: right - left, stepMs, unit };
  const span = (data.length - 1) * stepMs / 1000;
  [[0, 'left'], [.5, 'center'], [1, 'right']].forEach(([f, align]) => {
    c.textAlign = align;
    c.fillText(f === 1 ? 'now' : '-' + hms(span * (1 - f)).slice(3), left + f * (right - left), bottom + 6);
  });
  c.strokeStyle = color; c.lineWidth = 1.5; c.lineJoin = 'round'; c.beginPath();
  data.forEach((v, i) => c.lineTo(left + i / (data.length - 1) * (right - left), y(v)));
  c.stroke();
}

function showTip(e) {
  const tip = $('#tip'), k = e.target.chart;
  if (!k) return void (tip.hidden = true);
  const x = e.clientX - e.target.getBoundingClientRect().left;
  const i = Math.round(Math.min(1, Math.max(0, (x - k.left) / k.width)) * (k.data.length - 1));
  const ago = (k.data.length - 1 - i) * k.stepMs / 1000;
  tip.textContent = k.data[i].toFixed(1) + ' ' + k.unit + (ago ? ', ' + hms(ago).slice(3) + ' ago' : ', now');
  tip.hidden = false;
  tip.style.left = Math.min(e.clientX + 12, innerWidth - tip.offsetWidth - 8) + 'px';
  tip.style.top = e.clientY + 12 + 'px';
}
// pointerdown too, so a tap works on phones
addEventListener('pointermove', showTip);
addEventListener('pointerdown', showTip);

function drawHistory(h) {
  h.temp = h.temp.filter(v => v > 0); h.humidity = h.humidity.filter(v => v > 0); // 0 = sensor not read yet
  const levels = h.rms.map(db);
  line($('#scope'), levels, -90, 0, '#63C08A', [0, -30, -60, -90], h.rmsIntervalMs, 'dBFS');
  if (levels.length) $('#level').textContent = levels.at(-1).toFixed(0) + ' dBFS';
  for (const [data, id, unit] of [[h.temp, '#tempLine', '°C'], [h.humidity, '#humLine', '%']]) {
    const lo = data.length ? Math.floor(Math.min(...data)) - 1 : 0, hi = data.length ? Math.ceil(Math.max(...data)) + 1 : 1;
    line($(id), data, lo, hi, getComputedStyle($(id)).color, [lo, (lo + hi) / 2, hi], h.envIntervalMs, unit);
  }
}

function addNode(key) {
  const el = $('#nodeTpl').content.firstElementChild.cloneNode(true);
  const n = { key, el, ip: '' };
  const url = p => 'http://' + n.ip + p;
  $('.stage', el).onchange = () => { n.dirty = true; $('.saveMsg', el).textContent = 'Not saved'; };
  $('.save', el).onclick = async () => {
    try { const d = await get(url('/stage/set?value=' + encodeURIComponent($('.stage', el).value))); n.dirty = false; n.saved = d.stage; $('.saveMsg', el).textContent = 'Label saved: ' + d.stage; }
    catch (e) { $('.saveMsg', el).textContent = 'Not saved. Check the node is on, then try again.'; }
  };
  $('.reload', el).onclick = () => loadFiles(n);
  el.addEventListener('toggle', () => { if (el.open) { view = n; loadFiles(n); refresh(); } });
  const drop = $('.drop', el);
  drop.ondragover = e => { e.preventDefault(); drop.classList.add('over'); };
  drop.ondragleave = () => drop.classList.remove('over');
  drop.ondrop = e => {
    e.preventDefault(); drop.classList.remove('over');
    const f = e.dataTransfer.files[0];
    if (!f || !f.name.endsWith('.bin')) return void ($('.otaMsg', el).textContent = 'That is not a .bin file.');
    $('.bin', el).files = e.dataTransfer.files;
    $('.otaMsg', el).textContent = f.name + ' ready. Press Flash firmware.';
  };
  $('.flash', el).onclick = async () => {
    const f = $('.bin', el).files[0], msg = $('.otaMsg', el);
    if (!f) return void (msg.textContent = 'Choose a .bin file first.');
    if (!confirm('Flash ' + f.name + ' to ' + $('.name', el).textContent + '? The node will restart.')) return;
    flash(n, f, url);
  };
  $('#nodes').append(el);
  nodes.set(key, n);
  return n;
}

function fileRow(n, f) {
  const row = document.createElement('div'), a = document.createElement('a'), s = document.createElement('span');
  const href = 'http://' + n.ip + '/download?file=' + encodeURIComponent(f.name);
  row.className = 'file-row';
  a.href = href; a.textContent = f.short; a.download = f.name.slice(1).replace('/', '_');
  a.setAttribute('aria-disabled', recording);
  s.textContent = size(f.size); row.append(a, s);
  const del = delButton('Delete', 'Delete ' + f.name + '?', n, [f.name]);
  if (!f.short.endsWith('.wav')) { row.append(del); return row; }
  const play = document.createElement('button');
  play.type = 'button'; play.className = 'btn play'; play.textContent = 'Play 30 s'; play.disabled = recording;
  play.onclick = async () => {
    play.disabled = true; play.textContent = 'Loading';
    try {
      // preview only, and fetched whole: the node serves one request at a time
      const r = await fetch(href + '&preview=1');
      if (!r.ok) throw new Error();
      const audio = document.createElement('audio');
      audio.controls = true; audio.src = URL.createObjectURL(new Blob([await r.arrayBuffer()], { type: 'audio/wav' }));
      row.append(audio); play.remove(); audio.focus(); audio.play().catch(() => {});
    } catch (e) { play.disabled = false; play.textContent = 'Play failed, retry'; }
  };
  row.append(play, del);
  return row;
}

// XHR because fetch cannot report upload progress
function flash(n, file, url) {
  const dlg = $('#flashing'), bar = $('progress', dlg), text = $('#flashText'), close = $('#flashClose');
  const say = (t, done) => { text.textContent = t; close.hidden = !done; if (done) bar.hidden = true; };
  bar.hidden = false; bar.removeAttribute('value'); say('Uploading ' + file.name); dlg.showModal();
  const x = new XMLHttpRequest();
  x.open('POST', url('/update'));
  // an upload listener on another node would need a CORS preflight the firmware does not answer
  if (n.ip === location.host) x.upload.onprogress = e => {
    if (!e.lengthComputable) return;
    bar.max = e.total; bar.value = e.loaded;
    say('Uploading ' + Math.round(e.loaded / e.total * 100) + '%');
    if (e.loaded === e.total) { bar.removeAttribute('value'); say('Writing to the node'); }
  };
  x.onerror = () => say('Connection dropped. Check the node is on, then try again.', true);
  x.onload = async () => {
    if (!x.responseText.startsWith('OK')) return say('Not flashed: ' + x.responseText, true);
    bar.removeAttribute('value'); say('Restarting the node');
    for (let i = 0; i < 30; i++) {
      await new Promise(r => setTimeout(r, 2000));
      try { await get(url('/status'), 1500); } catch (e) { continue; }
      if (n.ip === location.host) location.reload(); else say('Done. The node is back.', true);
      return;
    }
    say('The node has not come back. Rejoin Cricket-Audio Wi-Fi and reload the page.', true);
  };
  const body = new FormData(); body.append('firmware', file);
  x.send(body);
}

function delButton(label, question, n, names) {
  const b = document.createElement('button');
  b.type = 'button'; b.className = 'btn del'; b.textContent = label; b.disabled = recording;
  b.onclick = async () => {
    if (!confirm(question + ' This cannot be undone.')) return;
    b.disabled = true;
    try {
      for (const name of names) {
        const r = await fetch('http://' + n.ip + '/delete?file=' + encodeURIComponent(name), { method: 'POST' });
        if (!r.ok) throw new Error(await r.text());
      }
    } catch (e) { alert('Not deleted: ' + e.message); }
    loadFiles(n);
  };
  return b;
}

async function loadFiles(n) {
  const ul = $('.files', n.el);
  const note = t => { const li = document.createElement('li'); li.textContent = t; ul.replaceChildren(li); };
  try {
    const files = await get('http://' + n.ip + '/files', 8000);
    if (!files.length) return note('No files yet. Press Record to make one.');
    const open = new Set([...ul.querySelectorAll('details[open]')].map(d => d.dataset.dir));
    const sessions = new Map();
    for (const f of files) {
      const [, dir, name] = f.name.split('/');
      if (!sessions.has(dir)) sessions.set(dir, []);
      sessions.get(dir).push({ ...f, short: name });
    }
    ul.querySelectorAll('audio').forEach(x => URL.revokeObjectURL(x.src));
    ul.replaceChildren(...[...sessions].reverse().map(([dir, list]) => {
      const li = document.createElement('li'), box = document.createElement('details'), head = document.createElement('summary'), info = document.createElement('small');
      box.dataset.dir = dir; box.open = open.has(dir);
      head.textContent = dir;
      info.textContent = list.length + ' files, ' + size(list.reduce((t, f) => t + f.size, 0));
      head.append(info); box.append(head, ...list.map(f => fileRow(n, f)), delButton('Delete session', 'Delete ' + dir + ' and all ' + list.length + ' files?', n, list.map(f => f.name))); li.append(box); return li;
    }));
  } catch (e) { note('Files did not load. Press Refresh.'); }
}

function summary(n, name, d) {
  $('.name', n.el).textContent = name;
  // the main node's copy of another node's label lags up to 10 s behind a save
  if (n.saved === d.stage) n.saved = null;
  if (n.saved) d = { ...d, stage: n.saved };
  const sm = $('small', n.el), bad = d.sdReady === false;
  sm.textContent = 'Label ' + (d.stage || '--') + ', ' + (d.temp ?? '--') + '°C, ' + (d.humidity ?? '--') + '%' + (d.recording ? ', recording' : '') + (bad ? ', ' : '');
  if (bad) { const b = document.createElement('span'); b.className = 'bad'; b.textContent = 'SD card not working'; sm.append(b); }
  if (!n.dirty && d.stage) $('.stage', n.el).value = d.stage;
  $('.hint', n.el).hidden = !recording;
  n.el.querySelectorAll('.files a').forEach(a => a.setAttribute('aria-disabled', recording));
  n.el.querySelectorAll('.del').forEach(b => b.disabled = recording);
  n.el.querySelectorAll('.play').forEach(b => { if (b.textContent !== 'Loading') b.disabled = recording; });
}

async function detail(n) {
  if (!n.el.open) return;
  try {
    const s = await get('http://' + n.ip + '/status');
    $('.file', n.el).textContent = s.file || '--';
    $('.bytes', n.el).textContent = s.bytes ? size(s.bytes) : '--';
    $('.hw', n.el).textContent = 'SD ' + (s.sdReady ? 'OK' : 'not working') + ', microphone ' + (s.i2sReady ? 'OK' : 'not working');
  } catch (e) { $('.hw', n.el).textContent = 'Not responding'; }
}

function render(d) {
  recording = d.recording;
  document.body.dataset.rec = recording ? 'on' : 'off';
  startedAt = recording ? Date.now() - d.elapsedMs : 0;
  $('#recBtn').disabled = busy || (!recording && !d.sdReady);
  $('#recBtn').hidden = !d.isMain;
  $('#recLabel').textContent = recording ? 'Stop' : 'Record';
  $('#recSub').textContent = recording ? (d.bursting ? 'Recording ' + d.stage : 'Starting') : 'Not recording';
  const problem = !d.sdReady ? 'SD card not working. Power off, reseat the card, then power on.'
    : !d.i2sReady ? 'Microphone not working. Check its wiring, then restart.' : '';
  $('#notice').textContent = problem; $('#notice').hidden = !problem;
  tick();

  const list = [[d.node, d.isMain ? 'Main' : 'This node', d.ip, d], ...(d.secondaries || []).map(s => [s.node, 'Node ' + s.node, s.ip, s])];
  const keys = new Set(list.map(x => x[0]));
  for (const [k, n] of nodes) if (!keys.has(k)) { n.el.remove(); nodes.delete(k); }
  for (const [k, name, ip, s] of list) {
    const n = nodes.get(k) || addNode(k);
    n.ip = k === d.node ? location.host : ip; // same origin even when opened as cricket.local
    $('.ip', n.el).textContent = ip;
    summary(n, name, s);
  }
  const v = viewed(), shown = v && (d.secondaries || []).find(s => s.node === v.key) || d;
  $('#temp').textContent = shown.temp + '°C';
  $('#hum').textContent = shown.humidity + '%';
}

function tick() { $('#clock').textContent = hms(startedAt ? (Date.now() - startedAt) / 1000 : 0); }

let polling = false;
async function refresh() {
  if (polling) return;
  polling = true;
  try {
    render(await get('/status'));
    $('#conn').textContent = 'Connected'; $('#conn').dataset.state = 'on';
    const v = viewed();
    $('#source').textContent = v ? $('.name', v.el).textContent : '';
    drawHistory(await get(v ? 'http://' + v.ip + '/history' : '/history'));
    await Promise.all([...nodes.values()].map(detail));
  } catch (e) {
    $('#conn').textContent = 'No connection. Rejoin Cricket-Audio Wi-Fi.'; $('#conn').dataset.state = 'off';
    $('#recBtn').disabled = true;
  }
  polling = false;
}

$('#recBtn').onclick = async () => {
  busy = true; $('#recBtn').disabled = true;
  try {
    // start/stop also waits for every secondary node, so allow longer than a poll
    const d = await get(recording ? '/stop' : '/start', 10000);
    busy = false; render(d);
    nodes.forEach(n => n.el.open && loadFiles(n));
  } catch (e) {
    busy = false;
    $('#notice').textContent = 'No reply. Check the clock above before trying again.'; $('#notice').hidden = false;
  }
};
$('#themeBtn').onclick = () => {
  const m = $('meta[name="color-scheme"]');
  const dark = m.content === 'dark' || (m.content !== 'light' && matchMedia('(prefers-color-scheme: dark)').matches);
  m.content = dark ? 'light' : 'dark';
  try { localStorage.setItem('color-scheme', m.content); } catch (e) {}
  refresh();
};

// a file dropped outside the box must not navigate away from the recorder
for (const t of ['dragover', 'drop']) addEventListener(t, e => e.preventDefault());
$('#flashClose').onclick = () => $('#flashing').close();
$('#flashing').oncancel = e => { if ($('#flashClose').hidden) e.preventDefault(); };
refresh();
setInterval(refresh, 2500);
setInterval(tick, 500);
</script>
</body>
</html>
)HTML";
    server.send_P(200, "text/html", page);
  }

  void setupWebServer()
  {
    // ทุก node มี endpoints เหล่านี้ — รวม "/" ด้วย เพราะทุก node ต้องตั้ง stage ของตัวเองผ่านหน้าเว็บได้
    // (ปุ่ม Record/Stop และ nodes list จะถูกซ่อนฝั่ง JS ถ้าไม่ใช่ main node)
    server.on("/", HTTP_GET, handleIndex);
    server.on("/status", HTTP_GET, sendJsonStatus);
    server.on("/history", HTTP_GET, handleHistory);
    server.on("/sync/start", HTTP_GET, handleSyncStart);
    server.on("/sync/stop", HTTP_GET, handleSyncStop);
    server.on("/stage", HTTP_GET, handleGetStage);
    server.on("/stage/set", HTTP_GET, handleSetStage);
    server.on("/files", HTTP_GET, handleFiles);
    server.on("/download", HTTP_GET, handleDownload);
    server.on("/delete", HTTP_POST, handleDelete);
    server.on("/update", HTTP_POST, handleUpdateResult, handleUpdateUpload);

    // Main node เพิ่ม endpoint คุมการอัดทั้งฟาร์ม + registration
    if (IS_MAIN_NODE)
    {
      server.on("/start", HTTP_GET, handleStart);
      server.on("/stop", HTTP_GET, handleStop);
      server.on("/register", HTTP_GET, handleRegister);
      server.on("/nodestatus", HTTP_GET, handleNodeStatus);
    }

    server.begin();
  }

} // namespace

// ==========================================
// I2S Setup
// ==========================================
bool setupI2S()
{
  i2s_config_t cfg = {
      .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
      .sample_rate = SAMPLE_RATE,
      .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
      .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
      .communication_format = I2S_COMM_FORMAT_STAND_I2S,
      .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
      .dma_buf_count = 4,
      .dma_buf_len = (int)I2S_SAMPLES,
      .use_apll = false,
      .tx_desc_auto_clear = false,
      .fixed_mclk = 0};
  i2s_pin_config_t pins = {
      .bck_io_num = MIC_SCK_PIN,
      .ws_io_num = MIC_WS_PIN,
      .data_out_num = I2S_PIN_NO_CHANGE,
      .data_in_num = MIC_SD_PIN};
  if (i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL) != ESP_OK)
    return false;
  if (i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK)
    return false;
  i2s_zero_dma_buffer(I2S_NUM_0);
  return true;
}

// ==========================================
// WiFi Setup
// ==========================================
void setupWiFi()
{
  WiFi.disconnect(true, true);

  if (IS_MAIN_NODE)
  {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASSWORD);
    Serial.print("AP started — http://");
    Serial.println(WiFi.softAPIP());
  }
  else
  {
    WiFi.mode(WIFI_STA);
    WiFi.begin(AP_SSID, AP_PASSWORD);
    Serial.print("Connecting to main node");
    for (int i = 0; i < 30 && WiFi.status() != WL_CONNECTED; i++)
    {
      delay(500);
      Serial.print('.');
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED)
      Serial.println("Connected, IP: " + WiFi.localIP().toString());
    else
      Serial.println("WiFi connection failed");
  }
}

// Secondary node: sync state กับ Main หลัง register สำเร็จ
void syncStateWithMain()
{
  HTTPClient http;
  http.begin("http://" + String(MAIN_NODE_IP) + "/status");
  http.setConnectTimeout(2000);
  int code = http.GET();
  if (code != 200)
  {
    http.end();
    return;
  }
  String body = http.getString();
  http.end();

  bool mainRecording = body.indexOf("\"recording\":true") >= 0;

  if (isRecording && !mainRecording)
  {
    Serial.println("[Node" + String(NODE_ID) + "] Main stopped — stopping local recording");
    stopRecording();
  }
  else if (!isRecording && mainRecording)
  {
    Serial.println("[Node" + String(NODE_ID) + "] Main is recording — joining with local stage: " + currentStageLabel);
    startRecording();
  }
}

// Secondary node: ส่ง stage/temp/humidity/recording/sdReady ปัจจุบันให้ main เก็บไว้โชว์บน dashboard
void pushStatusToMain()
{
  if (IS_MAIN_NODE || WiFi.status() != WL_CONNECTED)
    return;
  HTTPClient http;
  String url = "http://" + String(MAIN_NODE_IP) + "/nodestatus?node=" + String(NODE_ID) +
               "&stage=" + currentStageLabel +
               "&temp=" + String(lastTemperature, 1) +
               "&humidity=" + String(lastHumidity, 1) +
               "&recording=" + String(isRecording ? "1" : "0") +
               "&sdReady=" + String(sdReady ? "1" : "0");
  http.begin(url);
  http.setConnectTimeout(2000);
  http.setTimeout(2000);
  http.GET();
  http.end();
}

// Secondary node: แจ้ง IP และ NODE_ID ให้ main node ทราบ (retry 5 ครั้ง)
void registerWithMain()
{
  if (IS_MAIN_NODE || WiFi.status() != WL_CONNECTED)
    return;
  String url = "http://" + String(MAIN_NODE_IP) +
               "/register?ip=" + WiFi.localIP().toString() +
               "&node=" + String(NODE_ID);
  for (int attempt = 0; attempt < 5; attempt++)
  {
    HTTPClient http;
    http.begin(url);
    http.setConnectTimeout(2000);
    int code = http.GET();
    http.end();
    if (code == 200)
    {
      Serial.println("Registered with main node (attempt " + String(attempt + 1) + ")");
      syncStateWithMain();
      return;
    }
    delay(1000);
  }
  Serial.println("Failed to register with main node");
}

// ==========================================
// Setup & Loop
// ==========================================
void setup()
{
  Serial.begin(115200);
  sdMutex = xSemaphoreCreateMutex();
  if (DHT_ENABLED)
    dht.begin();

  stagePrefs.begin("cricket", false);
  currentStageLabel = stagePrefs.getString("stage", DEFAULT_STAGE_LABEL);
  Serial.println("[Node" + String(NODE_ID) + "] Stage loaded: " + currentStageLabel);

  sdReady = SD.begin(SD_CS_PIN, SPI, 4000000); // กลับมาใช้ default 4MHz — ปัญหาสาย/การ์ดแก้ไปแล้ว 1MHz อาจกระทบจังหวะเขียนต่อเนื่อง
  if (sdReady)
  {
    uint8_t cardType = SD.cardType();
    const char *typeStr = cardType == CARD_MMC ? "MMC" : cardType == CARD_SD ? "SDSC"
                                                     : cardType == CARD_SDHC ? "SDHC"
                                                                             : "UNKNOWN";
    Serial.printf("[Node%d] SD card type: %s, size: %lluMB, used: %lluMB, free: %lluMB\n", NODE_ID, typeStr,
                  SD.cardSize() / (1024 * 1024), SD.usedBytes() / (1024 * 1024),
                  (SD.totalBytes() - SD.usedBytes()) / (1024 * 1024));
  }
  else
  {
    Serial.printf("[Node%d] SD.begin() failed — check wiring/CS pin/card seating\n", NODE_ID);
  }
  i2sReady = setupI2S();
  Serial.printf("[Node%d] SD:%s I2S:%s\n", NODE_ID, sdReady ? "OK" : "FAIL", i2sReady ? "OK" : "FAIL");

  if (!IS_MAIN_NODE)
  {
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t)
                 { registerWithMain(); },
                 ARDUINO_EVENT_WIFI_STA_GOT_IP);
  }

  setupWiFi();
  registerWithMain(); // no-op on main node
  setupWebServer();
  // เข้าเว็บด้วยชื่อแทน IP: main = cricket.local, secondary = cricket-node1.local
  String host = IS_MAIN_NODE ? String("cricket") : "cricket-node" + String(NODE_ID);
  if (MDNS.begin(host.c_str()))
    MDNS.addService("http", "tcp", 80);
  if (TEST_SD_ONLY)
    xTaskCreatePinnedToCore(testSdOnlyTask, "SDTest", 8192, NULL, 2, NULL, 0);
  else
    xTaskCreatePinnedToCore(audioTask, "Audio", 8192, NULL, 2, NULL, 1); // core 1 กันชนกับ WiFi internal task ที่มักอยู่ core 0
}

void loop()
{
  server.handleClient();

  if (DHT_ENABLED && millis() - lastDhtReadTime >= DHT_INTERVAL)
  {
    lastDhtReadTime = millis();
    float h = dht.readHumidity();
    float t = dht.readTemperature();

    if (isnan(h) || isnan(t))
    {
      Serial.println("DHT read failed");
      return;
    }
    Serial.printf("[Node%d] DHT: %.1f C  %.1f %%\n", NODE_ID, t, h);
    lastTemperature = t;
    lastHumidity = h;

    if (DHT_SD_LOGGING && isRecording && sdReady && dhtLogPath.length() > 0 && xSemaphoreTake(sdMutex, portMAX_DELAY) == pdTRUE)
    {
      File f = SD.open(dhtLogPath, FILE_APPEND);
      if (f)
      {
        f.printf("%lu,%.2f,%.2f\n", millis(), t, h);
        f.close();
      }
      xSemaphoreGive(sdMutex);
    }

    pushStatusToMain(); // no-op บน main node
  }

  if (millis() - lastEnvHistoryPushMs >= ENV_HISTORY_INTERVAL)
  {
    lastEnvHistoryPushMs = millis();
    pushEnvHistory();
  }

  if (millis() - lastRmsHistoryPushMs >= RMS_HISTORY_INTERVAL)
  {
    lastRmsHistoryPushMs = millis();
    pushRmsHistory();
  }
}
