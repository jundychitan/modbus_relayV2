#include "auth.h"
#include <Preferences.h>
#include <ArduinoJson.h>
#include <mbedtls/sha256.h>
#include <esp_random.h>

struct UserRec {
  char    name[24];
  uint8_t salt[16];
  uint8_t hash[32];
  uint8_t role;      // Role
  uint8_t used;      // slot in use
  uint8_t isDefault; // still using the factory default password
  uint8_t _pad;
};

struct Session {
  char     token[33];  // 32 hex chars
  char     user[24];
  Role     role;
  uint32_t lastSeen;
  bool     used;
};

static UserRec  s_users[MAX_USERS];
static Session  s_sessions[MAX_SESSIONS];
static SemaphoreHandle_t s_lock = nullptr;

static uint8_t  s_failCount = 0;
static uint32_t s_lockUntil = 0;

struct Guard {   // RAII mutex
  Guard()  { xSemaphoreTake(s_lock, portMAX_DELAY); }
  ~Guard() { xSemaphoreGive(s_lock); }
};

// ---------------------------------------------------------------------------------------------
static void hashPassword(const uint8_t salt[16], const String& pass, uint8_t out[32]) {
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts(&ctx, 0);
  mbedtls_sha256_update(&ctx, salt, 16);
  mbedtls_sha256_update(&ctx, (const uint8_t*)pass.c_str(), pass.length());
  mbedtls_sha256_finish(&ctx, out);
  mbedtls_sha256_free(&ctx);
}

static bool ctEqual(const uint8_t* a, const uint8_t* b, size_t n) {   // constant-time compare
  uint8_t d = 0;
  for (size_t i = 0; i < n; i++) d |= a[i] ^ b[i];
  return d == 0;
}

static void setPassword(UserRec& u, const String& pass) {
  esp_fill_random(u.salt, sizeof(u.salt));
  hashPassword(u.salt, pass, u.hash);
}

static void saveUsers() {
  Preferences p;
  p.begin("users", false);
  p.putBytes("tbl", s_users, sizeof(s_users));
  p.end();
}

static int findUser(const String& name) {
  for (int i = 0; i < MAX_USERS; i++)
    if (s_users[i].used && name.equals(s_users[i].name)) return i;
  return -1;
}

static int adminCount() {
  int n = 0;
  for (auto& u : s_users) if (u.used && u.role == (uint8_t)Role::Admin) n++;
  return n;
}

static bool validUsername(const String& u) {
  if (u.length() < 2 || u.length() >= sizeof(UserRec::name)) return false;
  for (char c : u) if (!isalnum(c) && c != '_' && c != '-' && c != '.') return false;
  return true;
}

static void dropSessionsOf(const char* user) {
  for (auto& s : s_sessions) if (s.used && strcmp(s.user, user) == 0) s.used = false;
}

// ---------------------------------------------------------------------------------------------
void authBegin() {
  s_lock = xSemaphoreCreateMutex();
  memset(s_users, 0, sizeof(s_users));
  memset(s_sessions, 0, sizeof(s_sessions));
  Preferences p;
  p.begin("users", true);
  size_t n = p.getBytes("tbl", s_users, sizeof(s_users));
  p.end();
  if (n != sizeof(s_users) || adminCount() == 0) {
    memset(s_users, 0, sizeof(s_users));
    UserRec& u = s_users[0];
    strlcpy(u.name, DEFAULT_ADMIN_USER, sizeof(u.name));
    u.role = (uint8_t)Role::Admin;
    u.used = 1;
    u.isDefault = 1;
    setPassword(u, DEFAULT_ADMIN_PASS);
    saveUsers();
    Serial.println("[AUTH] created default admin account (admin/admin) - change it!");
  }
}

String authLogin(const String& user, const String& pass, const String& clientIp) {
  Guard g;
  uint32_t now = millis();
  if (s_lockUntil && (int32_t)(s_lockUntil - now) > 0) {
    Serial.printf("[AUTH] login from %s rejected: rate limited\n", clientIp.c_str());
    return "";
  }
  int idx = findUser(user);
  uint8_t h[32];
  // Always hash (even for unknown users) to keep timing uniform.
  hashPassword(idx >= 0 ? s_users[idx].salt : (const uint8_t*)"0123456789abcdef", pass, h);
  if (idx < 0 || !ctEqual(h, s_users[idx].hash, 32)) {
    if (++s_failCount >= 5) { s_lockUntil = now + 30000; s_failCount = 0; }
    Serial.printf("[AUTH] failed login for '%s' from %s\n", user.c_str(), clientIp.c_str());
    return "";
  }
  s_failCount = 0;
  s_lockUntil = 0;

  // pick a free or the least-recently-used session slot
  int slot = 0;
  for (int i = 0; i < MAX_SESSIONS; i++) {
    if (!s_sessions[i].used) { slot = i; break; }
    if (s_sessions[i].lastSeen < s_sessions[slot].lastSeen) slot = i;
  }
  uint8_t rnd[16];
  esp_fill_random(rnd, sizeof(rnd));
  Session& s = s_sessions[slot];
  for (int i = 0; i < 16; i++) sprintf(&s.token[i * 2], "%02x", rnd[i]);
  strlcpy(s.user, s_users[idx].name, sizeof(s.user));
  s.role = (Role)s_users[idx].role;
  s.lastSeen = now;
  s.used = true;
  Serial.printf("[AUTH] '%s' logged in from %s\n", s.user, clientIp.c_str());
  return String(s.token);
}

void authLogout(const String& token) {
  Guard g;
  for (auto& s : s_sessions) if (s.used && token.equals(s.token)) s.used = false;
}

SessionInfo authCheck(const String& token) {
  SessionInfo info;
  if (token.length() != 32) return info;
  Guard g;
  uint32_t now = millis();
  for (auto& s : s_sessions) {
    if (!s.used) continue;
    if (now - s.lastSeen > SESSION_TTL_MS) { s.used = false; continue; }
    if (token.equals(s.token)) {
      s.lastSeen = now;
      info.role = s.role;
      info.user = s.user;
      break;
    }
  }
  return info;
}

bool authUsingDefaultPassword() {
  Guard g;
  for (auto& u : s_users) if (u.used && u.isDefault) return true;
  return false;
}

String authUsersJson() {
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  Guard g;
  for (auto& u : s_users) {
    if (!u.used) continue;
    JsonObject o = arr.add<JsonObject>();
    o["user"] = u.name;
    o["role"] = u.role == (uint8_t)Role::Admin ? "admin" : "user";
    o["default"] = (bool)u.isDefault;
  }
  String out;
  serializeJson(doc, out);
  return out;
}

bool authUpsertUser(const String& user, const String& pass, Role role, String& err) {
  if (!validUsername(user)) { err = "username: 2-23 chars, letters/digits/_-."; return false; }
  if (pass.length() && pass.length() < 6) { err = "password must be at least 6 characters"; return false; }
  if (role != Role::Admin && role != Role::User) { err = "invalid role"; return false; }
  Guard g;
  int idx = findUser(user);
  if (idx < 0) {
    if (pass.isEmpty()) { err = "password required for new user"; return false; }
    for (int i = 0; i < MAX_USERS; i++) if (!s_users[i].used) { idx = i; break; }
    if (idx < 0) { err = "user table full"; return false; }
    memset(&s_users[idx], 0, sizeof(UserRec));
    strlcpy(s_users[idx].name, user.c_str(), sizeof(UserRec::name));
    s_users[idx].used = 1;
  } else if (s_users[idx].role == (uint8_t)Role::Admin && role != Role::Admin && adminCount() <= 1) {
    err = "cannot demote the last admin";
    return false;
  }
  s_users[idx].role = (uint8_t)role;
  if (pass.length()) {               // admin password reset
    setPassword(s_users[idx], pass);
    s_users[idx].isDefault = 0;
  }
  dropSessionsOf(s_users[idx].name); // force re-login with new role/password
  saveUsers();
  return true;
}

bool authDeleteUser(const String& user, const String& requester, String& err) {
  Guard g;
  int idx = findUser(user);
  if (idx < 0)              { err = "no such user"; return false; }
  if (user == requester)    { err = "you cannot delete yourself"; return false; }
  if (s_users[idx].role == (uint8_t)Role::Admin && adminCount() <= 1) { err = "cannot delete the last admin"; return false; }
  dropSessionsOf(s_users[idx].name);
  memset(&s_users[idx], 0, sizeof(UserRec));
  saveUsers();
  return true;
}

bool authChangeOwnPassword(const String& user, const String& oldPass, const String& newPass, String& err) {
  if (newPass.length() < 6) { err = "password must be at least 6 characters"; return false; }
  Guard g;
  int idx = findUser(user);
  if (idx < 0) { err = "no such user"; return false; }
  uint8_t h[32];
  hashPassword(s_users[idx].salt, oldPass, h);
  if (!ctEqual(h, s_users[idx].hash, 32)) { err = "current password is wrong"; return false; }
  setPassword(s_users[idx], newPass);
  s_users[idx].isDefault = 0;
  saveUsers();
  return true;
}
