#include "WebApp.h"
#include <Update.h>
#include "Cluster.h"
#include "Config.h"
#include "Environment.h"
#include "Network.h"
#include "Recorder.h"
#include "Settings.h"
#include "Util.h"
#include "WallClock.h"

WebApp web;

// หน้าเว็บทั้งหน้า ฝังจาก web/index.html (board_build.embed_txtfiles ใน platformio.ini)
extern const char indexHtml[] asm("_binary_web_index_html_start");

void WebApp::begin()
{
  // ทุก node มี endpoints เหล่านี้ รวม "/" ด้วย เพราะทุก node ต้องตั้งค่าของตัวเองผ่านหน้าเว็บได้
  server_.on("/", HTTP_GET, [this] { handleIndex(); });
  server_.on("/status", HTTP_GET, [this] { sendStatus(); });
  server_.on("/history", HTTP_GET, [this] { handleHistory(); });
  server_.on("/sync/start", HTTP_GET, [this] { handleSyncStart(); });
  server_.on("/sync/stop", HTTP_GET, [this] { handleSyncStop(); });
  server_.on("/stage", HTTP_GET, [this] { handleGetStage(); });
  server_.on("/stage/set", HTTP_GET, [this] { handleSetStage(); });
  server_.on("/time/set", HTTP_GET, [this] { handleSetTime(); });
  server_.on("/wifi/sleep", HTTP_GET, [this] { handleSetWifiSleep(); });
  server_.on("/role/set", HTTP_GET, [this] { handleSetRole(); });
  server_.on("/wifi/set", HTTP_POST, [this] { handleSetWifi(); });
  server_.on("/files", HTTP_GET, [this] { handleFiles(); });
  server_.on("/download", HTTP_GET, [this] { handleDownload(); });
  server_.on("/delete", HTTP_POST, [this] { handleDelete(); });
  server_.on("/update", HTTP_POST, [this] { handleUpdateResult(); }, [this] { handleUpdateUpload(); });

  // main เพิ่ม endpoint คุมการอัดทั้งฟาร์ม + registration
  if (settings.isMain())
  {
    server_.on("/start", HTTP_GET, [this] { handleStart(); });
    server_.on("/stop", HTTP_GET, [this] { handleStop(); });
    server_.on("/register", HTTP_GET, [this] { handleRegister(); });
    server_.on("/nodestatus", HTTP_GET, [this] { handleNodeStatus(); });
  }
  server_.begin();
}

void WebApp::loop()
{
  const uint32_t t0 = millis();
  server_.handleClient();
  if (millis() - t0 > 30)
    net.noteHttp();
}

void WebApp::restart()
{
  server_.close();
  server_.begin();
}

void WebApp::handleIndex()
{
  net.noteHttp();
  server_.send_P(200, "text/html", indexHtml);
}

void WebApp::sendStatus()
{
  net.noteHttp();
  auto b = [](bool v) { return String(v ? "true" : "false"); };
  String json = "{";
  json += "\"recording\":" + b(recorder.recording()) + ",";
  json += "\"bursting\":" + b(recorder.fileOpen()) + ",";
  json += "\"elapsedMs\":" + String(recorder.elapsedMs()) + ",";
  json += "\"file\":\"" + recorder.filePath() + "\",";
  json += "\"bytes\":" + String(recorder.wavBytes()) + ",";
  json += "\"ip\":\"" + net.ip() + "\",";
  json += "\"sdReady\":" + b(recorder.sdOk()) + ",";
  json += "\"i2sReady\":" + b(recorder.micOk()) + ",";
  json += "\"label\":\"" + recorder.label() + "\",";
  json += "\"stage\":\"" + settings.stage() + "\",";
  json += "\"temp\":" + String(env.temperature(), 1) + ",";
  json += "\"humidity\":" + String(env.humidity(), 1) + ",";
  json += "\"node\":" + String(settings.nodeId()) + ",";
  json += "\"epoch\":" + String(wallClock.epochOrZero()) + ",";
  json += "\"time\":\"" + wallClock.iso() + "\",";
  json += "\"startAt\":" + String((unsigned long)recorder.startAt()) + ",\"stopAt\":" + String((unsigned long)recorder.stopAt()) + ",";
  json += "\"heap\":" + String(ESP.getFreeHeap()) + ",";
  json += "\"wsleep\":" + b(settings.wifiSleep()) + ",";
  json += "\"ns\":" + String(settings.nightStart()) + ",\"ne\":" + String(settings.nightEnd()) + ",\"ni\":" + String(settings.nightOffMin()) + ",";
  json += "\"ap\":" + b(net.apMode()) + ",";
  json += "\"ssid\":\"" + net.ssidShown() + "\",";
  json += "\"wifi\":\"" + settings.wifiSsid() + "\","; // ชื่อที่บันทึกไว้ (ไม่ส่งรหัสผ่านกลับ)
  json += "\"isMain\":" + b(settings.isMain()) + ",";
  json += "\"nodes\":" + String(cluster.count() + 1) + ",";
  json += "\"secondaries\":" + cluster.json() + "}";
  allowCors();
  reply(200, "application/json", json);
}

// เปิด CORS เพราะหน้า dashboard ของ main จะ fetch /history ของ node ข้าม IP โดยตรง (ไม่ผ่าน proxy)
void WebApp::handleHistory()
{
  allowCors();
  reply(200, "application/json", env.historyJson());
}

// --- คุมการอัด ---
// Main: นัดเวลาเริ่มอัดให้ทุกบอร์ดพร้อมกัน (ไม่มีนาฬิกา = เริ่มทันทีเหมือนเดิม)
void WebApp::handleStart()
{
  const time_t t = net.triggerTime(true);
  if (t == 0)
  {
    recorder.start();
    cluster.broadcast("/sync/start");
  }
  else if (!recorder.recording())
  {
    recorder.scheduleStart(t);
    cluster.broadcast("/sync/start?at=" + String((unsigned long)t));
  }
  sendStatus();
}

// Main: นัดเวลาหยุดพร้อมกัน; ถ้ายังไม่ถึงเวลาเริ่มก็ยกเลิกนัดเริ่ม
void WebApp::handleStop()
{
  const time_t t = net.triggerTime(false);
  if (recorder.startAt() && !recorder.recording())
  {
    recorder.cancelStart();
    cluster.broadcast("/sync/stop");
  }
  else if (t == 0)
  {
    recorder.stop();
    cluster.broadcast("/sync/stop");
  }
  else if (recorder.recording() && !(recorder.stopAt() && recorder.stopAt() > wallClock.now()))
  {
    // กดซ้ำไม่ขยับเวลาหยุดที่นัดไว้แล้วให้ช้าลง
    recorder.scheduleStop(t);
    // node ที่วิทยุหลับอยู่ส่งไม่ถึงและจะทำให้หน้าเว็บค้าง: ส่งเฉพาะตอนช่วงเปิดอยู่ ที่เหลือ node รับเองตอนต่อติดรอบหน้า
    if (t - wallClock.now() <= 6)
      cluster.broadcast("/sync/stop?at=" + String((unsigned long)t));
  }
  sendStatus();
}

// Node: main สั่งมา ใช้ label ของตัวเอง ไม่รับ label จาก main
void WebApp::handleSyncStart()
{
  const long at = server_.arg("at").toInt();
  if (at > 0 && wallClock.isSet())
    recorder.scheduleStart(at);
  else
  {
    recorder.cancelStart();
    recorder.start();
  }
  sendStatus();
}

void WebApp::handleSyncStop()
{
  const long at = server_.arg("at").toInt();
  if (at > 0 && wallClock.isSet())
    recorder.scheduleStop(at);
  else
  {
    recorder.cancelSchedule();
    recorder.stop();
  }
  sendStatus();
}

// --- main: node ลงทะเบียนและรายงานสถานะ ---
void WebApp::handleRegister()
{
  if (!server_.hasArg("ip") || !server_.hasArg("node"))
  {
    reply(400, "text/plain", "Missing ip or node");
    return;
  }
  const int nid = server_.arg("node").toInt();
  if (!cluster.touch(nid))
  {
    reply(400, "text/plain", "Invalid node");
    return;
  }
  cluster.registerNode(nid, server_.arg("ip"));
  reply(200, "application/json", cluster.settingsJson());
}

void WebApp::handleNodeStatus()
{
  if (!server_.hasArg("node"))
  {
    reply(400, "text/plain", "Missing node");
    return;
  }
  Cluster::Slot *s = cluster.touch(server_.arg("node").toInt());
  if (!s)
  {
    reply(400, "text/plain", "Invalid node");
    return;
  }
  if (server_.hasArg("stage"))
    s->stage = sanitizeLabel(server_.arg("stage"));
  if (server_.hasArg("temp"))
    s->temp = server_.arg("temp").toFloat();
  if (server_.hasArg("humidity"))
    s->hum = server_.arg("humidity").toFloat();
  if (server_.hasArg("recording"))
    s->recording = server_.arg("recording") == "1";
  if (server_.hasArg("sdReady"))
    s->sdReady = server_.arg("sdReady") == "1";
  reply(200, "application/json", cluster.settingsJson());
}

// --- ค่าตั้ง ---
void WebApp::handleGetStage()
{
  allowCors();
  reply(200, "application/json", "{\"stage\":\"" + settings.stage() + "\"}");
}

void WebApp::handleSetStage()
{
  if (!server_.hasArg("value"))
  {
    reply(400, "text/plain", "Missing value");
    return;
  }
  const String value = sanitizeLabel(server_.arg("value"));
  bool valid = false;
  for (size_t i = 0; i < cfg::STAGE_OPTIONS_COUNT; i++)
    if (value == cfg::STAGE_OPTIONS[i])
      valid = true;
  if (!valid)
  {
    reply(400, "text/plain", "Unknown stage value");
    return;
  }
  settings.setStage(value);
  Serial.println("[Node" + String(settings.nodeId()) + "] Stage set to: " + value);
  allowCors();
  reply(200, "application/json", "{\"stage\":\"" + value + "\"}");
}

// เปลี่ยน role (0 = main, 1-2 = node) แล้วรีสตาร์ท
void WebApp::handleSetRole()
{
  allowCors();
  const int v = server_.arg("value").toInt();
  if (!server_.hasArg("value") || v < 0 || v > cfg::MAX_SECONDARY)
  {
    reply(400, "text/plain", "Role must be 0, 1 or 2");
    return;
  }
  if (recorder.recording())
  {
    reply(409, "text/plain", "Stop recording first");
    return;
  }
  settings.setRole(v);
  reply(200, "text/plain", "OK");
  delay(500);
  ESP.restart();
}

// หน้าเว็บส่งเวลาจากมือถือมาตั้งนาฬิกา: epoch = วินาที UTC, tz = นาทีที่เขตเวลาอยู่ก่อน UTC
void WebApp::handleSetTime()
{
  allowCors();
  const long long epoch = server_.arg("epoch").toInt();
  const int tzMin = server_.arg("tz").toInt();
  if (epoch < 1700000000LL || tzMin < -720 || tzMin > 840)
  {
    reply(400, "text/plain", "Bad time");
    return;
  }
  wallClock.setFromPhone(epoch, tzMin);
  reply(200, "application/json", "{\"ok\":true}"); // หน้าเว็บอ่านด้วย .json()
}

void WebApp::handleSetWifiSleep()
{
  allowCors();
  settings.setWifiSleep(server_.arg("value") == "1");
  if (server_.hasArg("ns") && server_.hasArg("ne") && server_.hasArg("ni"))
  {
    const int ns = server_.arg("ns").toInt(), ne = server_.arg("ne").toInt(), ni = server_.arg("ni").toInt();
    if (ns >= 0 && ns < 24 && ne >= 0 && ne < 24 && ni >= 1 && ni <= 60)
      settings.setNight(ns, ne, ni);
  }
  reply(200, "application/json", "{\"ok\":true}");
}

// ตั้ง WiFi ของหน้างาน (ssid ว่าง = กลับไปใช้ Cricket-Audio) แล้วรีสตาร์ท
void WebApp::handleSetWifi()
{
  allowCors();
  const String ssid = server_.arg("ssid"), pass = server_.arg("pass");
  bool badName = ssid.length() > 32 || ssid.indexOf('"') >= 0 || ssid.indexOf('\\') >= 0;
  for (size_t i = 0; i < ssid.length(); i++)
    if ((uint8_t)ssid[i] < 32) // อักขระควบคุมทำให้ JSON ของ /status เสีย
      badName = true;
  if (badName)
  {
    reply(400, "text/plain", "Name: up to 32 characters, no quotes, backslashes or control characters");
    return;
  }
  if (pass.length() > 0 && (pass.length() < 8 || pass.length() > 63))
  {
    reply(400, "text/plain", "Password must be 8 to 63 characters, or empty");
    return;
  }
  if (recorder.recording())
  {
    reply(409, "text/plain", "Stop recording first");
    return;
  }
  settings.saveWifi(ssid, pass, server_.arg("keep") == "1"); // keep=1: เปลี่ยนแค่ชื่อ คงรหัสผ่านเดิมไว้
  reply(200, "text/plain", "OK");
  delay(500);
  ESP.restart();
}

// --- ไฟล์ ---
void WebApp::handleFiles()
{
  String json = "[";
  bool first = true;
  if (recorder.sdOk() && recorder.lock())
  {
    File root = SD.open("/");
    File folder = root.openNextFile();
    while (folder)
    {
      if (folder.isDirectory())
      {
        File file = folder.openNextFile();
        while (file)
        {
          if (!first)
            json += ",";
          json += "{\"name\":\"/" + String(folder.name()) + "/" + String(file.name()) + "\",\"size\":" + String(file.size()) + "}";
          first = false;
          file = folder.openNextFile();
        }
      }
      folder = root.openNextFile();
    }
    recorder.unlock();
  }
  allowCors();
  reply(200, "application/json", json + "]");
}

// ส่งแค่ 30 วินาทีแรก: ไฟล์เต็ม 100MB จะทำให้ web server ค้างหลายนาที ต้องถือ lock อยู่แล้วตอนเรียก
void WebApp::sendWavPreview(File &f)
{
  uint8_t buf[1024];
  if (f.read(buf, 44) != 44)
  {
    reply(404, "text/plain", "Not a WAV file");
    return;
  }
  uint32_t left = min<uint32_t>(f.size() - 44, 30 * cfg::SAMPLE_RATE * 2);
  for (int i = 0; i < 4; i++)
  {
    buf[4 + i] = (36 + left) >> (8 * i);
    buf[40 + i] = left >> (8 * i);
  }
  server_.setContentLength(44 + left);
  server_.send(200, "audio/wav", "");
  server_.sendContent(reinterpret_cast<const char *>(buf), 44);
  while (left > 0 && server_.client().connected())
  {
    int n = f.read(buf, min<uint32_t>(left, sizeof(buf)));
    if (n <= 0)
      break;
    server_.sendContent(reinterpret_cast<const char *>(buf), n);
    left -= n;
  }
}

// ลบไฟล์เดียว และลบโฟลเดอร์ session เมื่อว่างแล้ว
void WebApp::handleDelete()
{
  allowCors();
  const String path = server_.arg("file");
  if (!path.startsWith("/node") || path.indexOf("..") >= 0)
  {
    reply(400, "text/plain", "Bad file name");
    return;
  }
  if (!recorder.sdOk() || !recorder.lock())
  {
    reply(503, "text/plain", "SD not mounted");
    return;
  }
  if (recorder.recording()) // เช็คตอนถือ lock แล้ว กัน start แทรกระหว่างเช็คกับลบ
  {
    recorder.unlock();
    reply(409, "text/plain", "Stop recording first");
    return;
  }
  const bool ok = SD.remove(path);
  if (ok)
    SD.rmdir(path.substring(0, path.lastIndexOf('/'))); // ไม่สำเร็จเองถ้ายังมีไฟล์อยู่
  recorder.unlock();
  reply(ok ? 200 : 404, "text/plain", ok ? "OK" : "Not found");
}

void WebApp::handleDownload()
{
  if (!server_.hasArg("file"))
  {
    reply(400, "text/plain", "Missing file param");
    return;
  }
  if (!recorder.sdOk())
  {
    reply(503, "text/plain", "SD not mounted");
    return;
  }
  String path = server_.arg("file");
  if (!path.startsWith("/"))
    path = "/" + path;
  if (!recorder.lock())
    return;
  File f = SD.open(path, FILE_READ);
  if (!f)
  {
    recorder.unlock();
    reply(404, "text/plain", "Not found");
    return;
  }
  allowCors(); // หน้าเว็บ main fetch ไฟล์ของ node มาเล่น
  if (server_.hasArg("preview"))
    sendWavPreview(f);
  else
    server_.streamFile(f, "application/octet-stream");
  f.close();
  recorder.unlock();
}

// --- OTA ---
// ปฏิเสธถ้ากำลังอัดเสียงอยู่ เพราะ Update.write() แย่ง flash bandwidth กับ SD write ต่อเนื่อง เสี่ยงไฟล์เสีย
void WebApp::handleUpdateResult()
{
  server_.sendHeader("Connection", "close");
  allowCors();
  if (recorder.recording())
  {
    Update.abort(); // ไม่งั้น Update.begin() รอบหน้าจะปฏิเสธจนกว่าจะ reboot
    reply(409, "text/plain", "Rejected: recording in progress, stop first");
    return;
  }
  reply(200, "text/plain", Update.hasError() ? "FAIL" : "OK -- rebooting...");
  delay(500);
  ESP.restart();
}

void WebApp::handleUpdateUpload()
{
  HTTPUpload &upload = server_.upload();
  const String id = "[Node" + String(settings.nodeId()) + "] ";
  if (upload.status == UPLOAD_FILE_START)
  {
    if (recorder.recording())
    {
      Serial.println(id + "OTA rejected: recording in progress");
      return;
    }
    Serial.println(id + "OTA start: " + upload.filename);
    if (!Update.begin(UPDATE_SIZE_UNKNOWN))
      Update.printError(Serial);
  }
  else if (upload.status == UPLOAD_FILE_WRITE)
  {
    if (recorder.recording())
      return;
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize)
      Update.printError(Serial);
  }
  else if (upload.status == UPLOAD_FILE_END)
  {
    if (recorder.recording())
      return;
    if (Update.end(true))
      Serial.println(id + "OTA success: " + String(upload.totalSize) + " bytes");
    else
      Update.printError(Serial);
  }
}
