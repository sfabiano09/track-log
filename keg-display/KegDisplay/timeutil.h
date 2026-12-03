// Date helpers that match Track Log (fb.js): race id = track slug + the Wednesday that starts the race week.
// Plain C++ so it can be tested on a computer.
#pragma once
#include <stdio.h>
#include <string.h>
#include <ctype.h>

// Days since 1970-01-01 for a calendar date (works for any year we care about).
static inline long daysFromCivil(int y, int m, int d) {
  y -= m <= 2; long era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long)doe - 719468;
}
static inline void civilFromDays(long z, int& y, int& m, int& d) {
  z += 719468; long era = (z >= 0 ? z : z - 146096) / 146097; unsigned doe = (unsigned)(z - era * 146097);
  unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; long yy = (long)yoe + era * 400;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100); unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1; m = mp < 10 ? mp + 3 : mp - 9; y = (int)(yy + (m <= 2));
}

// "Las Vegas" -> "las-vegas", "St. Louis" -> "st-louis" (same as fb.js slug()).
static inline void slugify(const char* in, char* out, size_t cap) {
  size_t o = 0; bool dash = false;
  for (const char* p = in; *p && o + 1 < cap; p++) {
    char c = (char)tolower((unsigned char)*p);
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) { out[o++] = c; dash = false; }
    else if (o > 0 && !dash) { out[o++] = '-'; dash = true; }
  }
  while (o > 0 && out[o - 1] == '-') o--;
  out[o] = 0;
}

// Race id for a track and a local date, e.g. ("Pomona", 2027,3,14) -> "pomona-2027-03-10".
static inline void eventIdFor(const char* track, int y, int m, int d, char* out, size_t cap) {
  long days = daysFromCivil(y, m, d);
  int dow = (int)((days + 4) % 7); if (dow < 0) dow += 7;   // 1970-01-01 was a Thursday (4); 0 = Sunday
  int back = (dow - 3 + 7) % 7;                              // back to Wednesday
  int wy, wm, wd; civilFromDays(days - back, wy, wm, wd);
  char slug[48]; slugify(track, slug, sizeof slug);
  snprintf(out, cap, "%s-%04d-%02d-%02d", slug, wy, wm, wd);
}
