#include "wifi_net.h"
#include "config.h"
#include "settings.h"
#include <WiFi.h>
#include <ESPmDNS.h>

static bool     s_apActive   = false;
static bool     s_mdnsUp     = false;
static uint32_t s_lastStaTry = 0;
static bool     s_wasConnected = false;
static uint32_t s_disconnectedSince = 0;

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

void networkBegin() {
  WiFi.persistent(false);              // we store credentials ourselves in NVS
  WiFi.setHostname(g_cfg.deviceId.c_str());
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);                // lower latency for web/MQTT
  startAp();
  if (g_cfg.wifiSsid.length()) {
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
    Serial.printf("[WIFI] STA connected, IP %s RSSI %d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
    startMdns();                        // re-announce on the new interface
  } else if (!connected && s_wasConnected) {
    Serial.println("[WIFI] STA connection lost");
    s_disconnectedSince = now;
  }
  s_wasConnected = connected;

  // Station reconnect
  if (!connected && g_cfg.wifiSsid.length() && now - s_lastStaTry > STA_RETRY_INTERVAL_MS) {
    s_lastStaTry = now;
    WiFi.disconnect(false, false);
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
