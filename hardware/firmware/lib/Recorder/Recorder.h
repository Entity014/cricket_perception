#pragma once
#include <Arduino.h>
#include <SD.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/stream_buffer.h>
#include "Config.h"

// การอัดเสียงทั้งหมด: ไมค์ I2S -> ring buffer -> เขียน SD เป็นก้อนใหญ่ พร้อมการนัดเวลาเริ่ม/หยุด
//   capture task (core 1) อ่านไมค์อย่างเดียว ไม่แตะ SD จึงไม่โดน SD หน่วง
//   writer task (core 0) รอให้ครบหนึ่งก้อนแล้วเขียน SD ทีเดียว การ์ดได้พักระหว่างก้อน (ประหยัดไฟ)
// ทุกอย่างที่แตะ SD ต้องถือ lock() (ใช้ร่วมกับหน้าเว็บที่อ่าน/ลบไฟล์)
class Recorder
{
public:
  void initBuffers(); // ต้องเรียกก่อน start() จะถูกเรียกจากที่ใดก็ตาม (รวม NodeLink ตอน setup)
  void beginHardware(); // ติดตั้ง SD และไมค์
  void startTasks();

  bool start();
  void stop();
  bool recording() const { return recording_; }
  bool fileOpen() const { return fileOpen_; }
  bool sdOk() const { return sdReady_; }
  bool micOk() const { return micReady_; }
  float rms() const { return rms_; }
  uint32_t droppedBytes() const { return dropped_; }
  uint32_t wavBytes() const { return wavBytes_; }
  const String &filePath() const { return filePath_; }
  const String &label() const { return label_; }
  uint32_t elapsedMs() const { return recording_ ? millis() - startMs_ : 0; }

  // นัดเวลา (UTC epoch) ที่ทุกบอร์ดลงมือพร้อมกัน 0 = ไม่มีนัด
  void scheduleStart(time_t at)
  {
    stopAt_ = 0;
    startAt_ = at;
  }
  void scheduleStop(time_t at) { stopAt_ = at; }
  void cancelSchedule()
  {
    startAt_ = 0;
    stopAt_ = 0;
  }
  void cancelStart() { startAt_ = 0; }
  time_t startAt() const { return startAt_; }
  time_t stopAt() const { return stopAt_; }
  bool hasSchedule() const { return startAt_ || stopAt_; }
  void service(); // ถึงเวลานัดก็ลงมือ เรียกจาก loop() และระหว่างรอที่ยาว

  void logEnvironment(float temp, float hum); // บันทึกอุณหภูมิ/ความชื้นลง CSV คู่กับไฟล์เสียง

  // ผู้ใช้ SD อื่น (รายการไฟล์ ดาวน์โหลด ลบ) ต้องถือ lock ก่อนเสมอ
  bool lock() { return xSemaphoreTake(sdMutex_, portMAX_DELAY) == pdTRUE; }
  void unlock() { xSemaphoreGive(sdMutex_); }

private:
  static void captureEntry(void *self) { static_cast<Recorder *>(self)->captureLoop(); }
  static void writerEntry(void *self) { static_cast<Recorder *>(self)->writerLoop(); }
  void captureLoop();
  void writerLoop();

  bool openNextAudioFile();
  bool writeAudio(const uint8_t *data, size_t n);
  bool writeAudioImpl(const uint8_t *data, size_t n);
  void drain();
  void writeWavHeader(File &f, uint32_t dataBytes);

  bool setupMic();

  SemaphoreHandle_t sdMutex_ = nullptr;
  StreamBufferHandle_t audioBuf_ = nullptr;
  size_t writeBlock_ = cfg::SMALL_BLOCK; // ตั้งจริงใน initBuffers ตามที่จองหน่วยความจำได้

  volatile bool recording_ = false; // ทั้ง session ตั้งแต่กด start ถึง stop ไม่ใช่แค่ตอนกำลังเขียนไฟล์
  volatile bool fileOpen_ = false;  // true ตอนมีไฟล์เสียงเปิดเขียนอยู่
  bool sdReady_ = false, micReady_ = false;
  bool sdFailed_ = false; // เขียนพลาดแล้ว: ไม่ลองเปิดไฟล์ใหม่ซ้ำตอน stop (กัน csv กำพร้า)
  volatile float rms_ = 0;
  volatile uint32_t dropped_ = 0;
  volatile time_t startAt_ = 0, stopAt_ = 0;

  File file_;
  String folder_, filePath_, csvPath_, label_ = "default";
  uint32_t wavBytes_ = 0, startMs_ = 0, lastFlushMs_ = 0;
  int fileIndex_ = 0;

  int32_t i2sRaw_[cfg::I2S_SAMPLES];
  int16_t pcm_[cfg::I2S_SAMPLES];
  uint8_t block_[cfg::BIG_BLOCK]; // ใช้เฉพาะตอนถือ lock
};

extern Recorder recorder;
