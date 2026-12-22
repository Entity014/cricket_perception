#pragma once
// ค่าคงที่ทั้งหมดของ firmware รวมไว้ที่เดียว ค่าที่ผู้ใช้ปรับผ่านหน้าเว็บอยู่ใน Settings ไม่ใช่ที่นี่
#include <Arduino.h>
#include <WiFi.h>

namespace cfg
{
  // Role ที่ใช้ตอนบูตครั้งแรกเท่านั้น (0 = main, 1-2 = node) แล้วถูกบันทึกลง NVS ตั้งใหม่ผ่านหน้าเว็บ
  constexpr int DEFAULT_NODE_ID = 0;
  constexpr int MAX_SECONDARY = 2;

  // Growth stage ของบ่อที่ node นี้ติดตั้งอยู่ (1 บ่อ = 1 stage) taxonomy ยัง unconfirmed จากผู้เชี่ยวชาญ จึงใช้เลข 1-4
  constexpr char DEFAULT_STAGE[] = "background";
  constexpr const char *STAGE_OPTIONS[] = {"background", "1", "2", "3", "4"};
  constexpr size_t STAGE_OPTIONS_COUNT = 5;

  // Pins
  constexpr int MIC_WS_PIN = 42;
  constexpr int MIC_SCK_PIN = 41;
  constexpr int MIC_SD_PIN = 40;
  constexpr int SD_CS_PIN = 10;
  constexpr int DHT_PIN = 14;
  constexpr bool DHT_ENABLED = true;
  constexpr bool DHT_SD_LOGGING = true;

  // Audio
  constexpr uint32_t SAMPLE_RATE = 22050; // ตรงกับ Python pipeline (sr=22050)
  constexpr size_t I2S_SAMPLES = 1024;
  constexpr uint32_t MAX_FILE_SIZE = 100UL * 1024 * 1024;
  constexpr uint32_t FLUSH_INTERVAL_MS = 10000; // แบตหมด/ไฟดับ จะเสียเสียงไม่เกินช่วงนี้
  // ก้อนเขียนยิ่งใหญ่ การ์ดยิ่งได้พักนาน แต่กิน RAM วัดบนบอร์ดจริงแล้ว: บัฟเฟอร์ 96 KB เหลือ heap แค่ ~24 KB ตอนอัด
  // น้อยเกินไปสำหรับ WiFi/HTTP จึงใช้ 64 KB (heap เหลือมากกว่า) เป็นค่าหลัก ถ้าจะลอง 96 KB ให้ดู heap ใน /status ก่อน
  constexpr size_t BIG_BUF = 64 * 1024, BIG_BLOCK = 32 * 1024;
  constexpr size_t SMALL_BUF = 48 * 1024, SMALL_BLOCK = 24 * 1024; // ถอยเมื่อจองหน่วยความจำ 64 KB ไม่ได้

  // WiFi
  constexpr wifi_power_t WIFI_TX_POWER = WIFI_POWER_8_5dBm; // ถ้าสัญญาณหลุดบ่อยให้เพิ่ม (เช่น WIFI_POWER_11dBm)
  constexpr char AP_SSID[] = "Cricket-Audio";
  constexpr char AP_PASSWORD[] = "12345678";
  constexpr char MAIN_NODE_IP[] = "192.168.4.1"; // IP ของ main เมื่อเปิด AP เอง
  constexpr uint32_t WIFI_ON_S = 20;             // ช่วงที่วิทยุเปิดต่อรอบ

  // Sensors / history
  constexpr unsigned long DHT_INTERVAL = 10000;
  constexpr size_t ENV_HISTORY_LEN = 90; // เก็บทุก 10 วินาที ย้อนหลัง ~15 นาที
  constexpr unsigned long ENV_HISTORY_INTERVAL = 10000;
  constexpr size_t RMS_HISTORY_LEN = 300; // เก็บทุก 1 วินาที ย้อนหลัง ~5 นาที
  constexpr unsigned long RMS_HISTORY_INTERVAL = 1000;
}
