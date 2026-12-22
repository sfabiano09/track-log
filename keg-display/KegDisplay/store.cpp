#include "store.h"
#include "config.h"
#include "timeutil.h"
#include "board.h"
#include <Preferences.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <time.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

Settings Store::S;
static Preferences prefs;
static SemaphoreHandle_t mtx;
static uint32_t bootId = 0;
static const int KEEP_SENT = 300;   // uploaded pulls kept on the display as a backup

void Store::lock() { xSemaphoreTake(mtx, portMAX_DELAY); }
void Store::unlock() { xSemaphoreGive(mtx); }

void Store::begin() {
  mtx = xSemaphoreCreateMutex();
  prefs.begin("keg", false);
  S.calibrated = prefs.getBool("cal", false);
  S.calZeroRaw = prefs.getInt("zero", 0);
  S.scale      = prefs.getFloat("scale", 0.001f);
  S.track      = prefs.getUChar("track", 2);
  S.lane       = prefs.getUChar("lane", 0);
  S.loc        = prefs.getUChar("loc", 2);
  S.settleMs   = prefs.getUShort("settle", DEFAULT_SETTLE_MS);
  S.trimMs     = prefs.getUShort("trim", END_TRIM_MS); if (S.trimMs > 1000) S.trimMs = END_TRIM_MS;
  S.round10    = prefs.getBool("round10", false);
  S.autoZero   = prefs.getBool("autozero", true);
  S.calRef     = prefs.getFloat("calref", CAL_REFERENCE);
  S.kegNum     = prefs.getUChar("kegnum", 1); if (S.kegNum < 1 || S.kegNum > 4) S.kegNum = 1;
  if (S.calRef < 1000 || S.calRef > 9000) S.calRef = CAL_REFERENCE;
  if (S.track >= NUM_TRACKS) S.track = 0;
  if (S.lane >= NUM_LANES) S.lane = 0;
  if (S.loc >= NUM_LOCS) S.loc = 0;
  bootId = prefs.getUInt("boot", 0) + 1; prefs.putUInt("boot", bootId);

  if (!LittleFS.begin(true)) Serial.println("LittleFS failed");   // true = format on first use
  if (!LittleFS.exists("/pending")) LittleFS.mkdir("/pending");
  if (!LittleFS.exists("/sent")) LittleFS.mkdir("/sent");
}

void Store::saveSettings() {
  prefs.putBool("cal", S.calibrated); prefs.putInt("zero", S.calZeroRaw); prefs.putFloat("scale", S.scale);
  prefs.putUChar("track", S.track); prefs.putUChar("lane", S.lane); prefs.putUChar("loc", S.loc);
  prefs.putUShort("settle", S.settleMs); prefs.putUShort("trim", S.trimMs); prefs.putBool("round10", S.round10); prefs.putBool("autozero", S.autoZero);
  prefs.putFloat("calref", S.calRef); prefs.putUChar("kegnum", S.kegNum);
  Board::resyncScreen();
}

static float r1(float x) { return roundf(x * 10) / 10; }

bool Store::savePull(const SavedPull& p, const TestResult& r, const char* track, const char* lane, const char* loc) {
  JsonDocument d;
  d["id"] = p.id; d["eid"] = p.eid; d["track"] = track;
  d["date"] = p.date; d["time"] = p.time; d["day"] = p.day;
  d["lane"] = lane; d["loc"] = loc;
  d["ok"] = r.ok; d["problem"] = r.problem;
  d["avg"] = r1(r.avg); d["peak"] = r1(r.peak); d["var"] = r1(r.variation);
  d["winStart"] = r1(r.winStart); d["winEnd"] = r1(r.winEnd); d["dur"] = r1(r.duration);
  d["zero"] = r1(r.zeroOffset);
  d["rate"] = CURVE_RATE_HZ;
  JsonArray c = d["curve"].to<JsonArray>();
  for (int i = 0; i < r.nCurve; i++) c.add((int)lroundf(r.curve[i]));
  d["dev"] = String("keg-") + S.kegNum;
  d["clock"] = p.hasClock; d["ms"] = p.millisAt; d["boot"] = bootId;

  lock();
  String path = String("/pending/") + p.id + ".json";
  File f = LittleFS.open(path, "w");
  bool ok = f && serializeJson(d, f) > 0;
  if (f) f.close();
  unlock();
  Board::resyncScreen();
  return ok;
}

static int countDir(const char* dir) {
  File d = LittleFS.open(dir); if (!d) return 0;
  int n = 0; for (File f = d.openNextFile(); f; f = d.openNextFile()) n++;
  return n;
}

int Store::pendingCount() { lock(); int n = countDir("/pending"); unlock(); return n; }

// Oldest = smallest name (names start with the date and time). Pulls without a clock are skipped.
bool Store::nextPending(String& path, String& json) {
  lock();
  File d = LittleFS.open("/pending"); String best;
  for (File f = d.openNextFile(); f; f = d.openNextFile()) {
    String n = f.name();
    if (n.startsWith("noclock")) continue;
    if (best.isEmpty() || n < best) best = n;
  }
  bool found = !best.isEmpty();
  if (found) {
    path = "/pending/" + best;
    File f = LittleFS.open(path, "r"); json = f ? f.readString() : String(); if (f) f.close();
  }
  unlock();
  return found;
}

void Store::markUploaded(const String& path) {
  lock();
  String name = path.substring(path.lastIndexOf('/') + 1);
  LittleFS.rename(path, "/sent/" + name);
  // keep only the newest KEEP_SENT uploaded pulls
  while (countDir("/sent") > KEEP_SENT) {
    File d = LittleFS.open("/sent"); String oldest;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) { String n = f.name(); if (oldest.isEmpty() || n < oldest) oldest = n; }
    if (oldest.isEmpty() || !LittleFS.remove("/sent/" + oldest)) break;
  }
  unlock();
  Board::resyncScreen();
}

int Store::clearPending() {
  lock(); int n = 0;
  File d = LittleFS.open("/pending"); String names[60]; int k = 0;
  for (File f = d.openNextFile(); f && k < 60; f = d.openNextFile()) names[k++] = f.name();
  for (int i = 0; i < k; i++) if (LittleFS.remove("/pending/" + names[i])) n++;
  unlock(); Board::resyncScreen(); return n;
}

// Newest first: names start with the date and time; "noclock-..." pulls (clock not set yet) are the newest.
static bool newer(const String& a, const String& b) {
  bool na = a.startsWith("noclock"), nb = b.startsWith("noclock");
  if (na != nb) return na;
  return b < a;
}

int Store::recent(Row* out, int max) {
  lock();
  // Pick the newest `max` names from both folders.
  String names[30]; bool sent[30]; int n = 0; if (max > 30) max = 30;
  const char* dirs[2] = {"/pending", "/sent"};
  for (int di = 0; di < 2; di++) {
    File d = LittleFS.open(dirs[di]); if (!d) continue;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
      String nm = f.name();
      if (di == 1) {                                  // an uploaded pull re-queued as deleted is listed once, from /pending
        bool dup = false; for (int i = 0; i < n; i++) if (!sent[i] && names[i] == nm) { dup = true; break; }
        if (dup) continue;
      }
      int pos = n;
      while (pos > 0 && newer(nm, names[pos - 1])) pos--;
      if (pos >= max) continue;
      int last = n < max ? n : max - 1;
      for (int i = last; i > pos; i--) { names[i] = names[i - 1]; sent[i] = sent[i - 1]; }
      names[pos] = nm; sent[pos] = di == 1; if (n < max) n++;
    }
  }
  // Read the summary of each (a filter skips the curve).
  JsonDocument filter;
  for (const char* k : {"date", "time", "day", "lane", "loc", "avg", "ok", "clock", "deleted"}) filter[k] = true;
  int k = 0;
  for (int i = 0; i < n; i++) {
    File f = LittleFS.open(String(dirs[sent[i] ? 1 : 0]) + "/" + names[i], "r"); if (!f) continue;
    JsonDocument doc; DeserializationError e = deserializeJson(doc, f, DeserializationOption::Filter(filter)); f.close();
    if (e || (doc["deleted"] | false)) continue;      // deleted pulls are hidden
    Row& r = out[k++];
    strlcpy(r.name, names[i].c_str(), sizeof r.name);
    strlcpy(r.date, doc["date"] | "", sizeof r.date); strlcpy(r.time, doc["time"] | "", sizeof r.time);
    strlcpy(r.day, doc["day"] | "", sizeof r.day);
    strlcpy(r.lane, doc["lane"] | "", sizeof r.lane); strlcpy(r.loc, doc["loc"] | "", sizeof r.loc);
    r.avg = doc["avg"] | 0.0f; r.ok = doc["ok"] | false; r.sent = sent[i]; r.hasClock = doc["clock"] | false;
  }
  unlock();
  return k;
}

bool Store::deletePull(const Row& r) {
  lock(); bool ok = false;
  if (!r.sent) ok = LittleFS.remove(String("/pending/") + r.name);
  else {
    // Already in Firebase: queue a copy marked deleted. The next Upload overwrites the Firebase copy with it.
    String path = String("/sent/") + r.name;
    File f = LittleFS.open(path, "r");
    if (f) {
      JsonDocument doc; DeserializationError e = deserializeJson(doc, f); f.close();
      if (!e) {
        doc["deleted"] = true;
        File o = LittleFS.open(String("/pending/") + r.name, "w");
        if (o) { ok = serializeJson(doc, o) > 0; o.close(); }
        if (ok) LittleFS.remove(path);
      }
    }
  }
  unlock(); Board::resyncScreen();
  return ok;
}

int Store::noClockCount() {
  lock(); int n = 0; File d = LittleFS.open("/pending");
  for (File f = d.openNextFile(); f; f = d.openNextFile()) if (String(f.name()).startsWith("noclock")) n++;
  unlock(); return n;
}

void Store::fixClock() {
  time_t now = time(nullptr); if (now < 1700000000) return;   // clock still not set
  lock();
  File d = LittleFS.open("/pending"); String names[40]; int n = 0;
  for (File f = d.openNextFile(); f && n < 40; f = d.openNextFile()) if (String(f.name()).startsWith("noclock")) names[n++] = f.name();
  for (int i = 0; i < n; i++) {
    String path = "/pending/" + names[i];
    File f = LittleFS.open(path, "r"); JsonDocument doc; DeserializationError e = deserializeJson(doc, f); f.close();
    if (e) continue;
    if (doc["boot"].as<uint32_t>() != bootId) continue;          // from an earlier power-on: time unknown, leave it
    time_t when = now - (time_t)((millis() - doc["ms"].as<uint32_t>()) / 1000);
    struct tm t; localtime_r(&when, &t);
    char date[11], tm_[9], day[4], id[48], eid[48];
    static const char* DAYS[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
    strftime(date, sizeof date, "%Y-%m-%d", &t); strftime(tm_, sizeof tm_, "%H:%M:%S", &t); strcpy(day, DAYS[t.tm_wday]);
    eventIdFor(doc["track"] | "track", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, eid, sizeof eid);
    snprintf(id, sizeof id, "%s-%02d%02d%02d-%s-%s-k%u", date, t.tm_hour, t.tm_min, t.tm_sec,
             (const char*)(doc["lane"] | ""), (const char*)(doc["loc"] | ""), (unsigned)S.kegNum);
    doc["date"] = date; doc["time"] = tm_; doc["day"] = day; doc["eid"] = eid; doc["id"] = id; doc["clock"] = true;
    File o = LittleFS.open(String("/pending/") + id + ".json", "w");
    if (o) { serializeJson(doc, o); o.close(); LittleFS.remove(path); }
  }
  unlock();
}
