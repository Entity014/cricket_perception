#pragma once
#include <Arduino.h>
#include <DHT.h>
#include "Config.h"

// เซนเซอร์อุณหภูมิ/ความชื้น และประวัติสำหรับกราฟบนหน้าเว็บ (อุณหภูมิ/ความชื้นเปลี่ยนช้า เสียงเปลี่ยนเร็ว จึงเก็บคนละความถี่)
class Environment
{
public:
  Environment() : dht_(cfg::DHT_PIN, DHT11) {}
  void begin();
  // อ่านเซนเซอร์ทุก DHT_INTERVAL; คืน true เมื่อได้ค่าใหม่
  bool update();
  // เก็บประวัติตามรอบเวลาของแต่ละชุด rms = ระดับเสียงล่าสุดจาก Recorder
  void tickHistory(float rms);
  float temperature() const { return temp_; }
  float humidity() const { return hum_; }
  String historyJson() const; // เรียงจากเก่าไปใหม่

private:
  template <size_t N>
  struct Ring
  {
    float v[N] = {0};
    size_t idx = 0, filled = 0;
    void push(float x)
    {
      v[idx] = x;
      idx = (idx + 1) % N;
      if (filled < N)
        filled++;
    }
    void appendJson(String &out, int decimals) const
    {
      const size_t start = filled < N ? 0 : idx;
      for (size_t n = 0; n < filled; n++)
      {
        if (n > 0)
          out += ",";
        out += String(v[(start + n) % N], decimals);
      }
    }
  };

  DHT dht_;
  float temp_ = 0, hum_ = 0;
  unsigned long lastReadMs_ = 0, lastEnvPushMs_ = 0, lastRmsPushMs_ = 0;
  Ring<cfg::ENV_HISTORY_LEN> tempHist_, humHist_;
  Ring<cfg::RMS_HISTORY_LEN> rmsHist_;
};

extern Environment env;
