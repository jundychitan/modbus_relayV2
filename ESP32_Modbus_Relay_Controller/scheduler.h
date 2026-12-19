/*
 * scheduler.h — Daily / weekly time-based ON/OFF events.
 *
 * Each entry: at HH:MM (local time, see TZ setting) on the selected weekdays, switch relay R
 * ON or OFF. A typical "on 07:00 / off 19:00 Mon-Fri" is two entries.
 * Relays due in the same minute are switched one at a time, STAGGER_DELAY_MS (0.5 s) apart, for
 * both ON and OFF. Relays already in the wanted state are skipped without a delay.
 * Events fire once, at the minute boundary, and only while the RTC is valid.
 * Saved changes take effect immediately (no restart). If the clock is stepped forward by a sync,
 * minutes skipped by up to SCHED_CATCHUP_MAX_MIN are still evaluated, so a correction doesn't
 * silently drop an event; bigger jumps (clock first set, large correction) don't replay history.
 */
#pragma once
#include <Arduino.h>
#include "config.h"

struct ScheduleEntry {
  uint8_t enabled;   // 0/1
  uint8_t relay;     // 0..NUM_RELAYS-1
  uint8_t hour;      // 0..23
  uint8_t minute;    // 0..59
  uint8_t action;    // 1 = ON, 0 = OFF
  uint8_t days;      // bit0 = Sunday ... bit6 = Saturday (0x7F = every day)
};

void   schedulerBegin();                 // load from NVS
void   schedulerLoop();                  // call from loop()
String schedulesToJson();
bool   schedulesFromJson(const String& json, String& err);   // validates + saves
