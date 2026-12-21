// KEG grip-tester display — Tasca Racing
// Board: Waveshare ESP32-S3-Touch-LCD-4.3 + Adafruit NAU7802 on the NTT 500 N load cell.
// See ../README.md for how to install, load and calibrate.
#include <Arduino.h>
#include <time.h>
#include "config.h"
#include "board.h"
#include "store.h"
#include "measure.h"
#include "cloud.h"
#include "ui.h"
#include "timeutil.h"

static void stampPull(SavedPull& p) {
  memset(&p, 0, sizeof p);
  p.millisAt = millis();
  p.hasClock = Cloud::clockSet();
  const char* lane = LANES[Store::S.lane]; const char* loc = LOCS[Store::S.loc].code;
  if (p.hasClock) {
    time_t now = time(nullptr); struct tm t; localtime_r(&now, &t);
    static const char* D[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
    strftime(p.date, sizeof p.date, "%Y-%m-%d", &t);
    strftime(p.time, sizeof p.time, "%H:%M:%S", &t);
    strncpy(p.day, D[t.tm_wday], sizeof p.day - 1);
    eventIdFor(TRACKS[Store::S.track].name, t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, p.eid, sizeof p.eid);
    snprintf(p.id, sizeof p.id, "%s-%02d%02d%02d-%s-%s-k%u", p.date, t.tm_hour, t.tm_min, t.tm_sec, lane, loc,
             (unsigned)Store::S.kegNum);   // -k1..-k4: which KEG, so two displays never clash
  } else {
    // No clock yet: saved now, dated as soon as Wi-Fi sets the clock (same power-on).
    snprintf(p.id, sizeof p.id, "noclock-%lu", (unsigned long)p.millisAt);
  }
}

void setup() {
  Serial.begin(115200);
  Store::begin();
  if (!Board::begin()) Serial.println("Display failed to start");
  Board::lvglLock(); UI::begin(); Board::lvglUnlock();

  Cloud::setTimeZone(TRACKS[Store::S.track].tz);
  Cloud::begin();

  if (!Meas::begin()) {
    Serial.println("NAU7802 not found");
    Board::lvglLock(); UI::sensorMissing(); Board::lvglUnlock();
  }
}

void loop() {
  TestResult r;
  if (Meas::takeResult(r)) {
    SavedPull p; stampPull(p);
    // "Other" pulls are for reading off the screen only: not saved, not uploaded.
    bool other = strcmp(LOCS[Store::S.loc].code, "other") == 0;
    bool saved = other || Store::savePull(p, r, TRACKS[Store::S.track].name, LANES[Store::S.lane], LOCS[Store::S.loc].code);
    Board::lvglLock();
    UI::showResult(r, p);
    if (other) UI::toast("Other: shown only, not uploaded");
    if (!saved) UI::toast("Could not save this pull (storage full?)");
    Board::lvglUnlock();
  }
  static uint32_t last = 0;
  if (millis() - last >= 100) {
    last = millis();
    Board::lvglLock(); UI::tick(); Board::lvglUnlock();
  }
  delay(5);
}
