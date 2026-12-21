#include "wifi_net.h"
#include "config.h"
#include "settings.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <ArduinoJson.h>

static bool     s_apActive   = false;
static bool     s_mdnsUp     = false;
static uint32_t s_lastStaTry = 0;
static bool     s_wasConnected = false;
static uint32_t s_disconnectedSince = 0;

// ---- WiFi scan state (requested from the async_tcp task, executed in loop()) ----
enum class ScanState : uint8_t { Idle, Requested, Running, Done, Failed };
static volatile ScanState s_scanState   = ScanState::Idle;
static uint32_t           s_scanStarted = 0;
static uint32_t           s_scanDoneAt  = 0;
static String             s_scanResult  = "[]";
static SemaphoreHandle_t  s_scanLock    = nullptr;
#define SCAN_TIMEOUT_MS   15000
#define SCAN_MAX_RESULTS  30

static void startAp() {
  if (s_apActive) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(g_macStr.c_str(), g_cfg.apPass.c_str());
  s_apActive = true;
  Serial.printf("[WIFI] AP '%s' up at %s\n", g_macStr.c_str(), WiFi.softAPIP().toString().c_str());
}

static void stopAp() {
  if (!s_apActive) return;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  s_apActive = false;
  Serial.println("[WIFI] AP disabled (STA connected, AP auto-off enabled)");
}

static void startMdns() {
  if (s_mdnsUp) MDNS.end();
  if (!MDNS.begin(g_cfg.deviceId.c_str())) {
    Serial.println("[MDNS] failed to start");
    s_mdnsUp = false;
    return;
  }
  MDNS.addService("http", "tcp", HTTP_PORT);
  MDNS.addServiceTxt("http", "tcp", "location", g_cfg.location.c_str());
  MDNS.addServiceTxt("http", "tcp", "mac", g_macStr.c_str());
  MDNS.addServiceTxt("http", "tcp", "fw", FW_VERSION);
  s_mdnsUp = true;
  Serial.printf("[MDNS] http://%s.local\n", g_cfg.deviceId.c_str());
}

// Build a de-duplicated (strongest BSSID per SSID), signal-sorted JSON list from the scan buffer.
static void collectScan(int n) {
  struct Net { String ssid; int rssi; int ch; bool open; };
  Net nets[SCAN_MAX_RESULTS];
  int count = 0;
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;                       // hidden networks: type the name manually
    int rssi = WiFi.RSSI(i);
    int k = 0;
    while (k < count && nets[k].ssid != ssid) k++;
    if (k < count) {                                    // same SSID seen (mesh / several APs)
      if (rssi > nets[k].rssi) { nets[k].rssi = rssi; nets[k].ch = WiFi.channel(i); }
      continue;
    }
    if (count >= SCAN_MAX_RESULTS) continue;
    nets[count++] = { ssid, rssi, WiFi.channel(i), WiFi.encryptionType(i) == WIFI_AUTH_OPEN };
  }
  // sort by signal strength, strongest first (insertion sort, n <= 30)
  for (int i = 1; i < count; i++)
    for (int j = i; j > 0 && nets[j].rssi > nets[j - 1].rssi; j--) std::swap(nets[j], nets[j - 1]);

  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (int i = 0; i < count; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = nets[i].ssid;
    o["rssi"] = nets[i].rssi;
    o["ch"]   = nets[i].ch;
    o["open"] = nets[i].open;
  }
  String out;
  serializeJson(doc, out);
  xSemaphoreTake(s_scanLock, portMAX_DELAY);
  s_scanResult = out;
  xSemaphoreGive(s_scanLock);
  Serial.printf("[WIFI] scan found %d networks (%d unique)\n", n, count);
}

static void scanLoop(uint32_t now) {
  if (s_scanState == ScanState::Requested) {
    // A pending STA connection attempt makes the driver refuse to scan, so stop it first;
    // the normal reconnect logic resumes after the scan.
    if (WiFi.status() != WL_CONNECTED) WiFi.disconnect(false, false);
    WiFi.scanDelete();
    int16_t r = WiFi.scanNetworks(true /*async*/, false /*hidden*/);
    if (r == WIFI_SCAN_FAILED) {
      Serial.println("[WIFI] scan could not start");
      s_scanState = ScanState::Failed;
    } else {
      s_scanState = ScanState::Running;
      s_scanStarted = now;
    }
    return;
  }
  if (s_scanState != ScanState::Running) return;
  int16_t n = WiFi.scanComplete();
  if (n >= 0) {
    collectScan(n);
    WiFi.scanDelete();
    s_scanDoneAt = now;
    s_scanState = ScanState::Done;
  } else if (n == WIFI_SCAN_FAILED || now - s_scanStarted > SCAN_TIMEOUT_MS) {
    Serial.println("[WIFI] scan failed");
    WiFi.scanDelete();
    s_scanState = ScanState::Failed;
  } else {
    return;                                             // still running
  }
  s_lastStaTry = now - STA_RETRY_INTERVAL_MS + 1000;    // reconnect STA ~1 s after the scan
}

void networkRequestScan() {
  if (s_scanState == ScanState::Requested || s_scanState == ScanState::Running) return;
  s_scanState = ScanState::Requested;
}

String networkScanJson() {
  const char* st = "idle";
  switch (s_scanState) {
    case ScanState::Requested:
    case ScanState::Running: st = "scanning"; break;
    case ScanState::Done:    st = "done";     break;
    case ScanState::Failed:  st = "failed";   break;
    default: break;
  }
  xSemaphoreTake(s_scanLock, portMAX_DELAY);
  String nets = s_scanResult;
  xSemaphoreGive(s_scanLock);
  uint32_t age = s_scanDoneAt ? (millis() - s_scanDoneAt) / 1000 : 0;
  return String("{\"state\":\"") + st + "\",\"age\":" + age + ",\"networks\":" + nets + "}";
}

// Static IP (if configured) must be set before every WiFi.begin(); DHCP needs nothing.
static void applyIpConfig() {
  if (!g_cfg.staticIp) return;
  IPAddress ip, mask, gw, d1, d2;
  if (!ip.fromString(g_cfg.ipAddr) || !mask.fromString(g_cfg.ipMask) || !gw.fromString(g_cfg.ipGateway)) {
    Serial.println("[WIFI] static IP settings incomplete - using DHCP");
    return;
  }
  if (!d1.fromString(g_cfg.ipDns1)) d1 = gw;              // DNS defaults to the gateway
  if (!d2.fromString(g_cfg.ipDns2)) d2 = IPAddress(0, 0, 0, 0);
  if (WiFi.config(ip, gw, mask, d1, d2))
    Serial.printf("[WIFI] static IP %s mask %s gw %s dns %s\n", g_cfg.ipAddr.c_str(), g_cfg.ipMask.c_str(),
                  g_cfg.ipGateway.c_str(), d1.toString().c_str());
  else
    Serial.println("[WIFI] WiFi.config() failed - using DHCP");
}

void networkBegin() {
  s_scanLock = xSemaphoreCreateMutex();
  WiFi.persistent(false);              // we store credentials ourselves in NVS
  WiFi.setHostname(g_cfg.deviceId.c_str());
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);                // lower latency for web/MQTT
  startAp();
  if (g_cfg.wifiSsid.length()) {
    applyIpConfig();
    WiFi.begin(g_cfg.wifiSsid.c_str(), g_cfg.wifiPass.c_str());
    s_lastStaTry = millis();
    Serial.printf("[WIFI] connecting to '%s'...\n", g_cfg.wifiSsid.c_str());
  } else {
    Serial.println("[WIFI] no station credentials - configure via AP");
  }
  startMdns();                          // reachable as <id>.local on the AP side too
}

void networkLoop() {
  uint32_t now = millis();
  bool connected = WiFi.status() == WL_CONNECTED;

  if (connected && !s_wasConnected) {
    Serial.printf("[WIFI] STA connected (%s), IP %s mask %s gw %s RSSI %d\n", g_cfg.staticIp ? "static" : "DHCP",
                  WiFi.localIP().toString().c_str(), WiFi.subnetMask().toString().c_str(),
                  WiFi.gatewayIP().toString().c_str(), WiFi.RSSI());
    startMdns();                        // re-announce on the new interface
  } else if (!connected && s_wasConnected) {
    Serial.println("[WIFI] STA connection lost");
    s_disconnectedSince = now;
  }
  s_wasConnected = connected;

  scanLoop(now);
  bool scanning = s_scanState == ScanState::Requested || s_scanState == ScanState::Running;

  // Station reconnect (paused while a scan is in progress)
  if (!scanning && !connected && g_cfg.wifiSsid.length() && now - s_lastStaTry > STA_RETRY_INTERVAL_MS) {
    s_lastStaTry = now;
    WiFi.disconnect(false, false);
    applyIpConfig();
    WiFi.begin(g_cfg.wifiSsid.c_str(), g_cfg.wifiPass.c_str());
  }

  // AP window logic
  bool windowOver = now > AP_ACTIVE_WINDOW_MS;
  if (windowOver && g_cfg.apAutoOff && connected) stopAp();
  // Fail-safe: if the station has been down for 60 s, bring the AP back so the unit is reachable.
  else if (!connected && !s_apActive && now - s_disconnectedSince > 60000) startAp();
}

bool   networkStaConnected() { return WiFi.status() == WL_CONNECTED; }
bool   networkApActive()     { return s_apActive; }
String networkStaIp()        { return networkStaConnected() ? WiFi.localIP().toString() : String(""); }
int    networkRssi()         { return networkStaConnected() ? WiFi.RSSI() : 0; }

String networkIpJson() {
  bool c = networkStaConnected();
  auto q = [&](IPAddress a) { return c && a != IPAddress(0, 0, 0, 0) ? a.toString() : String(""); };
  return String("{\"mode\":\"") + (g_cfg.staticIp ? "static" : "dhcp") + "\",\"ip\":\"" + q(WiFi.localIP()) +
         "\",\"mask\":\"" + q(WiFi.subnetMask()) + "\",\"gw\":\"" + q(WiFi.gatewayIP()) +
         "\",\"dns1\":\"" + q(WiFi.dnsIP(0)) + "\",\"dns2\":\"" + q(WiFi.dnsIP(1)) + "\"}";
}
