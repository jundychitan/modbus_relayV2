/*
 * config.h — Compile-time configuration for the ESP32-S3 32-channel Modbus relay controller.
 *
 * Everything that is likely to differ between boards / installations at BUILD time lives here.
 * Everything that differs between DEPLOYED UNITS (WiFi, MQTT, Device ID, Location, ...) is
 * runtime configuration, stored in NVS (Preferences) and edited from the web Config page.
 */
#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------------------------------------
// Firmware identity
// ---------------------------------------------------------------------------------------------
#define FW_NAME     "ESP32S3-ModbusRelay24"
#define FW_VERSION  "1.0.0"

// ---------------------------------------------------------------------------------------------
// RS485 / Modbus RTU wiring (ESP32-S3 Mini / ESP32-S3 "D" style boards)
//   Any free GPIOs work on the S3 thanks to the GPIO matrix. Avoid GPIO 0/3/45/46 (strapping),
//   GPIO 19/20 (native USB) and 26-37 (flash/PSRAM on many modules).
// ---------------------------------------------------------------------------------------------
#define RS485_RX_PIN        18      // MAX485 RO  -> ESP RX
#define RS485_TX_PIN        17      // MAX485 DI  <- ESP TX
#define RS485_DE_RE_PIN     21      // MAX485 DE+RE tied together. Set to -1 for auto-direction
                                    // transceivers (e.g. many "TTL to RS485" boards with no DE pin)
#define RS485_UART_NUM      1       // HardwareSerial(1)
#define MODBUS_BAUD         9600    // Relay boards ship at 9600 8N1
#define MODBUS_CONFIG       SERIAL_8N1

// ---------------------------------------------------------------------------------------------
// Relay topology
// ---------------------------------------------------------------------------------------------
#define NUM_MODULES          4      // relay boards at Modbus IDs 1..NUM_MODULES
#define RELAYS_PER_MODULE    8
#define NUM_RELAYS           (NUM_MODULES * RELAYS_PER_MODULE)   // 32
// Relay states are kept as 32-bit masks (bit n = relay n+1), so 32 relays is the maximum.
static_assert(NUM_RELAYS >= 1 && NUM_RELAYS <= 32, "relay masks are 32-bit: at most 4 boards x 8 relays");
// Mask with one bit per relay. Written as a right shift because 1UL << 32 is undefined behaviour.
#define ALL_RELAYS_MASK      (0xFFFFFFFFUL >> (32 - NUM_RELAYS))
#define ALL_MODULES_MASK     ((uint8_t)((1U << NUM_MODULES) - 1))   // bit m = board at Modbus ID m+1
#define MODBUS_BROADCAST_ID  0x00   // These boards answer on address 0 regardless of their ID
                                    // (used for "read address" and "set address")

// Modbus timing
#define MODBUS_RESPONSE_TIMEOUT_MS  200   // per-transaction timeout
#define MODBUS_RETRIES              2     // extra attempts on failure
#define MODBUS_INTERFRAME_MS        10    // quiet time between transactions (>3.5 char @9600 = 4ms)
#define MODBUS_POLL_INTERVAL_MS     5000  // read back coil state of each module this often

// Staggered power-up (inrush limiting)
#define STAGGER_DELAY_MS            500

// ---------------------------------------------------------------------------------------------
// Network
// ---------------------------------------------------------------------------------------------
#define AP_DEFAULT_PASSWORD   "12345678"  // WPA2 requires >= 8 characters ("123456" is rejected
                                          // by the WiFi stack, so 12345678 is the default)
#define AP_ACTIVE_WINDOW_MS   (5UL * 60UL * 1000UL)   // AP stays up 5 min after boot
#define STA_RETRY_INTERVAL_MS 15000
#define HTTP_PORT             80

// ---------------------------------------------------------------------------------------------
// MQTT
// ---------------------------------------------------------------------------------------------
#define MQTT_DEFAULT_PORT        1883
#define MQTT_RECONNECT_MS        5000
#define MQTT_BUFFER_SIZE         1024
#define HEARTBEAT_INTERVAL_MS    10000

// ---------------------------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------------------------
#define TIME_SYNC_THRESHOLD_S    5          // only adjust RTC when drift exceeds this
#define TIME_VALID_EPOCH         1704067200 // 2024-01-01 — anything before = clock not set
#define DEFAULT_TIME_TOPIC       "server_data/timeSync"   // shared server time broadcast
#define DEFAULT_TZ               "UTC0"     // POSIX TZ string, e.g. "PST8PDT,M3.2.0,M11.1.0"

// ---------------------------------------------------------------------------------------------
// Scheduler / users / sessions
// ---------------------------------------------------------------------------------------------
#define MAX_SCHEDULES            64
#define MAX_USERS                8
#define MAX_SESSIONS             8
#define SESSION_TTL_MS           (30UL * 60UL * 1000UL)  // sliding 30-minute idle timeout
#define DEFAULT_ADMIN_USER       "admin"
#define DEFAULT_ADMIN_PASS       "admin"   // CHANGE AFTER FIRST LOGIN (dashboard warns you)

// Relay-state persistence is debounced to save flash wear
#define STATE_SAVE_DEBOUNCE_MS   2000

// ---------------------------------------------------------------------------------------------
// Optional factory-reset button (hold 10 s at boot+runtime). -1 disables.
// GPIO0 is the BOOT button on most S3 boards and is safe to read after boot.
// ---------------------------------------------------------------------------------------------
#define FACTORY_RESET_PIN        0
#define FACTORY_RESET_HOLD_MS    10000
