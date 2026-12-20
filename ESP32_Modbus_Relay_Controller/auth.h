/*
 * auth.h — Two-tier user accounts with cookie-based sessions.
 *
 *  Role Admin : everything (relays, schedules, config, Modbus tools, user admin)
 *  Role User  : relay control + view schedules + change own password
 *
 * Passwords are stored as SHA-256(salt || password) with a random 16-byte salt per user.
 * Sessions: 128-bit random token in an HttpOnly, SameSite=Strict cookie, 30 min sliding expiry,
 * kept in RAM (a reboot logs everybody out). Login is rate limited after repeated failures.
 *
 * NOTE: plain HTTP on a LAN. Credentials cross the network unencrypted at login; keep the
 * controller on a trusted / segmented network (the usual situation for panel equipment).
 */
#pragma once
#include <Arduino.h>
#include "config.h"

enum class Role : uint8_t { None = 0, User = 1, Admin = 2 };

struct SessionInfo {
  Role   role = Role::None;
  String user;
};

void   authBegin();                                        // load users; create default admin
// Returns session token on success, "" on failure (wrong creds or rate limited)
String authLogin(const String& user, const String& pass, const String& clientIp);
void   authLogout(const String& token);
SessionInfo authCheck(const String& token);                // refreshes expiry
bool   authUsingDefaultPassword();                         // any account must change its password
bool   authMustChangePassword(const String& user);         // this account (default/temporary/admin-set)

// User admin (caller must already be Admin, except authChangeOwnPassword)
String authUsersJson();
// New user: pass required. Existing user: role change only (pass must be empty; use authResetPassword).
bool   authUpsertUser(const String& user, const String& pass, Role role, String& err);
// Admin reset: sets a random temporary password (returned once in tempPass) that the user must change.
bool   authResetPassword(const String& user, const String& requester, String& tempPass, String& err);
bool   authDeleteUser(const String& user, const String& requester, String& err);
bool   authChangeOwnPassword(const String& user, const String& oldPass, const String& newPass, String& err);
