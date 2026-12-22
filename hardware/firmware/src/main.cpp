// Cricket recorder: บอร์ดอัดเสียงฝูงจิ้งหรีดหนึ่งบ่อ ลงการ์ด SD
// main.cpp ทำแค่เรียงลำดับการเริ่มต้นและวน loop งานจริงอยู่ในคลาสแต่ละตัว (ดู lib/)
//   Settings    ค่าตั้งถาวร (NVS)          WallClock   เวลาจริงและตารางเปิดวิทยุ
//   Environment อุณหภูมิ/ความชื้น/ประวัติ    Recorder    ไมค์ -> buffer -> SD และการนัดเวลาเริ่ม/หยุด
//   Network     WiFi, mDNS, ปิด/เปิดวิทยุ    Cluster     (main) ทะเบียน node และส่งคำสั่ง
//   NodeLink    (node) หา main, ลงทะเบียน    WebApp      หน้าเว็บและ API
#include <Arduino.h>
#include "Environment.h"
#include "Network.h"
#include "NodeLink.h"
#include "Recorder.h"
#include "Settings.h"
#include "WallClock.h"
#include "WebApp.h"

void setup()
{
  setCpuFrequencyMhz(80); // งานนี้เบามาก (22 kHz mono) 80 MHz พอ และเป็นขั้นต่ำที่ WiFi ใช้ได้
  Serial.begin(115200);

  settings.begin();
  Serial.println("[Node" + String(settings.nodeId()) + "] Stage loaded: " + settings.stage());
  recorder.initBuffers(); // ต้องมีก่อน NodeLink ลงทะเบียน ซึ่งอาจสั่ง start
  env.begin();
  recorder.beginHardware();

  nodeLink.attachEvents();
  net.begin();
  nodeLink.registerWithMain(); // ไม่ทำอะไรบน main
  web.begin();
  recorder.startTasks();
}

void loop()
{
  web.loop();
  nodeLink.service();
  net.restartIfStuck();
  delay(2); // ไม่งั้น loop วนเต็มความเร็วตลอดเวลา

  recorder.service();
  net.manage();

  if (env.update())
  {
    recorder.logEnvironment(env.temperature(), env.humidity());
    nodeLink.tick(); // ส่งสถานะให้ main ทุก ~30 วินาที (ไม่ทำอะไรบน main)
  }
  env.tickHistory(recorder.rms());
}
