#include "Network.h"
#include <ESPmDNS.h>
#include <WiFi.h>
#include "Config.h"
#include "NodeLink.h"
#include "Recorder.h"
#include "Settings.h"
#include "WallClock.h"
#include "WebApp.h"

Network net;

bool Network::join(const char *ssid, const char *pass, int seconds)
{
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, pass);
  // ตั้งทันที ไม่รอต่อติด: ถ้าต่อช้า auto-reconnect จะต่อทีหลังและยังใช้ค่านี้
  WiFi.setTxPower(cfg::WIFI_TX_POWER);
  // main ใช้ MIN_MODEM เพราะต้องรับ mDNS ที่ส่งแบบ multicast ให้ครบ ส่วน node ตอบช้าลงไม่เกินราว 1 วินาที
  WiFi.setSleep(settings.isMain() ? WIFI_PS_MIN_MODEM : WIFI_PS_MAX_MODEM);
  Serial.print("Connecting to " + String(ssid));
  for (int i = 0; i < seconds * 2 && WiFi.status() != WL_CONNECTED; i++)
  {
    delay(500);
    Serial.print('.');
  }
  Serial.println();
  return WiFi.status() == WL_CONNECTED;
}

void Network::begin()
{
  WiFi.disconnect(true, true);
  const String &ssid = settings.wifiSsid();
  onFarm_ = ssid.length() > 0 && join(ssid.c_str(), settings.wifiPass().c_str(), 20);
  if (onFarm_)
  {
    Serial.println("Joined " + ssid + ", IP: " + WiFi.localIP().toString());
    wallClock.startNtp();
  }
  else if (settings.isMain())
  {
    // ไม่มีเครือข่ายหน้างานหรือต่อไม่ติด: เปิด AP เอง จะได้เข้าไปแก้ได้
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(cfg::AP_SSID, cfg::AP_PASSWORD);
    ap_ = true;
    WiFi.setTxPower(WIFI_POWER_11dBm); // ผู้ใช้อาจอยู่ไกลกว่า node ให้แรงกว่าโหมดเกาะเครือข่ายเล็กน้อย
    Serial.println("AP started, http://" + WiFi.softAPIP().toString());
  }
  else
  {
    join(cfg::AP_SSID, cfg::AP_PASSWORD, 15);
  }

  // เข้าเว็บด้วยชื่อแทน IP: main = cricket.local, node = cricket-node1.local (ต้องเริ่มก่อน NodeLink ซึ่งใช้หา main)
  mdnsHost_ = settings.isMain() ? String("cricket") : "cricket-node" + String(settings.nodeId());
  if (MDNS.begin(mdnsHost_.c_str()))
    MDNS.addService("http", "tcp", 80);
}

String Network::ip() const { return ap_ ? WiFi.softAPIP().toString() : WiFi.localIP().toString(); }
String Network::ssidShown() const { return onFarm_ ? settings.wifiSsid() : String(cfg::AP_SSID); }

time_t Network::triggerTime(bool forStart) const
{
  if (!wallClock.isSet())
    return 0;
  const time_t now = wallClock.now();
  // ตอนยังไม่ได้อัด ทุกบอร์ดเปิดวิทยุตลอด (ปิดเป็นรอบเฉพาะตอนอัด) จึงส่งถึงทันที
  if (forStart || !(settings.wifiSleep() && onFarm_))
    return now + 3; // เผื่อเวลา 3 วินาที
  const uint32_t P = wallClock.periodSec(), ph = (uint32_t)((now + 3) % P);
  if (ph + 8 < cfg::WIFI_ON_S + 3)
    return now + 4; // ช่วงเปิดปัจจุบันยังเหลือพอ
  return (time_t)(((now + 3) / P + 1) * P + 10); // ช่วงเปิดถัดไป บวก 10 วินาทีให้ทุกบอร์ดต่อติดและรับคำสั่ง
}

void Network::restartServices()
{
  MDNS.end();
  if (MDNS.begin(mdnsHost_.c_str()))
    MDNS.addService("http", "tcp", 80);
  web.restart();
}

void Network::radioOff(uint32_t now)
{
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
  radioOn_ = false;
  radioChangedMs_ = now;
}

void Network::radioOnAgain(uint32_t now)
{
  WiFi.mode(WIFI_STA);
  WiFi.begin(settings.wifiSsid().c_str(), settings.wifiPass().c_str());
  WiFi.setTxPower(cfg::WIFI_TX_POWER);
  WiFi.setSleep(WIFI_PS_MIN_MODEM);
  radioOn_ = true;
  rejoinPending_ = true;
  radioChangedMs_ = now;
}

// ค้างเปิดไว้ถ้ามีคนใช้หน้าเว็บของ main อยู่ ต้องมีนาฬิกาที่ตั้งแล้ว ไม่งั้นเปิดตลอด
void Network::manage()
{
  const uint32_t now = millis();
  const bool cycle = settings.wifiSleep() && onFarm_ && recorder.recording() && wallClock.isSet();
  const bool want = !cycle || wallClock.windowOpen(wallClock.now()) || recorder.hasSchedule() ||
                    (settings.isMain() && now - lastHttpMs_ < cfg::WIFI_ON_S * 1000UL);
  if (!radioOn_)
  {
    if (want)
      radioOnAgain(now);
    return;
  }
  if (rejoinPending_)
  {
    if (WiFi.status() == WL_CONNECTED)
    {
      rejoinPending_ = false;
      radioChangedMs_ = now;
      restartServices();
      if (!settings.isMain())
        nodeLink.requestRegister(); // node แจ้ง main ทุกครั้งที่ต่อติด รับนัดเริ่ม/หยุดและค่าตั้งค่า
    }
    else if (now - radioChangedMs_ > 20000)
    {
      rejoinPending_ = false; // ต่อไม่ติด ปล่อยให้ auto-reconnect ทำงาน
      if (cycle && !want)
        radioOff(now);
    }
    return;
  }
  if (cycle && !want && !nodeLink.registerPending() && WiFi.status() == WL_CONNECTED)
    radioOff(now);
}

void Network::restartIfStuck()
{
  if (settings.wifiSsid().length() && !onFarm_ && !recorder.recording() && WiFi.softAPgetStationNum() == 0 && millis() > 600000UL)
    ESP.restart();
}
