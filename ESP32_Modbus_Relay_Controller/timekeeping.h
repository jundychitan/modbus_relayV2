/*
 * timekeeping.h — Internal RTC management.
 *
 * The ESP32 RTC keeps counting across soft resets (but not power loss). Time can be set by:
 *   - MQTT:  cmnd/<id>/time   payload = Unix epoch seconds (UTC), e.g. "1766160000"
 *   - Web:   the dashboard pushes the browser's clock on load and via "Sync time" button
 *   - NTP:   optional, if an NTP server is configured
 * An external timestamp is applied only when it differs from the RTC by > TIME_SYNC_THRESHOLD_S.
 */
#pragma once
#include <Arduino.h>
#include <time.h>

void   timeBegin();                         // apply TZ, start NTP if configured
void   timeApplyTz();                       // re-apply after TZ change
bool   timeIsValid();
// Returns: 1 = clock updated, 0 = within threshold (no change), -1 = rejected (invalid epoch)
int    timeSyncFromEpoch(int64_t epochUtc, const char* source);
// Parse an ISO-8601 time such as "2026-12-20T16:31:18+08:00" (also "...Z", "+0800", fractions,
// or a space instead of 'T'). Without an offset it is taken as the device's local time.
// Returns false if the text is not a valid date/time.
bool   timeParseIso(const char* s, int64_t& epochUtc);
String timeLocalString();                   // "2026-12-19 14:03:22" or "not set"
uint32_t timeLastSyncAgeS();                // seconds since last external sync (0xFFFFFFFF = never)
