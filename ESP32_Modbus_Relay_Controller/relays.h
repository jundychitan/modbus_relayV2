/*
 * relays.h — Relay state model + Modbus RTU driver for NUM_MODULES (4) x 8-channel relay boards.
 *
 * Concurrency model
 * -----------------
 * The RS485 bus is owned by ONE FreeRTOS task ("modbus"). Nobody else touches Serial1.
 *   Web handlers (async_tcp task), the MQTT callback and the scheduler (loop task) only
 *   ENQUEUE commands with relayRequest()/relayAll()/modbusTool*().
 *   The modbus task executes them, and for every CONFIRMED relay change it pushes a
 *   RelayEvent into an event queue. loop() drains that queue via relaysPollEvent() and
 *   publishes the MQTT feedback (PubSubClient is not thread-safe, so it stays in loop()).
 *
 * Channel numbering: 0..31 internally, 1..32 in MQTT topics and the UI.
 *   relay n (0-based) -> module (n / 8), slave ID (module + 1), coil (n % 8)
 */
#pragma once
#include <Arduino.h>
#include "config.h"

enum class RelaySource : uint8_t { Web, Mqtt, Schedule, Restore, Modbus, Button };
const char* relaySourceName(RelaySource s);

struct RelayEvent {
  uint8_t     ch;      // 0..NUM_RELAYS-1
  bool        on;
  RelaySource source;
};

// Modbus maintenance tool (address assignment) ------------------------------------------------
enum class MbToolOp : uint8_t { ReadAddress, SetAddress, Scan };

// Boards marked as not connected (bit m = Modbus ID m+1) are never polled or written, so they cost
// no timeouts; commands for their relays are ignored and their saved state is left as it is.
// Before relaysBegin() it applies at once; afterwards the Modbus task applies it, and boards that
// were just enabled get their saved relay states re-applied (staggered).
void  relaysSetEnabledModules(uint8_t mask);
bool  moduleEnabled(uint8_t module);
bool  relayChannelEnabled(uint8_t ch);                  // relay's board is enabled
void  relaysBegin();                                    // init UART + start modbus task
bool  relayRequest(uint8_t ch, bool on, RelaySource src);   // async; false if queue full
bool  relayToggle(uint8_t ch, RelaySource src);
bool  relayAll(bool on, RelaySource src);              // online modules only, staggered ON and OFF
// Switch several relays together, one every STAGGER_DELAY_MS (ON and OFF). `care` = which relays
// (bit n = relay n+1), `onMask` = wanted state for them. Relays already in that state are skipped.
// For a module that is offline, the wanted state is remembered and applied when it comes back.
bool  relayBatch(uint32_t care, uint32_t onMask, RelaySource src);
void  relaysStartRestore(uint32_t mask);                // staggered power-up restore

bool     relayGet(uint8_t ch);
uint32_t relayMask();                                   // confirmed hardware state
uint32_t relayDesiredMask();                            // target state (this is what gets persisted)
bool     moduleOnline(uint8_t module);                  // last poll succeeded
bool     relaysRestoring();

bool  relaysPollEvent(RelayEvent& ev);                  // call from loop()

// Address tool. ONLY ONE board may be connected to the bus when using SetAddress,
// because the command is sent to the broadcast address 0x00 and every board obeys it.
bool   modbusToolRequest(MbToolOp op, uint8_t newId = 0);
String modbusToolResult();                              // JSON: {"busy":bool,"msg":"..."}
