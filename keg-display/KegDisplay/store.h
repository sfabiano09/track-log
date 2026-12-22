// Settings (kept through power-off) and the list of saved pulls waiting to upload.
#pragma once
#include <Arduino.h>
#include "analysis.h"
#include "config.h"

struct Settings {
  bool     calibrated = false;
  int32_t  calZeroRaw = 0;       // raw reading lying flat
  float    scale = 0.001f;       // display counts per raw unit
  uint8_t  track = 2, lane = 0, loc = 2;   // indexes into TRACKS / LANES / LOCS
  uint16_t settleMs = DEFAULT_SETTLE_MS;
  uint16_t trimMs = END_TRIM_MS;     // end the averaging window this much before the plateau ends
  bool     round10 = false;      // show to the nearest 10 like the DFI2
  bool     autoZero = true;
  float    calRef = CAL_REFERENCE;
  uint8_t  kegNum = 1;           // which KEG this display is on (1-4); goes in each pull as dev "keg-N"   // what this tester should read standing on end (set in Settings)
};

// One finished pull, as saved on the display and uploaded to Firebase.
struct SavedPull {
  char id[48];        // e.g. "2027-03-14-144107-L-k60"
  char eid[48];       // race id, e.g. "pomona-2027-03-10"
  char date[11], time[9], day[4];
  bool hasClock;      // false = the clock wasn't set yet (waits for it, see Store::fixClock)
  uint32_t millisAt;  // when it was taken (for fixing the clock later in the same power-on)
};

namespace Store {
  extern Settings S;
  void begin();
  void saveSettings();

  // Saves a pull to flash; returns false if flash is full.
  bool savePull(const SavedPull& p, const TestResult& r, const char* track, const char* lane, const char* loc);
  int  pendingCount();
  // Oldest waiting pull as JSON (fills path too); false if none.
  bool nextPending(String& path, String& json);
  void markUploaded(const String& path);
  int  clearPending();   // deletes every pull still waiting to upload; returns how many
  // Gives pulls taken before the clock was set their real date and time (same power-on only).
  void fixClock();
  int  noClockCount();

  // Recent pulls (waiting and uploaded), newest first, for the Recent pulls page.
  struct Row {
    char name[56];                 // file name, e.g. "2026-12-18-133700-L-k60.json"
    char date[11], time[9], day[4];
    char lane[4], loc[8];
    float avg; bool ok, sent, hasClock;
  };
  int  recent(Row* out, int max);
  // Deletes a pull. Waiting: removed from the display. Uploaded: marked deleted and queued, so the next
  // Upload tells Firebase (Add KEG then hides it). Returns false if it wasn't found.
  bool deletePull(const Row& r);

  void lock(); void unlock();   // flash is shared by the screen and the upload task
}
