#pragma once
#include <Arduino.h>
#include <time.h>

// WiFi ของบอร์ด: ต่อเครือข่ายหน้างาน (ไม่ได้ก็เปิด AP เอง) mDNS และการปิด/เปิดวิทยุเป็นรอบตอนอัด
//   ทุกบอร์ดเปิดวิทยุตรงกันตามนาฬิกา (WallClock::windowOpen) จึงติดต่อกันได้ในช่วงเปิด ไม่ต้องกดปุ่มใด
class Network
{
public:
  void begin(); // ต่อ WiFi, เริ่ม NTP และ mDNS
  void manage();         // เรียกทุก loop(): ปิด/เปิดวิทยุตามรอบ
  void restartIfStuck(); // มี WiFi หน้างานตั้งไว้แต่ต่อไม่ติด: รีสตาร์ททุก 10 นาที ถ้าไม่ได้อัดและไม่มีใครต่ออยู่
  void noteHttp() { lastHttpMs_ = millis(); } // มีคนใช้อยู่ ไม่ปิดวิทยุ

  bool onFarmNet() const { return onFarm_; }
  bool apMode() const { return ap_; }
  String ip() const;
  String ssidShown() const;

  // เวลา (UTC epoch) ที่ทุกบอร์ดควรเริ่ม/หยุดพร้อมกัน; 0 = นาฬิกายังไม่ตั้ง ให้ทำทันที
  time_t triggerTime(bool forStart) const;

private:
  bool join(const char *ssid, const char *pass, int seconds);
  void radioOff(uint32_t now);
  void radioOnAgain(uint32_t now);
  void restartServices(); // ต่อกลับแล้ว: mDNS กับเว็บเซิร์ฟเวอร์ต้องเริ่มใหม่ เพราะ netif ถูกปิดไปทั้งตัว

  bool onFarm_ = false; // ต่อ WiFi หน้างานติด
  bool ap_ = false;     // main ที่เปิด AP เอง
  bool radioOn_ = true;
  bool rejoinPending_ = false;
  String mdnsHost_ = "cricket"; // main = cricket, node = cricket-nodeN
  uint32_t radioChangedMs_ = 0, lastHttpMs_ = 0;
};

extern Network net;
