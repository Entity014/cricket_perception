#pragma once
#include <Arduino.h>
#include <time.h>

// เวลาจริง ตั้งจากหน้าเว็บ (มือถือ) หรือ NTP ถ้ามีเน็ต ไม่มี RTC ภายนอกจึงหายเมื่อไฟดับเต็มรอบ
// รวมตารางช่วงเปิดวิทยุ เพราะทุกบอร์ดต้องคำนวณจากนาฬิกาให้ตรงกัน
class WallClock
{
public:
  bool isSet() const { return time(nullptr) > 1700000000; }
  time_t now() const { return time(nullptr); }
  unsigned long epochOrZero() const { return isSet() ? (unsigned long)time(nullptr) : 0UL; }
  String iso() const;       // 2026-12-22T14:15:00+07:00 หรือ "unset"
  String fileStamp() const; // 20261222-141500 ใช้ในชื่อโฟลเดอร์

  // ตั้งจากมือถือ: ไม่ขยับนาฬิกาถ้าห่างไม่เกิน 2 วินาที (กันเวลาถอยหลังระหว่างอัด และไม่ทับ NTP)
  void setFromPhone(long long epoch, int tzMinutesEast);
  void startNtp(); // ถ้าเครือข่ายออกเน็ตได้ นาฬิกาจะถูกตั้งเองเป็นเวลา UTC

  // ตารางช่วงเปิดวิทยุ: เริ่มที่ทวีคูณของคาบ (UTC epoch) ลบ 3 วินาที นาน WIFI_ON_S วินาที
  bool isNight() const;
  uint32_t periodSec() const; // 60 วินาทีตอนกลางวัน, nightOffMin นาทีตอนกลางคืน
  bool windowOpen(time_t t) const;
};

extern WallClock wallClock;
