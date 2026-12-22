#include "NodeLink.h"
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include "Config.h"
#include "Environment.h"
#include "Network.h"
#include "Recorder.h"
#include "Settings.h"
#include "Util.h"
#include "WallClock.h"

NodeLink nodeLink;

void NodeLink::attachEvents()
{
  if (settings.isMain())
    return;
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t)
               { nodeLink.requestRegister(); },
               ARDUINO_EVENT_WIFI_STA_GOT_IP);
}

String NodeLink::findMain()
{
  if (!net.onFarmNet())
    return cfg::MAIN_NODE_IP;
  IPAddress ip = MDNS.queryHost("cricket", 2000);
  return ip == IPAddress(0, 0, 0, 0) ? String("") : ip.toString();
}

void NodeLink::service()
{
  if (needRegister_ && !settings.isMain() && WiFi.status() == WL_CONNECTED)
  {
    needRegister_ = false;
    registerWithMain();
  }
}

void NodeLink::tick()
{
  if (++tick_ % 3 == 0)
    pushStatus(); // ไม่ทำอะไรบน main
}

// main ตอบกลับพร้อมค่าตั้งการปิดวิทยุ: node ใช้ตามเพื่อเปิดตรงกับ main (ไม่เก็บลง NVS)
void NodeLink::applyMainSettings(const String &body)
{
  if (body.indexOf("\"wsleep\"") < 0)
    return;
  settings.followMain(jsonLong(body, "wsleep") == 1, jsonLong(body, "ns"), jsonLong(body, "ne"), max(1L, jsonLong(body, "ni")),
                      body.indexOf("\"tz\"") >= 0, jsonLong(body, "tz")); // เขตเวลาเดียวกับ main
}

// sync state กับ main หลังลงทะเบียนสำเร็จ
void NodeLink::syncStateWithMain()
{
  HTTPClient http;
  http.begin("http://" + mainIp_ + "/status");
  http.setConnectTimeout(2000);
  http.setTimeout(2000);
  int code = http.GET();
  if (code != 200)
  {
    http.end();
    return;
  }
  String body = http.getString();
  http.end();

  const bool mainRecording = body.indexOf("\"recording\":true") >= 0;
  const long startAt = jsonLong(body, "startAt"), stopAt = jsonLong(body, "stopAt");
  const long now = (long)wallClock.now();
  const String id = "[Node" + String(settings.nodeId()) + "] ";

  // main นัดเวลาไว้แล้ว: ตั้งนัดเดียวกัน (ถ้านาฬิกาของเรายังไม่ตั้ง ข้ามไปทำตามสถานะปัจจุบัน)
  if (wallClock.isSet() && startAt > now - 1 && !mainRecording)
  {
    recorder.scheduleStart(startAt);
    Serial.println(id + "Start scheduled at " + String(startAt));
  }
  else if (wallClock.isSet() && stopAt > now - 1 && mainRecording)
  {
    recorder.scheduleStop(stopAt);
    if (!recorder.recording())
      recorder.start(); // เข้าร่วมกลางทางแล้วหยุดพร้อมกัน
  }
  else if (recorder.recording() && !mainRecording && !recorder.startAt())
  {
    Serial.println(id + "Main stopped — stopping local recording");
    recorder.stop();
  }
  else if (!recorder.recording() && mainRecording)
  {
    Serial.println(id + "Main is recording — joining with local stage: " + settings.stage());
    recorder.start();
  }
}

// ส่ง stage/temp/humidity/recording/sdReady ปัจจุบันให้ main เก็บไว้โชว์บน dashboard
void NodeLink::pushStatus()
{
  if (settings.isMain() || WiFi.status() != WL_CONNECTED)
    return;
  if (mainIp_.isEmpty())
    mainIp_ = findMain();
  if (mainIp_.isEmpty())
    return;
  HTTPClient http;
  http.begin("http://" + mainIp_ + "/nodestatus?node=" + String(settings.nodeId()) +
             "&stage=" + settings.stage() +
             "&temp=" + String(env.temperature(), 1) +
             "&humidity=" + String(env.humidity(), 1) +
             "&recording=" + String(recorder.recording() ? "1" : "0") +
             "&sdReady=" + String(recorder.sdOk() ? "1" : "0"));
  http.setConnectTimeout(2000);
  http.setTimeout(2000);
  int code = http.GET();
  if (code == 200)
    applyMainSettings(http.getString());
  http.end();
  // main เปลี่ยน IP หรือรีสตาร์ท: หาและลงทะเบียนใหม่
  if (code == 200)
    pushFails_ = 0;
  else if (++pushFails_ >= 2)
  {
    mainIp_ = "";
    needRegister_ = true;
    pushFails_ = 0;
  }
}

// แจ้ง IP และเลข node ให้ main ทราบ (ลอง 3 ครั้ง)
void NodeLink::registerWithMain()
{
  if (settings.isMain() || WiFi.status() != WL_CONNECTED)
    return;
  for (int attempt = 0; attempt < 3; attempt++)
  {
    if (mainIp_.isEmpty())
      mainIp_ = findMain(); // ใช้ IP ที่จำไว้ก่อน หาใหม่ (mDNS ช้า) เฉพาะเมื่อยังไม่มีหรือใช้ไม่ได้
    int code = 0;
    if (!mainIp_.isEmpty())
    {
      HTTPClient http;
      http.begin("http://" + mainIp_ + "/register?ip=" + WiFi.localIP().toString() + "&node=" + String(settings.nodeId()));
      http.setConnectTimeout(2000);
      http.setTimeout(2000);
      code = http.GET();
      if (code == 200)
        applyMainSettings(http.getString());
      http.end();
    }
    if (code == 200)
    {
      Serial.println("Registered with main node (attempt " + String(attempt + 1) + ")");
      syncStateWithMain();
      pushStatus(); // ส่งสถานะทันที ช่วงที่วิทยุเปิดอยู่
      return;
    }
    mainIp_ = "";
    for (int i = 0; i < 20; i++) // รอ 1 วินาที แต่ไม่ปล่อยให้ลงมือตามนัดช้า
    {
      recorder.service();
      delay(50);
    }
  }
  Serial.println("Failed to register with main node");
}
