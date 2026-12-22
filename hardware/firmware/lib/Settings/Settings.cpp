#include "Settings.h"
#include "Config.h"

Settings settings;

void Settings::begin()
{
  prefs_.begin("cricket", false);
  if (!prefs_.isKey("role"))
    prefs_.putInt("role", cfg::DEFAULT_NODE_ID); // ล็อก role ไว้ ไม่ให้เปลี่ยนตาม default ของ firmware ที่อัปเดตทีหลัง
  nodeId_ = prefs_.getInt("role", cfg::DEFAULT_NODE_ID);
  stage_ = prefs_.getString("stage", cfg::DEFAULT_STAGE);
  wifiSsid_ = prefs_.getString("ssid", "");
  wifiPass_ = prefs_.getString("wpass", "");
  tzOffsetSec_ = prefs_.getInt("tz", 0);
  wifiSleep_ = prefs_.getBool("wsleep", false);
  nightStart_ = prefs_.getInt("ns", 22);
  nightEnd_ = prefs_.getInt("ne", 8);
  nightOffMin_ = prefs_.getInt("ni", 5);
}

void Settings::setStage(const String &stage)
{
  stage_ = stage;
  prefs_.putString("stage", stage_);
}

void Settings::setRole(int nodeId) { prefs_.putInt("role", nodeId); }

void Settings::saveWifi(const String &ssid, const String &pass, bool keepPass)
{
  if (ssid.length() == 0)
  {
    prefs_.remove("ssid");
    prefs_.remove("wpass");
    return;
  }
  prefs_.putString("ssid", ssid);
  if (!keepPass)
    prefs_.putString("wpass", pass);
}

void Settings::setTzOffset(int32_t sec)
{
  if (sec == tzOffsetSec_)
    return;
  tzOffsetSec_ = sec;
  prefs_.putInt("tz", sec);
}

void Settings::setWifiSleep(bool on)
{
  wifiSleep_ = on;
  prefs_.putBool("wsleep", on);
}

void Settings::setNight(int start, int end, int offMin)
{
  nightStart_ = start;
  nightEnd_ = end;
  nightOffMin_ = offMin;
  prefs_.putInt("ns", start);
  prefs_.putInt("ne", end);
  prefs_.putInt("ni", offMin);
}

void Settings::followMain(bool sleep, int nightStart, int nightEnd, int nightOffMin, bool hasTz, int32_t tzOffsetSec)
{
  wifiSleep_ = sleep;
  nightStart_ = nightStart;
  nightEnd_ = nightEnd;
  nightOffMin_ = nightOffMin;
  if (hasTz)
    tzOffsetSec_ = tzOffsetSec;
}
