#include "scheduler.h"
#include "relays.h"
#include "timekeeping.h"
#include "settings.h"
#include <Preferences.h>
#include <ArduinoJson.h>

static ScheduleEntry     s_entries[MAX_SCHEDULES];
static uint8_t           s_count = 0;
static SemaphoreHandle_t s_lock  = nullptr;   // web handlers (async_tcp task) vs loop()
static int64_t           s_lastMinute = -1;      // last evaluated minute, as Unix time / 60
#define SCHED_CATCHUP_MAX_MIN 5

static void save() {
  Preferences p;
  p.begin("sched", false);
  p.putUChar("count", s_count);
  if (s_count) p.putBytes("tbl", s_entries, sizeof(ScheduleEntry) * s_count);
  else         p.remove("tbl");
  p.end();
}

void schedulerBegin() {
  s_lock = xSemaphoreCreateMutex();
  Preferences p;
  p.begin("sched", true);
  s_count = p.getUChar("count", 0);
  if (s_count > MAX_SCHEDULES) s_count = 0;
  if (s_count && p.getBytes("tbl", s_entries, sizeof(ScheduleEntry) * s_count) != sizeof(ScheduleEntry) * s_count)
    s_count = 0;
  p.end();
  Serial.printf("[SCHED] %u schedule entries loaded\n", s_count);
}

// Fire every enabled entry that matches the local time of minute `m` (Unix time / 60).
// All relays due in the same minute are sent as ONE staggered batch: the Modbus task switches
// them one at a time, STAGGER_DELAY_MS apart, for ON and OFF alike (inrush limiting).
static void fireMinute(int64_t m) {
  time_t ts = (time_t)(m * 60);
  struct tm t;
  localtime_r(&ts, &t);
  uint32_t care = 0, onMask = 0;
  uint8_t  n = 0, lastRelay = 0;
  for (uint8_t i = 0; i < s_count; i++) {
    const ScheduleEntry& e = s_entries[i];
    if (!e.enabled || e.hour != t.tm_hour || e.minute != t.tm_min) continue;
    if (!(e.days & (1 << t.tm_wday))) continue;
    if (!relayChannelEnabled(e.relay)) {
      Serial.printf("[SCHED] #%u relay %u skipped: its board (ID %u) is disabled in Config\n",
                    i + 1, e.relay + 1, e.relay / RELAYS_PER_MODULE + 1);
      continue;
    }
    uint32_t bit = 1UL << e.relay;
    if ((care & bit) && (bool)(onMask & bit) != (bool)e.action)
      Serial.printf("[SCHED] relay %u has both ON and OFF at %02d:%02d - row #%u (%s) wins\n",
                    e.relay + 1, t.tm_hour, t.tm_min, i + 1, e.action ? "ON" : "OFF");
    if (!(care & bit)) n++;
    care |= bit;
    if (e.action) onMask |= bit; else onMask &= ~bit;
    lastRelay = e.relay;
    Serial.printf("[SCHED] #%u relay %u -> %s (%02d:%02d)\n", i + 1, e.relay + 1, e.action ? "ON" : "OFF",
                  t.tm_hour, t.tm_min);
  }
  if (!n) return;
  bool ok;
  if (n == 1) {
    ok = relayRequest(lastRelay, onMask & (1UL << lastRelay), RelaySource::Schedule);   // single: immediate
  } else {
    Serial.printf("[SCHED] %u relays due at %02d:%02d - switching one every %d ms\n",
                  n, t.tm_hour, t.tm_min, STAGGER_DELAY_MS);
    ok = relayBatch(care, onMask, RelaySource::Schedule);
  }
  if (!ok) Serial.println("[SCHED] command queue full - event dropped");
}

void schedulerLoop() {
  if (!timeIsValid()) return;
  int64_t cur = (int64_t)time(nullptr) / 60;    // TZ offsets are whole minutes, so local minute
                                                // boundaries coincide with these
  if (cur == s_lastMinute) return;
  if (s_lastMinute < 0) {
    // First valid minute after boot / after the clock was first set: start from here, and don't
    // fire for the minute we are already part-way through (avoids a double fire after a reboot).
    s_lastMinute = cur;
    Serial.printf("[SCHED] clock valid (%s, TZ %s): %u entries active\n",
                  timeLocalString().c_str(), g_cfg.tz.c_str(), s_count);
    return;
  }
  if (cur < s_lastMinute) {
    // Clock set back (it was running fast): just resync. Nothing fires for the step itself;
    // entries fire again when their (now correct) time comes round, re-asserting the same state.
    Serial.printf("[SCHED] clock moved back %lld min\n", (long long)(s_lastMinute - cur));
    s_lastMinute = cur;
    return;
  }
  // Lock busy (a save in progress)? Leave s_lastMinute unchanged and retry on the next loop,
  // so the minute is not lost.
  if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) != pdTRUE) return;
  int64_t from = s_lastMinute + 1;
  if (cur - s_lastMinute > SCHED_CATCHUP_MAX_MIN) {
    Serial.printf("[SCHED] clock jumped forward %lld min - not replaying skipped minutes\n",
                  (long long)(cur - s_lastMinute));
    from = cur;
  } else if (cur - s_lastMinute > 1) {
    Serial.printf("[SCHED] catching up %lld skipped minute(s)\n", (long long)(cur - s_lastMinute - 1));
  }
  for (int64_t m = from; m <= cur; m++) fireMinute(m);
  s_lastMinute = cur;
  xSemaphoreGive(s_lock);
}

String schedulesToJson() {
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  xSemaphoreTake(s_lock, portMAX_DELAY);
  for (uint8_t i = 0; i < s_count; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["en"]  = s_entries[i].enabled;
    o["r"]   = s_entries[i].relay + 1;     // 1-based for humans
    o["h"]   = s_entries[i].hour;
    o["m"]   = s_entries[i].minute;
    o["a"]   = s_entries[i].action;
    o["d"]   = s_entries[i].days;
  }
  xSemaphoreGive(s_lock);
  String out;
  serializeJson(doc, out);
  return out;
}

bool schedulesFromJson(const String& json, String& err) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) { err = "invalid JSON"; return false; }
  JsonArray arr = doc.as<JsonArray>();
  if (arr.isNull())               { err = "expected array"; return false; }
  if (arr.size() > MAX_SCHEDULES) { err = "too many entries (max " + String(MAX_SCHEDULES) + ")"; return false; }

  ScheduleEntry tmp[MAX_SCHEDULES];
  uint8_t n = 0;
  for (JsonObject o : arr) {
    int r = o["r"] | 0, h = o["h"] | -1, m = o["m"] | -1, d = o["d"] | 0;
    if (r < 1 || r > NUM_RELAYS || h < 0 || h > 23 || m < 0 || m > 59 || (d & 0x7F) == 0) {
      err = "entry " + String(n + 1) + " invalid (relay 1-" + String(NUM_RELAYS) + ", time, at least one day)";
      return false;
    }
    tmp[n++] = { (uint8_t)((o["en"] | 1) ? 1 : 0), (uint8_t)(r - 1), (uint8_t)h, (uint8_t)m,
                 (uint8_t)((o["a"] | 0) ? 1 : 0), (uint8_t)(d & 0x7F) };
  }
  xSemaphoreTake(s_lock, portMAX_DELAY);
  memcpy(s_entries, tmp, sizeof(ScheduleEntry) * n);
  s_count = n;
  save();
  xSemaphoreGive(s_lock);
  Serial.printf("[SCHED] saved %u entries (device time %s, TZ %s):\n", n, timeLocalString().c_str(), g_cfg.tz.c_str());
  static const char* DN[7] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
  for (uint8_t i = 0; i < n; i++) {
    String days;
    for (int d = 0; d < 7; d++) if (tmp[i].days & (1 << d)) { days += DN[d]; days += ' '; }
    Serial.printf("[SCHED]   #%u %s relay %u %s at %02u:%02u  %s\n", i + 1, tmp[i].enabled ? "on " : "off",
                  tmp[i].relay + 1, tmp[i].action ? "ON " : "OFF", tmp[i].hour, tmp[i].minute, days.c_str());
  }
  return true;
}
