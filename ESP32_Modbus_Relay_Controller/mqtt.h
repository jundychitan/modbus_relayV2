/*
 * mqtt.h — MQTT (PubSubClient) with per-device topic namespace.
 *
 * <id> = configured Device ID (default relay-XXXXXX from the MAC). Location is NOT in topics.
 *
 *  Subscribed (commands)
 *    cmnd/<id>/relay/<1..24>   ON | OFF | TOGGLE | 1 | 0
 *    cmnd/<id>/relay/all       ON | OFF          (online modules only, 0.5 s between relays)
 *    cmnd/<id>/time            Unix epoch seconds (UTC), or {"epoch":1766160000}
 *    cmnd/<id>/state           (any payload)  -> republish every relay state
 *
 *  Published
 *    stat/<id>/relay/<1..24>   ON | OFF  (retained)  — on EVERY confirmed change, any source
 *    stat/<id>/event           {"relay":5,"state":"ON","source":"schedule","time":"..."}
 *    stat/<id>/time            {"result":"updated|unchanged|rejected","local":"..."}
 *    tele/<id>/heartbeat       every 10 s: {"id","name","location","uptime","rssi",...}
 *    tele/<id>/LWT             Online | Offline (retained, broker sends Offline on loss)
 */
#pragma once
#include <Arduino.h>
#include "relays.h"

void mqttBegin();
void mqttLoop();
bool mqttConnected();
void mqttPublishRelay(const RelayEvent& ev);
