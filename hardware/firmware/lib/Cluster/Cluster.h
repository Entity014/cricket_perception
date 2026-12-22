#pragma once
#include <Arduino.h>
#include "Config.h"

// ฝั่ง main: ทะเบียน node ที่ลงทะเบียนเข้ามา สถานะล่าสุดของแต่ละตัว และการส่งคำสั่งไปหา node
class Cluster
{
public:
  struct Slot
  {
    String ip, stage;
    float temp = 0, hum = 0;
    bool recording = false, sdReady = false;
    uint32_t lastMs = 0; // ครั้งล่าสุดที่ node นั้นติดต่อเข้ามา
  };

  // nid 1..MAX_SECONDARY; คืน nullptr ถ้าไม่ถูกต้อง ทุกครั้งที่เรียกถือว่า node ติดต่อเข้ามา
  Slot *touch(int nid);
  void registerNode(int nid, const String &ip);
  int count() const { return count_; }

  void broadcast(const String &path); // GET ไปหาทุก node (หน่วงสูงสุด ~4 วินาทีต่อ node ที่ไม่ตอบ)
  String json() const;                // สำหรับ "secondaries":[...] ใน /status
  String settingsJson() const;        // ค่าตั้งที่ node ต้องรู้ ตอบกลับพร้อม register/nodestatus

private:
  Slot slots_[cfg::MAX_SECONDARY];
  int count_ = 0;
};

extern Cluster cluster;
