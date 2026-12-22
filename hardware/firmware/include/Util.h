#pragma once
#include <Arduino.h>

// ดึงเลขจาก JSON แบบง่าย ๆ ที่ firmware สร้างเอง ("key":123) ไม่ใช่ parser ทั่วไป
inline long jsonLong(const String &body, const char *key)
{
  int i = body.indexOf(String("\"") + key + "\":");
  return i < 0 ? 0 : body.substring(i + strlen(key) + 3).toInt();
}

// ชื่อโฟลเดอร์/ป้ายกำกับต้องไม่มีอักขระที่ทำให้ path เพี้ยน
inline String sanitizeLabel(const String &label)
{
  String s = label;
  s.replace(' ', '_');
  s.replace('/', '_');
  s.replace('\\', '_');
  return s.length() == 0 ? "default" : s;
}
