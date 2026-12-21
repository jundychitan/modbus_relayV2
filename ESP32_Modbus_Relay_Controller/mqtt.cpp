#include "mqtt.h"
#include "config.h"
#include "settings.h"
#include "wifi_net.h"
#include "timekeeping.h"
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

static WiFiClient   s_net;
static PubSubClient s_mqtt(s_net);
static uint32_t     s_lastAttempt   = 0;
static uint32_t     s_lastHeartbeat = 0;
static String       s_cmndPrefix;   // "cmnd/<id>/"
static volatile bool s_namesDirty   = false;  // stat/<id>/names needs republishing
static volatile int  s_lastState    = 0;      // PubSubClient state() after the last failed attempt
static volatile bool s_attempted    = false;  // at least one attempt since boot
static volatile bool s_dnsFailed    = false;  // last attempt could not resolve the host name

static String topic(const char* kind, const String& leaf) {
  return String(kind) + "/" + g_cfg.deviceId + "/" + leaf;
}

static void publishRelayState(uint8_t ch, bool on) {
  s_mqtt.publish(topic("stat", "relay/" + String(ch + 1)).c_str(), on ? "ON" : "OFF", true);
}

static void publishAllStates() {
  for (uint8_t ch = 0; ch < NUM_RELAYS; ch++)
    if (relayChannelEnabled(ch)) publishRelayState(ch, relayGet(ch));   // disabled boards: nothing to report
}

// Publish a JSON document of any size (beginPublish() is not limited by the MQTT buffer size).
static void publishJson(const String& t, const JsonDocument& d, bool retained) {
  String out;
  serializeJson(d, out);
  if (s_mqtt.beginPublish(t.c_str(), out.length(), retained)) {
    s_mqtt.write((const uint8_t*)out.c_str(), out.length());
    s_mqtt.endPublish();
  }
}

// Retained list of all relays with their names, so a server knows what each relay is.
static void publishNames() {
  JsonDocument d;
  JsonArray a = d["relays"].to<JsonArray>();
  for (uint8_t ch = 0; ch < NUM_RELAYS; ch++) {
    JsonObject o = a.add<JsonObject>();
    o["relay"]     = ch + 1;
    o["name"]      = g_relayNames[ch];
    o["installed"] = (bool)(g_cfg.modulesEnabled & (1 << (ch / RELAYS_PER_MODULE)));
  }
  publishJson(topic("stat", "names"), d, true);
  s_namesDirty = false;
}

void mqttNamesChanged() { s_namesDirty = true; }

static void publishHeartbeat() {
  JsonDocument d;
  d["id"]       = g_cfg.deviceId;
  d["name"]     = g_cfg.deviceName;
  d["location"] = g_cfg.location;
  d["mac"]      = g_macStr;
  d["fw"]       = FW_VERSION;
  d["uptime"]   = (uint32_t)(millis() / 1000);
  d["rssi"]     = networkRssi();
  d["ip"]       = networkStaIp();
  d["heap"]     = ESP.getFreeHeap();
  d["time"]     = timeLocalString();
  d["epoch"]    = timeIsValid() ? (uint32_t)time(nullptr) : 0;
  d["relays"]   = relayMask();                      // bit0 = relay 1
  JsonArray nm = d["names"].to<JsonArray>();        // names[0] = relay 1
  for (uint8_t ch = 0; ch < NUM_RELAYS; ch++) nm.add(g_relayNames[ch]);
  JsonArray mods = d["modules"].to<JsonArray>();
  for (uint8_t m = 0; m < NUM_MODULES; m++) mods.add(moduleOnline(m));
  JsonArray men = d["modEn"].to<JsonArray>();                // false = board disabled in Config
  for (uint8_t m = 0; m < NUM_MODULES; m++) men.add(moduleEnabled(m));
  d["ap"]       = networkApActive();
  publishJson(topic("tele", "heartbeat"), d, false);
}

static bool parseOnOff(String p, bool& on, bool& toggle) {
  p.trim();
  p.toUpperCase();
  toggle = false;
  if (p == "ON" || p == "1" || p == "TRUE")  { on = true;  return true; }
  if (p == "OFF" || p == "0" || p == "FALSE") { on = false; return true; }
  if (p == "TOGGLE")                          { toggle = true; return true; }
  return false;
}

// Shared server time broadcast, e.g. topic server_data/timeSync with payload
//   {"time": "2026-12-20T16:31:18+08:00"}   (also accepted: a "timeSync = " prefix before the JSON,
//   a bare ISO time, or {"epoch": 1766219478}). Applied only if the RTC is off by > 5 s.
static void onServerTime(const String& p) {
  int64_t epoch = 0;
  bool ok = false;
  int brace = p.indexOf('{');
  if (brace >= 0) {
    JsonDocument d;
    if (!deserializeJson(d, p.c_str() + brace)) {
      if (d["time"].is<const char*>())  ok = timeParseIso(d["time"].as<const char*>(), epoch);
      else if (d["epoch"].is<int64_t>()) { epoch = d["epoch"].as<int64_t>(); ok = true; }
    }
  } else {
    String v = p; v.trim();
    int eq = v.indexOf('=');
    if (eq >= 0) { v = v.substring(eq + 1); v.trim(); }
    ok = timeParseIso(v.c_str(), epoch);
  }
  if (!ok) {
    Serial.printf("[TIME] could not read the time in %s: %s\n", g_cfg.timeTopic.c_str(), p.c_str());
    return;
  }
  if (epoch > 100000000000LL) epoch /= 1000;    // milliseconds
  timeSyncFromEpoch(epoch, "mqtt server time");  // logs only when the clock is actually changed
}

static void onMessage(char* topicC, uint8_t* payload, unsigned int len) {
  String t(topicC);
  String p;
  p.reserve(len);
  for (unsigned int i = 0; i < len; i++) p += (char)payload[i];
  if (g_cfg.timeTopic.length() && t == g_cfg.timeTopic) { onServerTime(p); return; }
  if (!t.startsWith(s_cmndPrefix)) return;
  String leaf = t.substring(s_cmndPrefix.length());
  Serial.printf("[MQTT] <- %s : %s\n", t.c_str(), p.c_str());

  if (leaf.startsWith("relay/")) {
    String which = leaf.substring(6);
    bool on = false, toggle = false;
    if (!parseOnOff(p, on, toggle)) return;
    if (which == "all") {
      if (!toggle) relayAll(on, RelaySource::Mqtt);
      return;
    }
    int n = which.toInt();
    if (n < 1 || n > NUM_RELAYS) return;
    if (!relayChannelEnabled(n - 1)) {
      Serial.printf("[MQTT] relay %d ignored: its board is disabled in Config\n", n);
      return;
    }
    if (toggle) relayToggle(n - 1, RelaySource::Mqtt);
    else        relayRequest(n - 1, on, RelaySource::Mqtt);
    // Feedback is published by loop() once the board has acknowledged the write.
  } else if (leaf == "time") {
    int64_t epoch = 0;
    p.trim();
    if (p.startsWith("{")) {
      JsonDocument d;
      if (!deserializeJson(d, p)) epoch = d["epoch"] | (int64_t)0;
    } else {
      epoch = atoll(p.c_str());
    }
    if (epoch > 100000000000LL) epoch /= 1000;    // accept milliseconds too
    int r = timeSyncFromEpoch(epoch, "mqtt");
    String resp = String("{\"result\":\"") + (r > 0 ? "updated" : r == 0 ? "unchanged" : "rejected") +
                  "\",\"local\":\"" + timeLocalString() + "\"}";
    s_mqtt.publish(topic("stat", "time").c_str(), resp.c_str());
  } else if (leaf == "state") {
    publishAllStates();
    publishNames();
  } else if (leaf == "names") {
    publishNames();
  }
}

static void tryConnect() {
  s_mqtt.setServer(g_cfg.mqttHost.c_str(), g_cfg.mqttPort);
  // Client ID = device ID + MAC tail: unique on the broker even if two units share a Device ID.
  String clientId = g_cfg.deviceId + "-" + g_macStr.substring(8);
  String lwt = topic("tele", "LWT");
  s_attempted = true;
  // Resolve names first so a DNS failure is reported as such (PubSubClient only says "-2").
  IPAddress ip;
  s_dnsFailed = !ip.fromString(g_cfg.mqttHost) && !WiFi.hostByName(g_cfg.mqttHost.c_str(), ip);
  if (s_dnsFailed) {
    Serial.printf("[MQTT] cannot resolve broker host '%s'\n", g_cfg.mqttHost.c_str());
    return;
  }
  bool ok;
  if (g_cfg.mqttUser.length())
    ok = s_mqtt.connect(clientId.c_str(), g_cfg.mqttUser.c_str(), g_cfg.mqttPass.c_str(),
                        lwt.c_str(), 1, true, "Offline");
  else
    ok = s_mqtt.connect(clientId.c_str(), lwt.c_str(), 1, true, "Offline");
  if (!ok) {
    s_lastState = s_mqtt.state();
    Serial.printf("[MQTT] connect to %s:%u failed, state=%d\n", g_cfg.mqttHost.c_str(), g_cfg.mqttPort, s_mqtt.state());
    return;
  }
  Serial.printf("[MQTT] connected as %s\n", clientId.c_str());
  s_mqtt.publish(lwt.c_str(), "Online", true);
  s_mqtt.subscribe((s_cmndPrefix + "#").c_str(), 1);
  if (g_cfg.timeTopic.length()) {
    s_mqtt.subscribe(g_cfg.timeTopic.c_str(), 0);
    Serial.printf("[MQTT] listening for server time on %s\n", g_cfg.timeTopic.c_str());
  }
  publishAllStates();      // bring retained states up to date after an outage
  publishNames();
  publishHeartbeat();
  s_lastHeartbeat = millis();
}

void mqttBegin() {
  s_cmndPrefix = "cmnd/" + g_cfg.deviceId + "/";
  s_mqtt.setBufferSize(MQTT_BUFFER_SIZE);
  s_mqtt.setKeepAlive(30);
  s_mqtt.setSocketTimeout(3);
  s_mqtt.setCallback(onMessage);
}

void mqttLoop() {
  if (!g_cfg.mqttEnabled || g_cfg.mqttHost.isEmpty() || !networkStaConnected()) return;
  uint32_t now = millis();
  if (!s_mqtt.connected()) {
    if (now - s_lastAttempt >= MQTT_RECONNECT_MS || s_lastAttempt == 0) {
      s_lastAttempt = now;
      tryConnect();
    }
    return;
  }
  s_mqtt.loop();
  if (s_namesDirty) publishNames();
  if (now - s_lastHeartbeat >= HEARTBEAT_INTERVAL_MS) {
    s_lastHeartbeat = now;
    publishHeartbeat();
  }
}

bool mqttConnected() { return s_mqtt.connected(); }

String mqttStatusText() {
  const String hp = g_cfg.mqttHost + ":" + String(g_cfg.mqttPort);
  if (!g_cfg.mqttEnabled)       return "disabled - set Enabled to Yes";
  if (g_cfg.mqttHost.isEmpty()) return "no broker host set";
  if (!networkStaConnected())   return "waiting for WiFi - the device is not connected to your network";
  if (s_mqtt.connected())       return "connected to " + hp;
  String h = g_cfg.mqttHost; h.toLowerCase();
  if (h == "localhost" || h.startsWith("127."))
    return "'" + g_cfg.mqttHost + "' means this ESP32 itself - enter the broker computer's LAN IP address instead";
  if (h == networkStaIp())
    return g_cfg.mqttHost + " is this ESP32's own address - enter the broker computer's LAN IP address instead";
  if (!s_attempted)             return "connecting to " + hp + "...";
  if (s_dnsFailed)              return "cannot find host '" + g_cfg.mqttHost + "' - check the name or use the broker's IP address";
  String why;
  switch (s_lastState) {
    case -4: why = "the broker did not answer in time"; break;
    case -3: case -1: why = "the connection was dropped"; break;
    case -2: why = "cannot reach it - wrong IP/port, the broker only listens on localhost "
                   "(Mosquitto 2: add 'listener 1883 0.0.0.0'), or a firewall blocks the port"; break;
    case 1:  why = "the broker does not support MQTT 3.1.1"; break;
    case 2:  why = "the broker rejected the client ID"; break;
    case 3:  why = "the broker is unavailable"; break;
    case 4:  why = "wrong username or password"; break;
    case 5:  why = "not authorized - check the user and the broker's ACL"; break;
    default: why = "error " + String(s_lastState); break;
  }
  return "not connected to " + hp + ": " + why + " (retrying every " + String(MQTT_RECONNECT_MS / 1000) + " s)";
}

void mqttPublishRelay(const RelayEvent& ev) {
  if (!s_mqtt.connected()) return;   // states are republished (retained) on reconnect
  publishRelayState(ev.ch, ev.on);
  JsonDocument d;
  d["relay"]  = ev.ch + 1;
  d["name"]   = g_relayNames[ev.ch];
  d["state"]  = ev.on ? "ON" : "OFF";
  d["source"] = relaySourceName(ev.source);
  d["time"]   = timeLocalString();
  char buf[256];
  size_t n = serializeJson(d, buf, sizeof(buf));
  s_mqtt.publish(topic("stat", "event").c_str(), (const uint8_t*)buf, n, false);
}
