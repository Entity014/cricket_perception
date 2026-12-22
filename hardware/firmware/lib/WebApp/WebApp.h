#pragma once
#include <Arduino.h>
#include <SD.h>
#include <WebServer.h>

// หน้าเว็บและ API ทั้งหมดของบอร์ด (หน้า HTML อยู่ที่ web/index.html ฝังเข้า firmware ตอน build)
// handler แต่ละตัวทำแค่รับ/ตรวจ request แล้วเรียกคลาสที่รับผิดชอบงานนั้น
class WebApp
{
public:
  void begin();
  void loop();    // รับ request; request ที่ใช้เวลานาน (ดาวน์โหลด, รายการไฟล์) นับเป็นมีคนใช้อยู่ เพื่อไม่ให้วิทยุปิดทันทีหลังเสร็จ
  void restart(); // เริ่มเซิร์ฟเวอร์ใหม่หลังวิทยุกลับมา

private:
  // หน้าและสถานะ
  void handleIndex();
  void sendStatus();
  void handleHistory();
  // คุมการอัด: main นัดเวลาให้ทุกบอร์ด, node รับคำสั่งผ่าน /sync/*
  void handleStart();
  void handleStop();
  void handleSyncStart();
  void handleSyncStop();
  // ฝั่ง main: node ลงทะเบียนและรายงานสถานะ
  void handleRegister();
  void handleNodeStatus();
  // ค่าตั้ง
  void handleGetStage();
  void handleSetStage();
  void handleSetRole();
  void handleSetTime();
  void handleSetWifiSleep();
  void handleSetWifi();
  // ไฟล์
  void handleFiles();
  void handleDownload();
  void handleDelete();
  void sendWavPreview(File &f);
  // อัปเดต firmware ผ่านอากาศ
  void handleUpdateResult();
  void handleUpdateUpload();

  void allowCors() { server_.sendHeader("Access-Control-Allow-Origin", "*"); }
  void reply(int code, const char *type, const String &body) { server_.send(code, type, body); }

  WebServer server_{80};
};

extern WebApp web;
