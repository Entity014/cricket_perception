#include "Environment.h"

Environment env;

void Environment::begin()
{
  if (cfg::DHT_ENABLED)
    dht_.begin();
}

bool Environment::update()
{
  if (!cfg::DHT_ENABLED || millis() - lastReadMs_ < cfg::DHT_INTERVAL)
    return false;
  lastReadMs_ = millis();
  float h = dht_.readHumidity();
  float t = dht_.readTemperature();
  if (isnan(h) || isnan(t))
  {
    Serial.println("DHT read failed");
    return false;
  }
  temp_ = t;
  hum_ = h;
  Serial.printf("DHT: %.1f C  %.1f %%\n", t, h);
  return true;
}

void Environment::tickHistory(float rms)
{
  if (millis() - lastEnvPushMs_ >= cfg::ENV_HISTORY_INTERVAL)
  {
    lastEnvPushMs_ = millis();
    tempHist_.push(temp_);
    humHist_.push(hum_);
  }
  if (millis() - lastRmsPushMs_ >= cfg::RMS_HISTORY_INTERVAL)
  {
    lastRmsPushMs_ = millis();
    rmsHist_.push(rms);
  }
}

String Environment::historyJson() const
{
  String json = "{\"temp\":[";
  tempHist_.appendJson(json, 1);
  json += "],\"humidity\":[";
  humHist_.appendJson(json, 1);
  json += "],\"rms\":[";
  rmsHist_.appendJson(json, 0);
  json += "],\"envIntervalMs\":" + String(cfg::ENV_HISTORY_INTERVAL) +
          ",\"rmsIntervalMs\":" + String(cfg::RMS_HISTORY_INTERVAL) + "}";
  return json;
}
