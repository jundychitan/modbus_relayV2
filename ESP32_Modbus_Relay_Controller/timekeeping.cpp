#include "timekeeping.h"
#include "config.h"
#include "settings.h"
#include <sys/time.h>
#include <esp_sntp.h>

static uint32_t s_lastSyncMs = 0;
static bool     s_everSynced = false;

void timeApplyTz() {
  setenv("TZ", g_cfg.tz.c_str(), 1);
  tzset();
}

void timeBegin() {
  if (g_cfg.ntpServer.length()) {
    // configTzTime sets TZ and starts SNTP; NTP corrections are applied by the SNTP client.
    configTzTime(g_cfg.tz.c_str(), g_cfg.ntpServer.c_str());
    Serial.printf("[TIME] NTP enabled: %s\n", g_cfg.ntpServer.c_str());
  } else {
    timeApplyTz();
  }
}

bool timeIsValid() { return time(nullptr) > TIME_VALID_EPOCH; }

int timeSyncFromEpoch(int64_t epochUtc, const char* source) {
  if (epochUtc < TIME_VALID_EPOCH || epochUtc > 4102444800LL) {   // 2024..2100 sanity window
    Serial.printf("[TIME] rejected epoch %lld from %s\n", (long long)epochUtc, source);
    return -1;
  }
  s_lastSyncMs = millis();
  s_everSynced = true;
  int64_t now  = (int64_t)time(nullptr);
  int64_t diff = epochUtc - now;
  if (llabs(diff) <= TIME_SYNC_THRESHOLD_S) return 0;
  struct timeval tv = { (time_t)epochUtc, 0 };
  settimeofday(&tv, nullptr);
  Serial.printf("[TIME] RTC adjusted by %+lld s (source: %s) -> %s\n",
                (long long)diff, source, timeLocalString().c_str());
  return 1;
}

String timeLocalString() {
  if (!timeIsValid()) return "not set";
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  char buf[24];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
  return buf;
}

uint32_t timeLastSyncAgeS() {
  return s_everSynced ? (millis() - s_lastSyncMs) / 1000 : 0xFFFFFFFF;
}
