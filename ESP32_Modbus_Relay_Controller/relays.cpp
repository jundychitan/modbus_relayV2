/*
 * relays.cpp — Modbus RTU relay driver (ModbusMaster library) running in its own FreeRTOS task.
 *
 * Wire protocol used (matches the vendor documentation for these 8-ch boards, 9600 8N1):
 *   Write single relay : FC05  addr=coil(0..7)  value=0xFF00 (ON) / 0x0000 (OFF)
 *   Read relay states  : FC01  addr=0 qty=8
 *   Read board address : slave 0x00, FC03 reg 0x0000 qty 1      -> returns the board's ID
 *   Set board address  : slave 0x00, FC10 reg 0x0000 qty 1 data=newId
 *                        e.g. 00 10 00 00 00 01 02 00 01 6A 00  (sets ID 0x01)
 */
#include "relays.h"
#include <ModbusMaster.h>

static HardwareSerial RS485(RS485_UART_NUM);
static ModbusMaster   node;

enum CmdType : uint8_t { CMD_SET, CMD_TOGGLE, CMD_ALL, CMD_RESTORE, CMD_TOOL, CMD_BATCH, CMD_ENABLE };

struct RelayCmd {
  CmdType     type;
  uint8_t     ch;
  uint8_t     val;      // on/off, or tool op
  uint8_t     arg;      // tool: new ID
  uint32_t    mask;     // restore: desired mask; batch: relays to act on
  RelaySource src;
  uint32_t    mask2;    // batch: wanted state for the relays in `mask`
};

static QueueHandle_t   s_cmdQ = nullptr;
static QueueHandle_t   s_evtQ = nullptr;
static volatile uint32_t s_mask      = 0;     // confirmed (read back / acknowledged) relay states
static volatile uint32_t s_desired   = 0;     // what the relays SHOULD be (persisted, re-asserted
                                              // when an offline module comes back)
static volatile uint8_t  s_online    = 0;     // bit m = module m answered last transaction
static volatile bool     s_restoring = false;
static volatile uint8_t  s_enabled   = ALL_MODULES_MASK;   // bit m = board m is connected

static portMUX_TYPE s_toolMux = portMUX_INITIALIZER_UNLOCKED;
static char         s_toolMsg[256] = "Idle";
static volatile bool s_toolBusy = false;

// ---------------------------------------------------------------------------------------------
// RS485 direction control
// ---------------------------------------------------------------------------------------------
static void preTx() {
#if RS485_DE_RE_PIN >= 0
  digitalWrite(RS485_DE_RE_PIN, HIGH);
#endif
}
static void postTx() {
  // ModbusMaster calls Serial.flush() (waits for TX shift register empty) before this.
#if RS485_DE_RE_PIN >= 0
  digitalWrite(RS485_DE_RE_PIN, LOW);
#endif
}

const char* relaySourceName(RelaySource s) {
  switch (s) {
    case RelaySource::Web:      return "web";
    case RelaySource::Mqtt:     return "mqtt";
    case RelaySource::Schedule: return "schedule";
    case RelaySource::Restore:  return "restore";
    case RelaySource::Modbus:   return "modbus";
    case RelaySource::Button:   return "button";
  }
  return "?";
}

static void setToolMsg(bool busy, const char* fmt, ...) {
  char buf[sizeof(s_toolMsg)];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  portENTER_CRITICAL(&s_toolMux);
  strlcpy(s_toolMsg, buf, sizeof(s_toolMsg));
  s_toolBusy = busy;
  portEXIT_CRITICAL(&s_toolMux);
  Serial.printf("[MB-TOOL] %s\n", buf);
}

// ---------------------------------------------------------------------------------------------
// Low-level transactions (modbus task only)
// ---------------------------------------------------------------------------------------------
static inline uint8_t slaveIdForModule(uint8_t m) { return m + 1; }   // modules 0,1,2 -> IDs 1,2,3

static void markModule(uint8_t m, bool ok) {
  if (ok) { s_online |= (1 << m); }
  else      s_online &= ~(1 << m);
}

static void emit(uint8_t ch, bool on, RelaySource src) {
  RelayEvent ev{ch, on, src};
  xQueueSend(s_evtQ, &ev, 0);    // drop if loop() is badly behind; state is still correct
}

static void applyBit(uint8_t ch, bool on) {
  if (on) { s_mask |=  (1UL << ch); s_desired |=  (1UL << ch); }
  else    { s_mask &= ~(1UL << ch); s_desired &= ~(1UL << ch); }
}

// Run a ModbusMaster transaction with retries. `fn` performs one attempt and returns the result code.
template <typename F>
static uint8_t transact(uint8_t slave, F fn, uint8_t retries = MODBUS_RETRIES) {
  uint8_t rc = 0xFF;
  for (uint8_t attempt = 0; attempt <= retries; attempt++) {
    node.begin(slave, RS485);
    while (RS485.available()) RS485.read();       // discard line noise / late replies
    rc = fn();
    vTaskDelay(pdMS_TO_TICKS(MODBUS_INTERFRAME_MS));
    if (rc == node.ku8MBSuccess) break;
  }
  return rc;
}

static bool writeCoil(uint8_t ch, bool on) {
  uint8_t m = ch / RELAYS_PER_MODULE, coil = ch % RELAYS_PER_MODULE;
  uint8_t rc = transact(slaveIdForModule(m), [&]() { return node.writeSingleCoil(coil, on ? 1 : 0); });
  markModule(m, rc == node.ku8MBSuccess);
  if (rc != node.ku8MBSuccess)
    Serial.printf("[MB] write relay %u (ID %u coil %u) failed rc=0x%02X\n", ch + 1, m + 1, coil, rc);
  return rc == node.ku8MBSuccess;
}

// Returns true and fills `bits` on success.
static bool readModule(uint8_t m, uint8_t& bits, uint8_t retries = MODBUS_RETRIES) {
  uint8_t rc = transact(slaveIdForModule(m), [&]() { return node.readCoils(0, RELAYS_PER_MODULE); }, retries);
  bool ok = rc == node.ku8MBSuccess;
  if (ok) bits = node.getResponseBuffer(0) & 0xFF;
  markModule(m, ok);
  return ok;
}

// ---------------------------------------------------------------------------------------------
// Higher-level operations
// ---------------------------------------------------------------------------------------------
static inline bool chEnabled(uint8_t ch) { return s_enabled & (1 << (ch / RELAYS_PER_MODULE)); }

static void doSet(uint8_t ch, bool on, RelaySource src) {
  if (ch >= NUM_RELAYS) return;
  if (!chEnabled(ch)) {
    Serial.printf("[MB] relay %u ignored: board ID %u is disabled\n", ch + 1, ch / RELAYS_PER_MODULE + 1);
    return;
  }
  if (writeCoil(ch, on)) {
    applyBit(ch, on);
    emit(ch, on, src);           // confirmed by the board -> publish feedback
  }
}

static inline uint32_t moduleChannels(uint8_t m) { return 0xFFUL << (m * RELAYS_PER_MODULE); }
static uint32_t enabledChannels() {
  uint32_t c = 0;
  for (uint8_t m = 0; m < NUM_MODULES; m++) if (s_enabled & (1 << m)) c |= moduleChannels(m);
  return c;
}

// Bring the relays in `care` to the state given by `desired`, with inrush protection.
//   ON transitions are always done one by one with STAGGER_DELAY_MS between them.
//   staggerOff     : OFF transitions are staggered too (All OFF, schedules); otherwise they are
//                    immediate (power-up restore: dropping relays out causes no inrush).
//   rememberOffline: record the target for modules that don't answer, so it is applied when they
//                    come back (restore, schedules). When false (All ON / All OFF) offline modules
//                    are left completely untouched, including their saved state.
// Relays outside `care`, and relays already in the wanted state, are not touched and cost no delay.
static void syncChannels(uint32_t care, uint32_t desired, RelaySource src, bool staggerOff, bool rememberOffline) {
  care &= enabledChannels();   // disabled boards: no bus traffic, saved state left untouched
  if (!care) return;
  s_restoring = true;
  uint8_t onlyModules = 0;
  for (uint8_t m = 0; m < NUM_MODULES; m++) if (care & moduleChannels(m)) onlyModules |= (1 << m);
  uint32_t actual = s_mask;
  uint8_t reachable = 0;
  for (uint8_t m = 0; m < NUM_MODULES; m++) {
    if (!(onlyModules & (1 << m))) continue;
    uint8_t bits;
    // A module already known to be offline gets a single attempt (each failed attempt costs the
    // full 2 s response timeout) so it doesn't hold up the relays that are there. Power-up restore
    // keeps the full retries: at boot nothing is known to be online yet.
    bool knownOffline = !(s_online & (1 << m)) && src != RelaySource::Restore;
    if (readModule(m, bits, knownOffline ? 0 : MODBUS_RETRIES)) {
      reachable |= (1 << m);
      for (uint8_t c = 0; c < RELAYS_PER_MODULE; c++) {
        uint8_t ch = m * RELAYS_PER_MODULE + c;
        bool on = bits & (1 << c);
        if (on) actual |= (1UL << ch); else actual &= ~(1UL << ch);
      }
    } else {
      Serial.printf("[MB] module %u (ID %u) not responding during sync\n", m + 1, m + 1);
    }
  }
  s_mask = actual;

  uint32_t reachableCh = 0;
  for (uint8_t m = 0; m < NUM_MODULES; m++) if (reachable & (1 << m)) reachableCh |= moduleChannels(m);

  // Record the target as the new desired state: for every relay in `care` (restore, schedules),
  // or only for relays on modules that answered (All ON / All OFF).
  uint32_t recordFor = rememberOffline ? care : (care & reachableCh);
  s_desired = (s_desired & ~recordFor) | (desired & recordFor);
  care &= reachableCh;        // don't spend retries/timeouts on boards that are not there

  bool firstSwitch = true;
  auto staggeredSet = [&](uint8_t ch, bool on) {
    if (!firstSwitch) vTaskDelay(pdMS_TO_TICKS(STAGGER_DELAY_MS));   // gap BETWEEN switches only
    firstSwitch = false;
    doSet(ch, on, src);
  };

  // 1) OFF transitions first
  for (uint8_t ch = 0; ch < NUM_RELAYS; ch++) {
    if (!(care & (1UL << ch))) continue;
    bool want = desired & (1UL << ch), have = actual & (1UL << ch);
    if (want || !have) continue;
    if (staggerOff) staggeredSet(ch, false);
    else            doSet(ch, false, src);
  }
  // 2) ON transitions, always staggered
  for (uint8_t ch = 0; ch < NUM_RELAYS; ch++) {
    if (!(care & (1UL << ch))) continue;
    bool want = desired & (1UL << ch), have = s_mask & (1UL << ch);
    if (want && !have) staggeredSet(ch, true);
  }
  s_restoring = false;
}

// Whole-module variant (restore, All ON/OFF).
static void syncToMask(uint32_t desired, RelaySource src, uint8_t onlyModules, bool staggerOff, bool rememberOffline) {
  uint32_t care = 0;
  for (uint8_t m = 0; m < NUM_MODULES; m++) if (onlyModules & (1 << m)) care |= moduleChannels(m);
  syncChannels(care, desired, src, staggerOff, rememberOffline);
}

// All ON / All OFF: only the modules that are online right now, one relay every STAGGER_DELAY_MS.
static void doAll(bool on, RelaySource src) {
  uint8_t online = s_online & s_enabled;
  if (!online) {
    Serial.printf("[MB] All %s ignored: no relay module is online\n", on ? "ON" : "OFF");
    return;
  }
  Serial.printf("[MB] All %s on online modules (mask 0x%02X), %d ms stagger\n", on ? "ON" : "OFF", online, STAGGER_DELAY_MS);
  syncToMask(on ? ALL_RELAYS_MASK : 0, src, online, true, false);
}

static void doTool(MbToolOp op, uint8_t newId) {
  switch (op) {
    case MbToolOp::ReadAddress: {
      setToolMsg(true, "Reading address via broadcast ID 0x00...");
      uint8_t rc = transact(MODBUS_BROADCAST_ID, []() { return node.readHoldingRegisters(0x0000, 1); });
      if (rc == node.ku8MBSuccess)
        setToolMsg(false, "Connected board reports address 0x%02X (%u)", node.getResponseBuffer(0) & 0xFF,
                   node.getResponseBuffer(0) & 0xFF);
      else
        setToolMsg(false, "No answer (rc=0x%02X). Check wiring/A-B polarity, and that exactly one board is connected.", rc);
      break;
    }
    case MbToolOp::SetAddress: {
      if (newId < 1 || newId > 247) { setToolMsg(false, "Invalid ID %u (1..247)", newId); break; }
      setToolMsg(true, "Setting address to 0x%02X...", newId);
      uint8_t rc = transact(MODBUS_BROADCAST_ID, [&]() {
        node.setTransmitBuffer(0, newId);
        return node.writeMultipleRegisters(0x0000, 1);
      }, 0);
      // Some firmware revisions answer from the NEW address (-> InvalidSlaveID) or not at all.
      // So we don't trust the reply; verify by reading the address back.
      vTaskDelay(pdMS_TO_TICKS(200));
      uint8_t rc2 = transact(MODBUS_BROADCAST_ID, []() { return node.readHoldingRegisters(0x0000, 1); });
      if (rc2 == node.ku8MBSuccess && (node.getResponseBuffer(0) & 0xFF) == newId)
        setToolMsg(false, "OK: board address is now 0x%02X. Label it, then connect the next board.", newId);
      else if (rc2 == node.ku8MBSuccess)
        setToolMsg(false, "Write rc=0x%02X but board still reports 0x%02X. Is more than one board connected?",
                   rc, node.getResponseBuffer(0) & 0xFF);
      else
        setToolMsg(false, "Write rc=0x%02X, verify failed rc=0x%02X. Power-cycle the board and read again.", rc, rc2);
      break;
    }
    case MbToolOp::Scan: {
      String found;
      for (uint8_t id = 1; id <= 8; id++) {
        setToolMsg(true, "Scanning ID %u/8... found: %s", id, found.length() ? found.c_str() : "none");
        uint8_t rc = transact(id, []() { return node.readCoils(0, RELAYS_PER_MODULE); }, 0);
        if (rc == node.ku8MBSuccess) {
          if (found.length()) found += ", ";
          found += String(id);
          if (id <= NUM_MODULES && (s_enabled & (1 << (id - 1)))) markModule(id - 1, true);
        }
      }
      String expected;
      for (uint8_t i = 1; i <= NUM_MODULES; i++) { if (i > 1) expected += ", "; expected += String(i); }
      setToolMsg(false, "Scan complete. Boards answering on IDs: %s (expected %s)",
                 found.length() ? found.c_str() : "none", expected.c_str());
      break;
    }
  }
}

// Change which boards are enabled (modbus task only, so s_online/s_enabled have one writer).
static void applyEnabled(uint8_t mask) {
  mask &= ALL_MODULES_MASK;
  uint8_t added = mask & ~s_enabled;
  s_enabled = mask;
  s_online &= mask;
  for (uint8_t m = 0; m < NUM_MODULES; m++)
    if (!(mask & (1 << m))) Serial.printf("[MB] board ID %u (relays %u-%u) disabled - not polled\n",
                                          m + 1, m * RELAYS_PER_MODULE + 1, (m + 1) * RELAYS_PER_MODULE);
  if (added) {
    Serial.printf("[MB] boards enabled (mask 0x%02X) -> re-applying their saved relay states\n", added);
    syncToMask(s_desired, RelaySource::Restore, added, false, true);
  }
}

// ---------------------------------------------------------------------------------------------
// Modbus task
// ---------------------------------------------------------------------------------------------
static void modbusTask(void*) {
  uint32_t lastPoll = 0;
  uint8_t  pollModule = 0;
  uint32_t lastOfflineTry[NUM_MODULES] = {0};

  for (;;) {
    RelayCmd cmd;
    if (xQueueReceive(s_cmdQ, &cmd, pdMS_TO_TICKS(50)) == pdTRUE) {
      switch (cmd.type) {
        case CMD_SET:     doSet(cmd.ch, cmd.val, cmd.src); break;
        case CMD_TOGGLE:  doSet(cmd.ch, !(s_mask & (1UL << cmd.ch)), cmd.src); break;
        case CMD_ALL:     doAll(cmd.val, cmd.src); break;
        case CMD_RESTORE: syncToMask(cmd.mask, RelaySource::Restore, 0xFF, false, true); break;
        case CMD_TOOL:    doTool((MbToolOp)cmd.val, cmd.arg); break;
        case CMD_BATCH:   syncChannels(cmd.mask, cmd.mask2, cmd.src, true, true); break;
        case CMD_ENABLE:  applyEnabled(cmd.val); break;
      }
      continue;   // commands have priority over polling
    }

    // Periodic read-back: one enabled module per tick, spread over the poll interval.
    uint8_t en = s_enabled, nEn = 0;
    for (uint8_t k = 0; k < NUM_MODULES; k++) if (en & (1 << k)) nEn++;
    if (!nEn) continue;
    uint32_t now = millis();
    if (now - lastPoll < MODBUS_POLL_INTERVAL_MS / nEn) continue;
    lastPoll = now;
    while (!(en & (1 << pollModule))) pollModule = (pollModule + 1) % NUM_MODULES;
    uint8_t m = pollModule;
    pollModule = (pollModule + 1) % NUM_MODULES;

    bool wasOnline = s_online & (1 << m);
    if (!wasOnline && now - lastOfflineTry[m] < 30000 && lastOfflineTry[m] != 0) continue; // back off
    uint8_t bits;
    bool ok = readModule(m, bits, wasOnline ? MODBUS_RETRIES : 0);
    if (!ok) {
      lastOfflineTry[m] = now;
      if (wasOnline) Serial.printf("[MB] module %u (ID %u) went OFFLINE\n", m + 1, m + 1);
      continue;
    }
    if (!wasOnline && lastOfflineTry[m] != 0) {
      // Module came back (e.g. its supply was cycled and all relays dropped out):
      // re-assert the desired state for that module, staggered.
      Serial.printf("[MB] module %u back ONLINE -> re-applying state\n", m + 1);
      lastOfflineTry[m] = 0;
      syncToMask(s_desired, RelaySource::Restore, 1 << m, false, true);
      continue;
    }
    lastOfflineTry[m] = 0;
    // Module online and readable: accept its reported state (detects changes made outside us).
    for (uint8_t c = 0; c < RELAYS_PER_MODULE; c++) {
      uint8_t ch = m * RELAYS_PER_MODULE + c;
      bool on = bits & (1 << c);
      if (on != (bool)(s_mask & (1UL << ch))) {
        applyBit(ch, on);
        emit(ch, on, RelaySource::Modbus);
      }
    }
  }
}

// ---------------------------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------------------------
static bool enqueue(const RelayCmd& c);
void relaysSetEnabledModules(uint8_t mask) {
  mask &= ALL_MODULES_MASK;
  if (!s_cmdQ) {                       // before relaysBegin(): nothing to re-apply yet
    s_enabled = mask;
    s_online &= mask;
    for (uint8_t m = 0; m < NUM_MODULES; m++)
      if (!(mask & (1 << m))) Serial.printf("[MB] board ID %u (relays %u-%u) disabled - not polled\n",
                                            m + 1, m * RELAYS_PER_MODULE + 1, (m + 1) * RELAYS_PER_MODULE);
    return;
  }
  enqueue({CMD_ENABLE, 0, mask, 0, 0, RelaySource::Web});
}
bool moduleEnabled(uint8_t m)        { return m < NUM_MODULES && (s_enabled & (1 << m)); }
bool relayChannelEnabled(uint8_t ch) { return ch < NUM_RELAYS && chEnabled(ch); }

void relaysBegin() {
#if RS485_DE_RE_PIN >= 0
  pinMode(RS485_DE_RE_PIN, OUTPUT);
  digitalWrite(RS485_DE_RE_PIN, LOW);   // receive mode
#endif
  RS485.begin(MODBUS_BAUD, MODBUS_CONFIG, RS485_RX_PIN, RS485_TX_PIN);
  Serial.printf("[MB] RS485 on %s: UART%d RX=GPIO%d TX=GPIO%d DE/RE=%s%d, %d baud 8N1\n",
                ESP.getChipModel(), RS485_UART_NUM, RS485_RX_PIN, RS485_TX_PIN,
                RS485_DE_RE_PIN >= 0 ? "GPIO" : "none ", RS485_DE_RE_PIN, MODBUS_BAUD);
  node.preTransmission(preTx);
  node.postTransmission(postTx);

  s_cmdQ = xQueueCreate(48, sizeof(RelayCmd));
  s_evtQ = xQueueCreate(96, sizeof(RelayEvent));
  // Core 1 alongside loop(); WiFi lives on core 0. Priority just above loop() (1).
  xTaskCreatePinnedToCore(modbusTask, "modbus", 4096, nullptr, 2, nullptr, 1);
}

static bool enqueue(const RelayCmd& c) {
  if (!s_cmdQ) return false;
  return xQueueSend(s_cmdQ, &c, pdMS_TO_TICKS(10)) == pdTRUE;
}

bool relayRequest(uint8_t ch, bool on, RelaySource src) {
  if (ch >= NUM_RELAYS || !chEnabled(ch)) return false;
  return enqueue({CMD_SET, ch, (uint8_t)on, 0, 0, src});
}
bool relayToggle(uint8_t ch, RelaySource src) {
  if (ch >= NUM_RELAYS || !chEnabled(ch)) return false;
  return enqueue({CMD_TOGGLE, ch, 0, 0, 0, src});
}
bool relayAll(bool on, RelaySource src) { return enqueue({CMD_ALL, 0, (uint8_t)on, 0, 0, src}); }
bool relayBatch(uint32_t care, uint32_t onMask, RelaySource src) {
  care &= enabledChannels();
  if (!care) return true;
  return enqueue({CMD_BATCH, 0, 0, 0, care, src, onMask & care});
}
void relaysStartRestore(uint32_t mask)  { s_restoring = true; enqueue({CMD_RESTORE, 0, 0, 0, mask, RelaySource::Restore}); }

bool modbusToolRequest(MbToolOp op, uint8_t newId) {
  if (s_toolBusy) return false;
  setToolMsg(true, "Queued...");
  return enqueue({CMD_TOOL, 0, (uint8_t)op, newId, 0, RelaySource::Web});
}

String modbusToolResult() {
  char buf[sizeof(s_toolMsg)];
  bool busy;
  portENTER_CRITICAL(&s_toolMux);
  strlcpy(buf, s_toolMsg, sizeof(buf));
  busy = s_toolBusy;
  portEXIT_CRITICAL(&s_toolMux);
  String msg(buf);
  msg.replace("\\", "\\\\");
  msg.replace("\"", "\\\"");
  return String("{\"busy\":") + (busy ? "true" : "false") + ",\"msg\":\"" + msg + "\"}";
}

bool     relayGet(uint8_t ch)        { return ch < NUM_RELAYS && (s_mask & (1UL << ch)); }
uint32_t relayMask()                 { return s_mask; }
uint32_t relayDesiredMask()          { return s_desired; }
bool     moduleOnline(uint8_t m)     { return m < NUM_MODULES && (s_online & s_enabled & (1 << m)); }
bool     relaysRestoring()           { return s_restoring; }
bool     relaysPollEvent(RelayEvent& ev) { return s_evtQ && xQueueReceive(s_evtQ, &ev, 0) == pdTRUE; }
