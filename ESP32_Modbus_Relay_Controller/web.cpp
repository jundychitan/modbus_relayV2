/*
 * web.cpp — HTTP server.
 *
 * All POST bodies are application/x-www-form-urlencoded. All API responses are JSON.
 *
 *  Public
 *    GET  /login                login page
 *    POST /api/login            user, pass            -> sets SID cookie
 *    POST /api/logout
 *  Any logged-in user (User or Admin)
 *    GET  /                     app
 *    GET  /api/state            live status (relays, modules, time, identity, location)
 *    POST /api/relay            ch=1..NUM_RELAYS (32), state=on|off|toggle
 *    POST /api/all              state=on|off
 *    POST /api/time             epoch=<unix seconds UTC>   (applied if drift > 5 s)
 *    GET  /api/schedules
 *    POST /api/password         old, new, confirm     (own password; confirm must equal new)
 *  Admin only
 *    POST /api/schedules        data=<JSON array>
 *    GET  /api/config           POST /api/config  (saves + reboots)
 *    POST /api/names            n1..n32 (only the relays sent are changed)
 *    POST /api/boards           mod1..mod4=1 for connected boards (applied at once, no reboot)
 *    POST /api/wifi/scan        start a scan of nearby WiFi networks
 *    GET  /api/wifi/scan        {"state":"scanning|done|failed|idle","networks":[{ssid,rssi,ch,open}]}
 *    GET  /api/modbus           POST /api/modbus  op=read|set|scan, id=1..247
 *    GET  /api/users            POST /api/users   user, pass, role=admin|user (pass: new users only)
 *    POST /api/users/delete     user
 *    POST /api/users/reset      user  -> {"tempPass":"..."}  (random, must be changed by the user)
 *    POST /api/reboot           POST /api/factory-reset
 */
#include "web.h"
#include "web_pages.h"
#include "logo.h"
#include "config.h"
#include "settings.h"
#include "relays.h"
#include "scheduler.h"
#include "timekeeping.h"
#include "auth.h"
#include "wifi_net.h"
#include "mqtt.h"
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>

static AsyncWebServer server(HTTP_PORT);
static volatile uint32_t s_rebootAt = 0;
static volatile bool     s_factoryReset = false;

// ---------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------
static String param(AsyncWebServerRequest* r, const char* name) {
  if (r->hasParam(name, true))  return r->getParam(name, true)->value();
  if (r->hasParam(name, false)) return r->getParam(name, false)->value();
  return String();
}

static String sessionToken(AsyncWebServerRequest* r) {
  if (!r->hasHeader("Cookie")) return String();
  String c = r->header("Cookie");
  int i = c.indexOf("SID=");
  if (i < 0) return String();
  int e = c.indexOf(';', i);
  return c.substring(i + 4, e < 0 ? c.length() : e);
}

static void sendJson(AsyncWebServerRequest* r, int code, const String& body) {
  AsyncWebServerResponse* resp = r->beginResponse(code, "application/json", body);
  resp->addHeader("Cache-Control", "no-store");
  r->send(resp);
}

static void sendOk(AsyncWebServerRequest* r)                   { sendJson(r, 200, "{\"ok\":true}"); }
static void sendErr(AsyncWebServerRequest* r, int code, const String& msg) {
  String m = msg;
  m.replace("\"", "'");
  sendJson(r, code, "{\"ok\":false,\"error\":\"" + m + "\"}");
}

// Returns true if the caller has at least `need`. Otherwise sends 401/403 and returns false.
static bool requireRole(AsyncWebServerRequest* r, Role need, SessionInfo* out = nullptr) {
  SessionInfo s = authCheck(sessionToken(r));
  if (s.role == Role::None) { sendErr(r, 401, "login required"); return false; }
  if ((uint8_t)s.role < (uint8_t)need) { sendErr(r, 403, "admin rights required"); return false; }
  if (out) *out = s;
  return true;
}

static void scheduleReboot(uint32_t inMs) { s_rebootAt = millis() + inMs; if (!s_rebootAt) s_rebootAt = 1; }

// ---------------------------------------------------------------------------------------------
// Handlers
// ---------------------------------------------------------------------------------------------
static void handleState(AsyncWebServerRequest* r) {
  SessionInfo s;
  if (!requireRole(r, Role::User, &s)) return;
  JsonDocument d;
  d["id"]        = g_cfg.deviceId;
  d["name"]      = g_cfg.deviceName;
  d["location"]  = g_cfg.location;
  d["mac"]       = g_macStr;
  d["fw"]        = FW_VERSION;
  d["time"]      = timeLocalString();
  d["timeValid"] = timeIsValid();
  d["epoch"]     = timeIsValid() ? (uint32_t)time(nullptr) : 0;   // UTC, lets the UI check clock/TZ
  d["tz"]        = g_cfg.tz;
  d["maxSched"]  = MAX_SCHEDULES;
  d["uptime"]    = (uint32_t)(millis() / 1000);
  d["rssi"]      = networkRssi();
  d["ip"]        = networkStaIp();
  d["ap"]        = networkApActive();
  d["mqtt"]      = mqttConnected();
  d["mqttEn"]    = g_cfg.mqttEnabled;
  d["mqttStatus"]= mqttStatusText();
  d["restoring"] = relaysRestoring();
  d["user"]      = s.user;
  d["role"]      = s.role == Role::Admin ? "admin" : "user";
  JsonArray rel = d["relays"].to<JsonArray>();
  JsonArray nam = d["names"].to<JsonArray>();
  for (uint8_t i = 0; i < NUM_RELAYS; i++) { rel.add(relayGet(i) ? 1 : 0); nam.add(g_relayNames[i]); }
  JsonArray mod = d["modules"].to<JsonArray>();
  for (uint8_t m = 0; m < NUM_MODULES; m++) mod.add(moduleOnline(m));
  JsonArray men = d["modEn"].to<JsonArray>();          // board enabled (connected) in Config
  for (uint8_t m = 0; m < NUM_MODULES; m++) men.add(moduleEnabled(m));
  String out;
  serializeJson(d, out);
  sendJson(r, 200, out);
}

static void handleRelay(AsyncWebServerRequest* r) {
  if (!requireRole(r, Role::User)) return;
  int ch = param(r, "ch").toInt();
  String st = param(r, "state");
  st.toLowerCase();
  if (ch < 1 || ch > NUM_RELAYS) return sendErr(r, 400, "ch must be 1.." + String(NUM_RELAYS));
  if (!relayChannelEnabled(ch - 1))
    return sendErr(r, 400, "relay " + String(ch) + " is on board ID " + String((ch - 1) / RELAYS_PER_MODULE + 1) +
                           ", which is disabled in Config");
  bool ok;
  if      (st == "toggle") ok = relayToggle(ch - 1, RelaySource::Web);
  else if (st == "on" || st == "1")  ok = relayRequest(ch - 1, true,  RelaySource::Web);
  else if (st == "off" || st == "0") ok = relayRequest(ch - 1, false, RelaySource::Web);
  else return sendErr(r, 400, "state must be on|off|toggle");
  ok ? sendOk(r) : sendErr(r, 503, "command queue full");
}

static void handleAll(AsyncWebServerRequest* r) {
  if (!requireRole(r, Role::User)) return;
  String st = param(r, "state");
  st.toLowerCase();
  if (st != "on" && st != "off") return sendErr(r, 400, "state must be on|off");
  relayAll(st == "on", RelaySource::Web) ? sendOk(r) : sendErr(r, 503, "command queue full");
}

static void handleTime(AsyncWebServerRequest* r) {
  if (!requireRole(r, Role::User)) return;
  int64_t epoch = atoll(param(r, "epoch").c_str());
  int res = timeSyncFromEpoch(epoch, "web");
  sendJson(r, res < 0 ? 400 : 200,
           String("{\"ok\":") + (res >= 0 ? "true" : "false") + ",\"result\":\"" +
           (res > 0 ? "updated" : res == 0 ? "unchanged" : "rejected") + "\",\"time\":\"" + timeLocalString() + "\"}");
}

// Validate static IP settings. Returns "" if fine, else a message for the user.
static uint32_t ipU32(const IPAddress& a) { return ((uint32_t)a[0] << 24) | (a[1] << 16) | (a[2] << 8) | a[3]; }
static String checkStaticIp(const String& sIp, const String& sMask, const String& sGw,
                            const String& sD1, const String& sD2) {
  IPAddress ip, mask, gw, d;
  if (!ip.fromString(sIp))     return "IP address is not valid (e.g. 192.168.1.50)";
  if (!mask.fromString(sMask)) return "subnet mask is not valid (e.g. 255.255.255.0)";
  if (!gw.fromString(sGw))     return "gateway is not valid (e.g. 192.168.1.1)";
  if (sD1.length() && !d.fromString(sD1)) return "DNS 1 is not valid";
  if (sD2.length() && !d.fromString(sD2)) return "DNS 2 is not valid";
  uint32_t i = ipU32(ip), m = ipU32(mask), g = ipU32(gw), inv = ~m;
  if (m == 0 || (inv & (inv + 1)) != 0 || inv < 3) return "subnet mask is not valid (e.g. 255.255.255.0)";
  if ((i & m) != (g & m)) return "the gateway is not in the same subnet as the IP address";
  if ((i & inv) == 0 || (i & inv) == inv) return "the IP address is the network or broadcast address of the subnet";
  if ((g & inv) == 0 || (g & inv) == inv) return "the gateway is the network or broadcast address of the subnet";
  if (i == g) return "the IP address and the gateway must be different";
  if ((i >> 24) == 0 || (i >> 24) == 127 || (i >> 24) >= 224) return "the IP address is not usable";
  return "";
}

static void handleGetConfig(AsyncWebServerRequest* r) {
  if (!requireRole(r, Role::Admin)) return;
  JsonDocument d;
  d["deviceId"]   = g_cfg.deviceId;
  d["deviceName"] = g_cfg.deviceName;
  d["location"]   = g_cfg.location;
  d["ssid"]       = g_cfg.wifiSsid;
  d["apAutoOff"]  = g_cfg.apAutoOff;
  d["ipMode"]     = g_cfg.staticIp ? "static" : "dhcp";
  d["ipAddr"]     = g_cfg.ipAddr;
  d["ipMask"]     = g_cfg.ipMask;
  d["ipGw"]       = g_cfg.ipGateway;
  d["ipDns1"]     = g_cfg.ipDns1;
  d["ipDns2"]     = g_cfg.ipDns2;
  {
    JsonDocument cur;
    deserializeJson(cur, networkIpJson());
    d["ipCur"] = cur;                                   // what the station is using right now
  }
  d["mqttEn"]     = g_cfg.mqttEnabled;
  d["mqttHost"]   = g_cfg.mqttHost;
  d["mqttPort"]   = g_cfg.mqttPort;
  d["mqttUser"]   = g_cfg.mqttUser;
  d["tz"]         = g_cfg.tz;
  d["ntp"]        = g_cfg.ntpServer;
  JsonArray men = d["modEn"].to<JsonArray>();
  for (uint8_t m = 0; m < NUM_MODULES; m++) men.add((bool)(g_cfg.modulesEnabled & (1 << m)));
  d["timeTopic"]  = g_cfg.timeTopic;
  d["restore"]    = g_cfg.restoreOnBoot;
  d["mac"]        = g_macStr;
  d["defaultId"]  = defaultDeviceId();
  // Secrets are never sent back; blank field in the form = keep current value.
  d["wifiPassSet"] = g_cfg.wifiPass.length() > 0;
  d["mqttPassSet"] = g_cfg.mqttPass.length() > 0;
  String out;
  serializeJson(d, out);
  sendJson(r, 200, out);
}

static void handlePostConfig(AsyncWebServerRequest* r) {
  if (!requireRole(r, Role::Admin)) return;
  String apPass = param(r, "apPass");
  if (apPass.length() && apPass.length() < 8) return sendErr(r, 400, "AP password must be at least 8 characters");
  int port = param(r, "mqttPort").toInt();
  if (port < 1 || port > 65535) return sendErr(r, 400, "invalid MQTT port");

  bool staticIp = param(r, "ipMode") == "static";
  String ipA = param(r, "ipAddr"), ipM = param(r, "ipMask"), ipG = param(r, "ipGw"),
         ipD1 = param(r, "ipDns1"), ipD2 = param(r, "ipDns2");
  ipA.trim(); ipM.trim(); ipG.trim(); ipD1.trim(); ipD2.trim();
  if (staticIp) {
    String e = checkStaticIp(ipA, ipM, ipG, ipD1, ipD2);
    if (e.length()) return sendErr(r, 400, "Static IP: " + e);
  }

  String id = param(r, "deviceId");
  g_cfg.deviceId    = sanitizeDeviceId(id.length() ? id : defaultDeviceId());
  g_cfg.deviceName  = param(r, "deviceName");
  g_cfg.location    = param(r, "location");
  g_cfg.wifiSsid    = param(r, "ssid");
  if (param(r, "wifiPass").length()) g_cfg.wifiPass = param(r, "wifiPass");
  if (param(r, "clearWifiPass") == "1") g_cfg.wifiPass = "";
  if (apPass.length()) g_cfg.apPass = apPass;
  g_cfg.apAutoOff   = param(r, "apAutoOff") == "1";
  g_cfg.staticIp    = staticIp;
  if (staticIp) {                        // switching to DHCP keeps the last static values
    g_cfg.ipAddr = ipA; g_cfg.ipMask = ipM; g_cfg.ipGateway = ipG; g_cfg.ipDns1 = ipD1; g_cfg.ipDns2 = ipD2;
  }
  g_cfg.mqttEnabled = param(r, "mqttEn") == "1";
  // Broker host: accept "mqtt://host:1883/", "tcp://host" or "host:port" and keep just the host.
  String host = param(r, "mqttHost");
  host.trim();
  int sch = host.indexOf("://");
  if (sch >= 0) host = host.substring(sch + 3);
  int slash = host.indexOf('/');
  if (slash >= 0) host = host.substring(0, slash);
  int colon = host.lastIndexOf(':');
  if (colon > 0 && host.indexOf(':') == colon) {             // one colon = host:port (not IPv6)
    int p = host.substring(colon + 1).toInt();
    if (p >= 1 && p <= 65535) port = p;
    host = host.substring(0, colon);
  }
  g_cfg.mqttHost    = host;
  g_cfg.mqttPort    = port;
  g_cfg.mqttUser    = param(r, "mqttUser");
  if (param(r, "mqttPass").length()) g_cfg.mqttPass = param(r, "mqttPass");
  if (param(r, "clearMqttPass") == "1") g_cfg.mqttPass = "";
  g_cfg.tz          = param(r, "tz").length() ? param(r, "tz") : String(DEFAULT_TZ);
  g_cfg.ntpServer   = param(r, "ntp");
  g_cfg.timeTopic   = param(r, "timeTopic");
  g_cfg.timeTopic.trim();
  g_cfg.restoreOnBoot = param(r, "restore") == "1";
  settingsSave();
  Serial.println("[WEB] configuration saved, rebooting");
  sendJson(r, 200, "{\"ok\":true,\"reboot\":true,\"deviceId\":\"" + g_cfg.deviceId + "\"}");
  scheduleReboot(1500);
}

// Relay boards connected/not connected. Applied at once (no reboot): disabled boards stop being
// polled; boards that were just enabled get their saved relay states re-applied.
static void handleBoards(AsyncWebServerRequest* r) {
  if (!requireRole(r, Role::Admin)) return;
  uint8_t modEn = 0;
  for (uint8_t m = 0; m < NUM_MODULES; m++)
    if (param(r, ("mod" + String(m + 1)).c_str()) == "1") modEn |= (1 << m);
  if (!modEn) return sendErr(r, 400, "at least one relay board must be enabled");
  g_cfg.modulesEnabled = modEn;
  settingsSave();
  relaysSetEnabledModules(modEn);
  sendOk(r);
}

static void handleNames(AsyncWebServerRequest* r) {
  if (!requireRole(r, Role::Admin)) return;
  for (int i = 0; i < NUM_RELAYS; i++) {
    String key = "n" + String(i + 1);
    // Only relays the page sent: names of relays on disabled boards are not sent and stay as saved.
    if (!r->hasParam(key, true) && !r->hasParam(key, false)) continue;
    String v = param(r, key.c_str());
    v.trim();
    // keep at most 24 characters (not bytes), never cutting a UTF-8 character in half
    unsigned chars = 0, cut = 0;
    for (; cut < v.length(); cut++)
      if ((v[cut] & 0xC0) != 0x80 && ++chars > 24) break;
    v = v.substring(0, cut);
    g_relayNames[i] = v;
  }
  saveRelayNames();
  sendOk(r);
}

static void handleModbusPost(AsyncWebServerRequest* r) {
  if (!requireRole(r, Role::Admin)) return;
  String op = param(r, "op");
  bool ok;
  if      (op == "read") ok = modbusToolRequest(MbToolOp::ReadAddress);
  else if (op == "scan") ok = modbusToolRequest(MbToolOp::Scan);
  else if (op == "set") {
    int id = param(r, "id").toInt();
    if (id < 1 || id > 247) return sendErr(r, 400, "id must be 1..247");
    ok = modbusToolRequest(MbToolOp::SetAddress, id);
  } else return sendErr(r, 400, "op must be read|set|scan");
  ok ? sendOk(r) : sendErr(r, 409, "a Modbus tool operation is already running");
}

static void handleUsersPost(AsyncWebServerRequest* r) {
  if (!requireRole(r, Role::Admin)) return;
  String err;
  Role role = param(r, "role") == "admin" ? Role::Admin : Role::User;
  authUpsertUser(param(r, "user"), param(r, "pass"), role, err) ? sendOk(r) : sendErr(r, 400, err);
}

static void handleUsersReset(AsyncWebServerRequest* r) {
  SessionInfo s;
  if (!requireRole(r, Role::Admin, &s)) return;
  String temp, err;
  if (!authResetPassword(param(r, "user"), s.user, temp, err)) return sendErr(r, 400, err);
  sendJson(r, 200, "{\"ok\":true,\"tempPass\":\"" + temp + "\"}");   // alphabet needs no escaping
}

static void handleUsersDelete(AsyncWebServerRequest* r) {
  SessionInfo s;
  if (!requireRole(r, Role::Admin, &s)) return;
  String err;
  authDeleteUser(param(r, "user"), s.user, err) ? sendOk(r) : sendErr(r, 400, err);
}

static void handlePassword(AsyncWebServerRequest* r) {
  SessionInfo s;
  if (!requireRole(r, Role::User, &s)) return;
  String err;
  if (r->hasParam("confirm", true) && param(r, "confirm") != param(r, "new"))
    return sendErr(r, 400, "the new passwords don't match");
  authChangeOwnPassword(s.user, param(r, "old"), param(r, "new"), err) ? sendOk(r) : sendErr(r, 400, err);
}

static void handleLogin(AsyncWebServerRequest* r) {
  String token = authLogin(param(r, "user"), param(r, "pass"), r->client()->remoteIP().toString());
  if (token.isEmpty()) return sendErr(r, 401, "invalid credentials (or too many attempts - wait 30 s)");
  AsyncWebServerResponse* resp = r->beginResponse(200, "application/json", "{\"ok\":true}");
  resp->addHeader("Set-Cookie", "SID=" + token + "; Path=/; HttpOnly; SameSite=Strict");
  resp->addHeader("Cache-Control", "no-store");
  r->send(resp);
}

static void handleLogout(AsyncWebServerRequest* r) {
  authLogout(sessionToken(r));
  AsyncWebServerResponse* resp = r->beginResponse(200, "application/json", "{\"ok\":true}");
  resp->addHeader("Set-Cookie", "SID=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict");
  r->send(resp);
}

// Streams a buffer straight from flash without copying it to the heap. This "filler" form of
// beginResponse exists in both the legacy me-no-dev ESPAsyncWebServer 1.2.x and ESP32Async 3.x.
static void sendFlash(AsyncWebServerRequest* r, const char* type, const uint8_t* data, size_t len,
                      const char* cache) {
  AsyncWebServerResponse* resp = r->beginResponse(String(type), len,
      [data, len](uint8_t* buf, size_t maxLen, size_t index) -> size_t {
        size_t n = len - index;
        if (n > maxLen) n = maxLen;
        memcpy(buf, data + index, n);
        return n;
      });
  resp->addHeader("Cache-Control", cache);
  r->send(resp);
}

static void sendPage(AsyncWebServerRequest* r, const char* page) {
  sendFlash(r, "text/html", (const uint8_t*)page, strlen(page), "no-store");
}

// ---------------------------------------------------------------------------------------------
void webBegin() {
  server.on("/login", HTTP_GET, [](AsyncWebServerRequest* r) { sendPage(r, LOGIN_HTML); });
  // Public (the login page shows it); cached by the browser for a day.
  server.on("/logo.png", HTTP_GET, [](AsyncWebServerRequest* r) {
    sendFlash(r, "image/png", LOGO_PNG, sizeof(LOGO_PNG), "public, max-age=86400");
  });
  server.on("/", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (authCheck(sessionToken(r)).role == Role::None) { r->redirect("/login"); return; }
    sendPage(r, APP_HTML);
  });

  server.on("/api/login",  HTTP_POST, handleLogin);
  server.on("/api/logout", HTTP_POST, handleLogout);

  server.on("/api/state",  HTTP_GET,  handleState);
  server.on("/api/relay",  HTTP_POST, handleRelay);
  server.on("/api/all",    HTTP_POST, handleAll);
  server.on("/api/time",   HTTP_POST, handleTime);
  server.on("/api/password", HTTP_POST, handlePassword);

  server.on("/api/schedules", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!requireRole(r, Role::User)) return;
    sendJson(r, 200, schedulesToJson());
  });
  server.on("/api/schedules", HTTP_POST, [](AsyncWebServerRequest* r) {
    if (!requireRole(r, Role::Admin)) return;
    String err;
    schedulesFromJson(param(r, "data"), err) ? sendOk(r) : sendErr(r, 400, err);
  });

  server.on("/api/config", HTTP_GET,  handleGetConfig);
  server.on("/api/config", HTTP_POST, handlePostConfig);
  server.on("/api/names",  HTTP_POST, handleNames);
  server.on("/api/boards", HTTP_POST, handleBoards);

  server.on("/api/wifi/scan", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!requireRole(r, Role::Admin)) return;
    sendJson(r, 200, networkScanJson());
  });
  server.on("/api/wifi/scan", HTTP_POST, [](AsyncWebServerRequest* r) {
    if (!requireRole(r, Role::Admin)) return;
    networkRequestScan();
    sendOk(r);
  });

  server.on("/api/modbus", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!requireRole(r, Role::Admin)) return;
    sendJson(r, 200, modbusToolResult());
  });
  server.on("/api/modbus", HTTP_POST, handleModbusPost);

  server.on("/api/users", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!requireRole(r, Role::Admin)) return;
    sendJson(r, 200, authUsersJson());
  });
  // Register the more specific path first: "/api/users" would also match "/api/users/delete".
  server.on("/api/users/delete", HTTP_POST, handleUsersDelete);
  server.on("/api/users/reset",  HTTP_POST, handleUsersReset);
  server.on("/api/users", HTTP_POST, handleUsersPost);

  server.on("/api/reboot", HTTP_POST, [](AsyncWebServerRequest* r) {
    if (!requireRole(r, Role::Admin)) return;
    sendOk(r);
    scheduleReboot(1000);
  });
  server.on("/api/factory-reset", HTTP_POST, [](AsyncWebServerRequest* r) {
    if (!requireRole(r, Role::Admin)) return;
    sendOk(r);
    s_factoryReset = true;
    scheduleReboot(1000);
  });

  server.onNotFound([](AsyncWebServerRequest* r) { r->send(404, "text/plain", "Not found"); });
  server.begin();
  Serial.printf("[WEB] server listening on port %d\n", HTTP_PORT);
}

void webLoop() {
  if (s_rebootAt && (int32_t)(millis() - s_rebootAt) >= 0) {
    if (s_factoryReset) {
      Serial.println("[WEB] FACTORY RESET");
      settingsFactoryReset();
    } else {
      saveRelayStateMask(relayDesiredMask());   // flush pending (debounced) relay state
    }
    delay(100);
    ESP.restart();
  }
}
