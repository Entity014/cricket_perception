#include "WallClock.h"
#include <sys/time.h>
#include "Config.h"
#include "Settings.h"

WallClock wallClock;

String WallClock::iso() const
{
  if (!isSet())
    return "unset";
  const int32_t tz = settings.tzOffsetSec();
  time_t t = time(nullptr) + tz;
  struct tm tmv;
  gmtime_r(&t, &tmv);
  char b[24], z[8];
  strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S", &tmv);
  int m = abs(tz) / 60;
  snprintf(z, sizeof z, "%c%02d:%02d", tz < 0 ? '-' : '+', m / 60, m % 60);
  return String(b) + z;
}

String WallClock::fileStamp() const
{
  time_t t = time(nullptr) + settings.tzOffsetSec();
  struct tm tmv;
  gmtime_r(&t, &tmv);
  char b[20];
  strftime(b, sizeof b, "%Y%m%d-%H%M%S", &tmv);
  return String(b);
}

void WallClock::setFromPhone(long long epoch, int tzMinutesEast)
{
  if (!isSet() || llabs((long long)time(nullptr) - epoch) > 2)
  {
    struct timeval tv = {(time_t)epoch, 0};
    settimeofday(&tv, nullptr);
  }
  settings.setTzOffset(tzMinutesEast * 60);
}

void WallClock::startNtp() { configTime(0, 0, "pool.ntp.org", "time.google.com"); }

bool WallClock::isNight() const
{
  if (!isSet())
    return false;
  int h = ((time(nullptr) + settings.tzOffsetSec()) / 3600) % 24;
  if (h < 0)
    h += 24;
  const int s = settings.nightStart(), e = settings.nightEnd();
  return s <= e ? (h >= s && h < e) : (h >= s || h < e);
}

uint32_t WallClock::periodSec() const { return isNight() ? (uint32_t)settings.nightOffMin() * 60 : 60; }

bool WallClock::windowOpen(time_t t) const { return (uint32_t)((t + 3) % periodSec()) < cfg::WIFI_ON_S + 3; }
