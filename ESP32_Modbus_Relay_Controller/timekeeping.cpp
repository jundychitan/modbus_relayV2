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

// days since 1970-01-01 for a proleptic Gregorian date (Howard Hinnant's algorithm)
static int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

bool timeParseIso(const char* s, int64_t& epochUtc) {
  while (*s == ' ' || *s == '"') s++;
  int Y, M, D, h, m, sec = 0, n = 0;
  if (sscanf(s, "%4d-%2d-%2d%*1[T ]%2d:%2d%n", &Y, &M, &D, &h, &m, &n) != 5 || n == 0) return false;
  s += n;
  if (*s == ':') {                                   // seconds are optional
    int k = 0;
    if (sscanf(s, ":%2d%n", &sec, &k) != 1) return false;
    s += k;
  }
  if (*s == '.' || *s == ',') { s++; while (*s >= '0' && *s <= '9') s++; }   // ignore fractions
  if (M < 1 || M > 12 || D < 1 || D > 31 || h > 23 || m > 59 || sec > 60) return false;
  int64_t local = daysFromCivil(Y, M, D) * 86400 + h * 3600 + m * 60 + sec;
  if (*s == 'Z' || *s == 'z') { epochUtc = local; return true; }
  if (*s == '+' || *s == '-') {
    int sign = *s == '-' ? -1 : 1, oh = 0, om = 0;
    s++;
    if (sscanf(s, "%2d:%2d", &oh, &om) != 2 && sscanf(s, "%2d%2d", &oh, &om) < 1) return false;
    if (oh > 14 || om > 59) return false;
    epochUtc = local - sign * (oh * 3600 + om * 60);
    return true;
  }
  // no offset: the device's own timezone
  struct tm t = {};
  t.tm_year = Y - 1900; t.tm_mon = M - 1; t.tm_mday = D;
  t.tm_hour = h; t.tm_min = m; t.tm_sec = sec; t.tm_isdst = -1;
  time_t e = mktime(&t);
  if (e == (time_t)-1) return false;
  epochUtc = e;
  return true;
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
