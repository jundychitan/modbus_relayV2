/*
 * web.h — AsyncWebServer UI + JSON API.
 *
 * Pages : /login, / (single-page app: Dashboard, Schedules, Config, Users, Account tabs)
 * API   : see web.cpp header comment.
 */
#pragma once
#include <Arduino.h>

void webBegin();
void webLoop();          // handles deferred reboot / factory reset
