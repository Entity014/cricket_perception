#include "Cluster.h"
#include <HTTPClient.h>
#include "Settings.h"

Cluster cluster;

Cluster::Slot *Cluster::touch(int nid)
{
  if (nid < 1 || nid > cfg::MAX_SECONDARY)
    return nullptr;
  Slot &s = slots_[nid - 1];
  s.lastMs = millis();
  return &s;
}

void Cluster::registerNode(int nid, const String &ip)
{
  Slot *s = touch(nid);
  if (!s || s->ip == ip)
    return;
  s->ip = ip;
  if (nid > count_)
    count_ = nid;
  Serial.println("Registered node" + String(nid) + " -> " + ip);
}

void Cluster::broadcast(const String &path)
{
  for (int i = 0; i < count_; i++)
  {
    HTTPClient http;
    String url = "http://" + slots_[i].ip + path;
    http.begin(url);
    http.setConnectTimeout(2000);
    http.setTimeout(2000);
    int code = http.GET();
    Serial.println("Sync -> " + url + " [" + String(code) + "]");
    http.end();
  }
}

String Cluster::json() const
{
  String json = "[";
  for (int i = 0; i < count_; i++)
  {
    if (i > 0)
      json += ",";
    const Slot &s = slots_[i];
    json += "{\"node\":" + String(i + 1) +
            ",\"ip\":\"" + s.ip + "\"" +
            ",\"stage\":\"" + s.stage + "\"" +
            ",\"temp\":" + String(s.temp, 1) +
            ",\"humidity\":" + String(s.hum, 1) +
            ",\"recording\":" + String(s.recording ? "true" : "false") +
            ",\"sdReady\":" + String(s.sdReady ? "true" : "false") +
            "}";
  }
  return json + "]";
}

String Cluster::settingsJson() const
{
  return String("{\"wsleep\":") + (settings.wifiSleep() ? 1 : 0) + ",\"ns\":" + settings.nightStart() + ",\"ne\":" + settings.nightEnd() +
         ",\"ni\":" + settings.nightOffMin() + ",\"tz\":" + settings.tzOffsetSec() + "}";
}
