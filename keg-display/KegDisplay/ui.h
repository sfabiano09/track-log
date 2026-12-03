// The touchscreen: main result screen plus the Check, Compare and Settings panels (LVGL 8).
#pragma once
#include "analysis.h"
#include "store.h"

namespace UI {
  void begin();                                          // build everything (call while holding Board::lvglLock)
  void tick();                                           // ~10 times a second, while holding the lock
  void showResult(const TestResult& r, const SavedPull& p);
  void toast(const char* msg);                           // short message at the bottom of the screen
  void sensorMissing();                                  // amplifier not found at power-on
}
