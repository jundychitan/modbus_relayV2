#include "scheduler.h"
#include "relays.h"
#include "timekeeping.h"
#include <Preferences.h>
#include <ArduinoJson.h>

static ScheduleEntry     s_entries[MAX_SCHEDULES];
static uint8_t           s_count = 0;
static SemaphoreHandle_t s_lock  = nullptr;   // web handlers (async_tcp task) vs loop()
static int32_t           s_lastMinuteKey = -1;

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

void schedulerLoop() {
  if (!timeIsValid()) return;
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  int32_t key = t.tm_yday * 1440 + t.tm_hour * 60 + t.tm_min;
  if (key == s_lastMinuteKey) return;
  bool firstRun = s_lastMinuteKey < 0;
  s_lastMinuteKey = key;
  if (firstRun) return;   // don't fire for the minute we booted/synced into (avoids double fire after reboot)

  if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) != pdTRUE) return;
  for (uint8_t i = 0; i < s_count; i++) {
    const ScheduleEntry& e = s_entries[i];
    if (!e.enabled || e.hour != t.tm_hour || e.minute != t.tm_min) continue;
    if (!(e.days & (1 << t.tm_wday))) continue;
    Serial.printf("[SCHED] #%u relay %u -> %s\n", i, e.relay + 1, e.action ? "ON" : "OFF");
    relayRequest(e.relay, e.action, RelaySource::Schedule);
  }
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
      err = "entry " + String(n + 1) + " invalid (relay 1-24, time, at least one day)";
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
  Serial.printf("[SCHED] saved %u entries\n", n);
  return true;
}
