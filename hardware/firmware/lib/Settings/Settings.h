#pragma once
#include <Arduino.h>
#include <Preferences.h>

// ค่าตั้งที่เก็บถาวรใน NVS (อยู่รอดหลังรีสตาร์ทและหลังอัปเดต firmware) ทุกค่าตั้งผ่านหน้าเว็บ
class Settings
{
public:
  void begin();

  int nodeId() const { return nodeId_; }
  bool isMain() const { return nodeId_ == 0; }
  const String &stage() const { return stage_; }
  const String &wifiSsid() const { return wifiSsid_; }
  const String &wifiPass() const { return wifiPass_; }
  int32_t tzOffsetSec() const { return tzOffsetSec_; }
  bool wifiSleep() const { return wifiSleep_; }
  int nightStart() const { return nightStart_; }
  int nightEnd() const { return nightEnd_; }
  int nightOffMin() const { return nightOffMin_; }

  void setStage(const String &stage);
  void setRole(int nodeId); // มีผลหลังรีสตาร์ท
  // ssid ว่าง = ลบ WiFi หน้างาน; keepPass = เปลี่ยนแค่ชื่อ คงรหัสผ่านเดิม; มีผลหลังรีสตาร์ท
  void saveWifi(const String &ssid, const String &pass, bool keepPass);
  void setTzOffset(int32_t sec);
  void setWifiSleep(bool on);
  void setNight(int start, int end, int offMin);

  // node ใช้ค่าตามที่ main บอกมา เก็บไว้ในหน่วยความจำเท่านั้น ไม่เขียน NVS
  void followMain(bool sleep, int nightStart, int nightEnd, int nightOffMin, bool hasTz, int32_t tzOffsetSec);

private:
  Preferences prefs_;
  int nodeId_ = 0;
  String stage_, wifiSsid_, wifiPass_;
  int32_t tzOffsetSec_ = 0;
  bool wifiSleep_ = false;
  int nightStart_ = 22, nightEnd_ = 8, nightOffMin_ = 5;
};

extern Settings settings;
