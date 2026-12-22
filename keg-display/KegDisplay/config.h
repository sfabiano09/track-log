// KEG grip-tester display: settings and pick lists.
// Passwords do NOT go in this file (this repo is public). Copy secrets.example.h to
// secrets.h and put the Wi-Fi and Firebase passwords there; secrets.h is never committed.
#pragma once
#include <Arduino.h>

// ---------- Firebase: same project as Track Log Live (these two values are public) ----------
#define FB_API_KEY   "AIzaSyDwOMi5iZjscZZf27CEwoX5ADFpoadrt3w"
#define FB_PROJECT   "tasca-racing-track-log"
#define DEVICE_NAME  "keg"     // (unused: each display picks KEG 1-4 in Settings)

// ---------- Calibration (same counts the DFI2 shows) ----------
#define CAL_REFERENCE    4565.0f  // default on-end target (each tester's own target is set in Settings)
#define CHECK_TOLERANCE  20.0f    // daily check passes within +/- this
#define AUTOZERO_WINDOW  200.0f   // auto-zero only accepted within this of the calibrated zero

// ---------- Test detection and averaging (display counts) ----------
#define SAMPLE_RATE_HZ     320    // NAU7802 output rate
#define CURVE_RATE_HZ      25     // curve points saved and drawn per second
#define START_THRESHOLD    150.0f // force that means "a pull has started"
#define END_THRESHOLD      100.0f // force below this (after the pull) means "back home"
#define END_HOLD_MS        150    // ...for this long
#define PRE_TRIGGER_MS     300    // keep this much before the start
#define MAX_TEST_MS       12000   // longest pull recorded (forward stroke is about 6-7 s)
#define START_HOLD_MS        60   // force must stay above START_THRESHOLD this long to start a pull
#define MIN_PULL_MS        3000   // shorter than this = a bump while moving the tester, ignored (real pulls are about 6.5 s)
#define RETURN_IGNORE_MS   5000   // after a pull ends, ignore the motor's return stroke for this long
#define DEFAULT_SETTLE_MS  400    // skip this long after the breakaway peak
#define END_TRIM_MS        200    // skip this long before the drop-off
#define DROP_FRACTION      0.94f  // window ends where force falls below this share of its level 0.3 s earlier
#define MIN_WINDOW_MS      300    // shorter averaging window = test flagged "short"

// ---------- Pick lists: identical to Track Log Live (live/index.html) ----------
struct Track { const char* name; const char* tz; };  // tz = POSIX time zone of the track
#define TZ_E  "EST5EDT,M3.2.0,M11.1.0"
#define TZ_C  "CST6CDT,M3.2.0,M11.1.0"
#define TZ_AZ "MST7"
#define TZ_P  "PST8PDT,M3.2.0,M11.1.0"
static const Track TRACKS[] = {
  {"Gainesville", TZ_E}, {"Phoenix", TZ_AZ}, {"Pomona", TZ_P}, {"Charlotte", TZ_E},
  {"Valdosta", TZ_E}, {"Joliet", TZ_C}, {"Budds Creek", TZ_E}, {"Epping", TZ_E},
  {"Bristol", TZ_E}, {"Norwalk", TZ_E}, {"Sonoma", TZ_P}, {"Seattle", TZ_P},
  {"Brainerd", TZ_C}, {"Indy", TZ_E}, {"Martin", TZ_E}, {"Rockingham", TZ_E},
  {"St. Louis", TZ_C}, {"Dallas", TZ_C}, {"Las Vegas", TZ_P},
};
static const int NUM_TRACKS = sizeof(TRACKS) / sizeof(TRACKS[0]);

static const char* const LANES[] = {"L", "R", "1", "2", "3", "4"};
static const int NUM_LANES = 6;

// code = the Track Log Live field the pull fills; label = what the button shows
struct Loc { const char* code; const char* label; };
static const Loc LOCS[] = {
  {"slKeg", "Behind line"}, {"k10", "10 ft"}, {"k60", "60 ft"},
  {"k80", "80 ft"}, {"k125", "125 ft"}, {"k330", "330 ft"},
  {"other", "Other"},          // shown on screen only: not saved, not uploaded
};
static const int NUM_LOCS = 7;
