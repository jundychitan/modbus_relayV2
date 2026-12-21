/*
 * settings.h — Runtime configuration + persistence (NVS via Preferences.h).
 *
 * NVS namespaces:
 *   "cfg"    : network / MQTT / identity / location / timezone
 *   "relay"  : last relay state bitmask (restored with staggered power-up)
 *   "sched"  : schedule table (binary blob)
 *   "users"  : user table (binary blob, salted SHA-256 password hashes)
 *   "names"  : optional friendly relay names
 */
#pragma once
#include <Arduino.h>
#include "config.h"

struct DeviceSettings {
  // Identity
  String deviceId;      // unique ID used for MQTT namespace, mDNS host name (default relay-XXXXXX)
  String deviceName;    // human friendly name (display only)
  String location;      // physical location tag (display + heartbeat only, NOT in topics)

  // WiFi station
  String wifiSsid;
  String wifiPass;

  // Station IP addressing (default DHCP)
  bool   staticIp;      // false = DHCP
  String ipAddr, ipMask, ipGateway, ipDns1, ipDns2;   // dotted quads; DNS optional

  // Access point
  String apPass;        // >= 8 chars
  bool   apAutoOff;     // true = disable AP 5 min after boot (only if STA is connected)

  // MQTT
  bool     mqttEnabled;
  String   mqttHost;
  uint16_t mqttPort;
  String   mqttUser;
  String   mqttPass;

  // Time
  String tz;            // POSIX TZ string
  String timeTopic;     // MQTT topic with the server's time broadcast; empty = not used
  String ntpServer;     // optional; empty = no NTP (time comes from MQTT / web only)

  // Behaviour
  uint8_t modulesEnabled; // bit m = board at Modbus ID m+1 is connected; others are never polled
  bool restoreOnBoot;   // restore last relay states with staggered power-up
};

extern DeviceSettings g_cfg;
extern String g_macStr;        // "AABBCCDDEEFF"
extern String g_relayNames[NUM_RELAYS];

void   settingsBegin();              // compute MAC, load everything
void   settingsLoad();
void   settingsSave();
void   settingsFactoryReset();       // wipe all namespaces

String defaultDeviceId();            // "relay-" + last 6 hex digits of MAC
String sanitizeDeviceId(const String& in);  // [a-z0-9-], max 32 chars

// Relay state persistence (bit i = relay i)
uint32_t loadRelayStateMask();
void     saveRelayStateMask(uint32_t mask);

// Relay names
void loadRelayNames();
void saveRelayNames();
