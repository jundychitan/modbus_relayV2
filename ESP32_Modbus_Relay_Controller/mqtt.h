/*
 * mqtt.h — MQTT (PubSubClient) with per-device topic namespace.
 *
 * <id> = configured Device ID (default relay-XXXXXX from the MAC). Location is NOT in topics.
 *
 *  Subscribed (commands)
 *    cmnd/<id>/relay/<1..32>   ON | OFF | TOGGLE | 1 | 0
 *    cmnd/<id>/relay/all       ON | OFF          (online modules only, 0.5 s between relays)
 *    cmnd/<id>/time            Unix epoch seconds (UTC), or {"epoch":1766160000}
 *    cmnd/<id>/state           (any payload)  -> republish every relay state and the names
 *    cmnd/<id>/names           (any payload)  -> republish stat/<id>/names
 *
 *  Published
 *    stat/<id>/relay/<1..32>   ON | OFF  (retained)  — on EVERY confirmed change, any source
 *    stat/<id>/event           {"relay":5,"name":"Pump","state":"ON","source":"schedule","time":"..."}
 *    stat/<id>/names           (retained) {"relays":[{"relay":1,"name":"Hall lights","installed":true},...]}
 *                              on connect and whenever names or the installed boards change
 *    stat/<id>/time            {"result":"updated|unchanged|rejected","local":"..."}
 *    tele/<id>/heartbeat       every 10 s: {"id","name","location","uptime","rssi",...,"relays":<bitmask>,
 *                              "names":["Hall lights",...] (names[0] = relay 1), ...}
 *    tele/<id>/LWT             Online | Offline (retained, broker sends Offline on loss)
 */
#pragma once
#include <Arduino.h>
#include "relays.h"

void mqttBegin();
void mqttLoop();
bool mqttConnected();
// Plain-language connection status for the web UI, e.g. "connected to 192.168.1.50:1883" or
// "cannot reach 192.168.1.50:1883 - ...". Safe to call from the web server task.
String mqttStatusText();
// Relay names or installed boards changed: republish stat/<id>/names (from any task; sent by mqttLoop).
void mqttNamesChanged();
void mqttPublishRelay(const RelayEvent& ev);
