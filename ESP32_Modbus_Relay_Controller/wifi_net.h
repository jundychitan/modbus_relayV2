/*
 * wifi_net.h — WiFi AP+STA management and mDNS.
 *
 *  - Boots in WIFI_AP_STA. AP SSID = device MAC (e.g. "A1B2C3D4E5F6"), password from config
 *    (default "12345678"), AP IP 192.168.4.1.
 *  - If station credentials are stored, connects to that network and keeps retrying.
 *  - After AP_ACTIVE_WINDOW_MS (5 min) the AP is switched off IF "AP auto-off" is enabled
 *    AND the station is connected. If the station is not connected the AP is kept (or
 *    re-enabled) so the unit can never become unreachable.
 *  - mDNS: http://<deviceId>.local, plus an _http._tcp service record with location in TXT.
 *  - WiFi scan for the Config page: networkRequestScan() can be called from any task (web
 *    handler); the scan itself is started and collected in networkLoop(), asynchronously.
 */
#pragma once
#include <Arduino.h>

void   networkBegin();
void   networkLoop();
bool   networkStaConnected();
bool   networkApActive();
String networkStaIp();
int    networkRssi();
// Current station addressing as JSON: {"mode":"dhcp|static","ip","mask","gw","dns1","dns2"}
// (empty strings while not connected)
String networkIpJson();

// Nearby-network scan (non-blocking, about 2-6 s)
void   networkRequestScan();
// {"state":"idle|scanning|done|failed","age":<s since result>,"networks":[{"ssid","rssi","ch","open"}]}
String networkScanJson();
