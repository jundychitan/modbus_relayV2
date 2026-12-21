/*
 * settings.cpp — Preferences-backed persistence of runtime configuration.
 */
#include "settings.h"
#include <Preferences.h>
#include <WiFi.h>
#include <esp_mac.h>

DeviceSettings g_cfg;
String g_macStr;
String g_relayNames[NUM_RELAYS];

static void computeMac() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);   // factory MAC: stable and unique per chip
  char buf[13];
  snprintf(buf, sizeof(buf), "%02X%02X%02X%02X%02X%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  g_macStr = buf;
}

String defaultDeviceId() {
  String s = "relay-" + g_macStr.substring(6);
  s.toLowerCase();
  return s;
}

String sanitizeDeviceId(const String& in) {
  // Valid for both an MQTT topic level and a DNS label: lowercase letters, digits, hyphen.
  String out;
  for (size_t i = 0; i < in.length() && out.length() < 32; i++) {
    char c = tolower(in[i]);
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') out += c;
    else if (c == '_' || c == ' ' || c == '.') out += '-';
  }
  while (out.startsWith("-")) out.remove(0, 1);
  while (out.endsWith("-"))   out.remove(out.length() - 1);
  if (out.isEmpty()) out = defaultDeviceId();
  return out;
}

void settingsLoad() {
  Preferences p;
  p.begin("cfg", true);
  g_cfg.deviceId     = sanitizeDeviceId(p.getString("devId", defaultDeviceId()));
  g_cfg.deviceName   = p.getString("devName", "Relay Controller");
  g_cfg.location     = p.getString("loc", "Unassigned");
  g_cfg.wifiSsid     = p.getString("ssid", "");
  g_cfg.wifiPass     = p.getString("wpass", "");
  g_cfg.apPass       = p.getString("apPass", AP_DEFAULT_PASSWORD);
  g_cfg.staticIp     = p.getBool("ipSt", false);          // DHCP unless set to static
  g_cfg.ipAddr       = p.getString("ipAd", "");
  g_cfg.ipMask       = p.getString("ipMk", "255.255.255.0");
  g_cfg.ipGateway    = p.getString("ipGw", "");
  g_cfg.ipDns1       = p.getString("ipD1", "");
  g_cfg.ipDns2       = p.getString("ipD2", "");
  g_cfg.apAutoOff    = p.getBool("apOff", true);
  g_cfg.mqttEnabled  = p.getBool("mqEn", false);
  g_cfg.mqttHost     = p.getString("mqHost", "");
  g_cfg.mqttPort     = p.getUShort("mqPort", MQTT_DEFAULT_PORT);
  g_cfg.mqttUser     = p.getString("mqUser", "");
  g_cfg.mqttPass     = p.getString("mqPass", "");
  g_cfg.tz           = p.getString("tz", DEFAULT_TZ);
  g_cfg.ntpServer    = p.getString("ntp", "");
  g_cfg.timeTopic    = p.isKey("tmTopic") ? p.getString("tmTopic", "") : String(DEFAULT_TIME_TOPIC);
  g_cfg.restoreOnBoot= p.getBool("restore", true);
  g_cfg.modulesEnabled = p.getUChar("modEn", ALL_MODULES_MASK) & ALL_MODULES_MASK;
  if (!g_cfg.modulesEnabled) g_cfg.modulesEnabled = ALL_MODULES_MASK;
  p.end();
  if (g_cfg.apPass.length() < 8) g_cfg.apPass = AP_DEFAULT_PASSWORD;
}

void settingsSave() {
  Preferences p;
  p.begin("cfg", false);
  p.putString("devId",   g_cfg.deviceId);
  p.putString("devName", g_cfg.deviceName);
  p.putString("loc",     g_cfg.location);
  p.putString("ssid",    g_cfg.wifiSsid);
  p.putString("wpass",   g_cfg.wifiPass);
  p.putString("apPass",  g_cfg.apPass);
  p.putBool  ("ipSt",    g_cfg.staticIp);
  p.putString("ipAd",    g_cfg.ipAddr);
  p.putString("ipMk",    g_cfg.ipMask);
  p.putString("ipGw",    g_cfg.ipGateway);
  p.putString("ipD1",    g_cfg.ipDns1);
  p.putString("ipD2",    g_cfg.ipDns2);
  p.putBool  ("apOff",   g_cfg.apAutoOff);
  p.putBool  ("mqEn",    g_cfg.mqttEnabled);
  p.putString("mqHost",  g_cfg.mqttHost);
  p.putUShort("mqPort",  g_cfg.mqttPort);
  p.putString("mqUser",  g_cfg.mqttUser);
  p.putString("mqPass",  g_cfg.mqttPass);
  p.putString("tz",      g_cfg.tz);
  p.putString("ntp",     g_cfg.ntpServer);
  p.putString("tmTopic", g_cfg.timeTopic);
  p.putBool  ("restore", g_cfg.restoreOnBoot);
  p.putUChar ("modEn",   g_cfg.modulesEnabled);
  p.end();
}

void settingsFactoryReset() {
  const char* spaces[] = {"cfg", "relay", "sched", "users", "names"};
  for (auto ns : spaces) {
    Preferences p;
    p.begin(ns, false);
    p.clear();
    p.end();
  }
}

uint32_t loadRelayStateMask() {
  Preferences p;
  p.begin("relay", true);
  uint32_t m = p.getULong("mask", 0);
  p.end();
  return m;
}

void saveRelayStateMask(uint32_t mask) {
  Preferences p;
  p.begin("relay", false);
  // Avoid needless flash writes. Check isKey() rather than using a sentinel default: with 32 relays
  // every 32-bit value (0xFFFFFFFF = all ON) is a real state.
  if (!p.isKey("mask") || p.getULong("mask", 0) != mask) p.putULong("mask", mask);
  p.end();
}

void loadRelayNames() {
  Preferences p;
  p.begin("names", true);
  for (int i = 0; i < NUM_RELAYS; i++) {
    char key[6];
    snprintf(key, sizeof(key), "n%d", i);
    g_relayNames[i] = p.getString(key, "");
  }
  p.end();
}

void saveRelayNames() {
  Preferences p;
  p.begin("names", false);
  for (int i = 0; i < NUM_RELAYS; i++) {
    char key[6];
    snprintf(key, sizeof(key), "n%d", i);
    if (g_relayNames[i].isEmpty()) p.remove(key);
    else p.putString(key, g_relayNames[i]);
  }
  p.end();
}

void settingsBegin() {
  computeMac();
  settingsLoad();
  loadRelayNames();
}
