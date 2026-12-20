/*
 * ============================================================================================
 *  ESP32-S3 32-Channel Modbus RTU Relay Controller
 * ============================================================================================
 *  Target : ESP32-S3 (Mini / "D" variants, e.g. Waveshare ESP32-S3-Zero, LOLIN S3 Mini,
 *           ESP32-S3-DevKitC). Arduino-ESP32 core 3.x.
 *  Bus    : RS485 (MAX485 or auto-direction transceiver) on HardwareSerial(1), 9600 8N1
 *  Relays : 4 x 8-channel Modbus RTU relay boards, Modbus IDs 0x01, 0x02, 0x03, 0x04
 *
 *  Control paths (all equal, all produce MQTT state feedback after the board acknowledges):
 *    1. Local web UI (session login, Admin/User roles)
 *    2. Time schedules (daily/weekly, stored in NVS)
 *    3. MQTT commands  cmnd/<deviceId>/relay/<1..32>
 *
 *  Libraries (Library Manager names):
 *    - ModbusMaster        by Doc Walker          (>= 2.0.1)
 *    - PubSubClient        by Nick O'Leary        (>= 2.8)
 *    - ESPAsyncWebServer   by ESP32Async          (>= 3.6)   + dependency AsyncTCP by ESP32Async
 *    - ArduinoJson         by Benoit Blanchon     (>= 7.0)
 *    Built into the core: WiFi, ESPmDNS, Preferences, mbedtls
 *
 *  Arduino IDE board settings (ESP32S3 Dev Module or your exact board):
 *    USB CDC On Boot: Enabled (so Serial goes to the USB port on S3 Mini boards)
 *    Partition Scheme: Default 4MB with spiffs (or larger)
 *
 *  Module map
 *    config.h          compile-time pins/timing
 *    settings.*        NVS persistence (config, relay states, names)
 *    relays.*          Modbus driver task, command/event queues, staggered restore, ID tool
 *    scheduler.*       time-based events
 *    timekeeping.*     RTC, TZ, >5 s drift sync
 *    wifi_net.*        WIFI_AP_STA, 5-minute AP window, mDNS
 *    mqtt.*            namespaced topics, feedback, heartbeat, LWT
 *    auth.*            users, salted hashes, sessions
 *    web.*, web_pages.h  HTTP UI + JSON API
 * ============================================================================================
 */
#include "config.h"
#include "settings.h"
#include "relays.h"
#include "scheduler.h"
#include "timekeeping.h"
#include "wifi_net.h"
#include "mqtt.h"
#include "auth.h"
#include "web.h"

static uint32_t s_stateDirtyAt = 0;   // millis() of the last unsaved relay change (0 = clean)

// ---------------------------------------------------------------------------------------------
// Factory reset: hold the BOOT button (GPIO0) for FACTORY_RESET_HOLD_MS while running.
// ---------------------------------------------------------------------------------------------
static void checkFactoryButton() {
#if FACTORY_RESET_PIN >= 0
  static uint32_t pressedSince = 0;
  if (digitalRead(FACTORY_RESET_PIN) == LOW) {
    if (!pressedSince) pressedSince = millis();
    if (millis() - pressedSince > FACTORY_RESET_HOLD_MS) {
      Serial.println("[SYS] factory reset button held -> erasing settings");
      settingsFactoryReset();
      delay(200);
      ESP.restart();
    }
  } else {
    pressedSince = 0;
  }
#endif
}

// ---------------------------------------------------------------------------------------------
// Relay events from the Modbus task: publish feedback + persist (debounced)
// ---------------------------------------------------------------------------------------------
static void handleRelayEvents() {
  RelayEvent ev;
  uint8_t budget = 32;                  // don't starve the rest of loop() during bulk changes
  while (budget-- && relaysPollEvent(ev)) {
    Serial.printf("[RELAY] %2u -> %s (%s)\n", ev.ch + 1, ev.on ? "ON" : "OFF", relaySourceName(ev.source));
    mqttPublishRelay(ev);               // immediate state feedback for every source
    s_stateDirtyAt = millis();
    if (!s_stateDirtyAt) s_stateDirtyAt = 1;
  }
  if (s_stateDirtyAt && !relaysRestoring() && millis() - s_stateDirtyAt > STATE_SAVE_DEBOUNCE_MS) {
    saveRelayStateMask(relayDesiredMask());
    s_stateDirtyAt = 0;
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.printf("\n\n=== %s v%s ===\n", FW_NAME, FW_VERSION);
#if FACTORY_RESET_PIN >= 0
  pinMode(FACTORY_RESET_PIN, INPUT_PULLUP);
#endif

  settingsBegin();
  Serial.printf("[SYS] MAC %s  ID %s  Location '%s'\n",
                g_macStr.c_str(), g_cfg.deviceId.c_str(), g_cfg.location.c_str());

  // 1) Relays first: the staggered restore runs in the Modbus task while WiFi comes up.
  relaysSetEnabledModules(g_cfg.modulesEnabled);
  relaysBegin();
  uint32_t saved = g_cfg.restoreOnBoot ? loadRelayStateMask() : 0;
  Serial.printf("[SYS] restoring relay mask 0x%08lX with %d ms stagger\n", (unsigned long)saved, STAGGER_DELAY_MS);
  relaysStartRestore(saved);

  // 2) Everything else
  timeBegin();
  schedulerBegin();
  authBegin();
  networkBegin();
  mqttBegin();
  webBegin();
  Serial.printf("[SYS] AP SSID '%s' -> http://192.168.4.1  |  http://%s.local\n",
                g_macStr.c_str(), g_cfg.deviceId.c_str());
}

void loop() {
  networkLoop();
  mqttLoop();
  handleRelayEvents();
  schedulerLoop();
  webLoop();
  checkFactoryButton();
  delay(2);   // yield; Modbus and web run in their own tasks
}
