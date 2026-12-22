#pragma once
#include <Arduino.h>

// ฝั่ง node: หา main, ลงทะเบียน, ส่งสถานะ, รับนัดเวลาเริ่ม/หยุดและค่าตั้งการปิดวิทยุจาก main
class NodeLink
{
public:
  void attachEvents(); // ต่อ WiFi ติดครั้งใดก็ขอให้ลงทะเบียนใหม่
  void requestRegister() { needRegister_ = true; }
  bool registerPending() const { return needRegister_; }
  void service();      // เรียกจาก loop(): ลงทะเบียนถ้ามีคำขอ (ทำงานจริงใน loop เพราะ event task มี stack เล็ก)
  void registerWithMain();
  void tick();         // เรียกทุกครั้งที่ได้ค่าเซนเซอร์ใหม่ ส่งสถานะทุก 3 ครั้ง (~30 วินาที)

private:
  String findMain();   // บนเครือข่ายหน้างานใช้ cricket.local (IP จาก DHCP) นอกนั้นเป็น IP ของ AP
  void syncStateWithMain();
  void pushStatus();
  void applyMainSettings(const String &body);

  String mainIp_;
  volatile bool needRegister_ = false;
  uint8_t pushFails_ = 0, tick_ = 0;
};

extern NodeLink nodeLink;
