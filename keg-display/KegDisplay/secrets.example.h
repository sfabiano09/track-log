// Copy this file to "secrets.h" (same folder) and fill in the real values.
// secrets.h is listed in .gitignore, so the passwords never end up on GitHub.
#pragma once

struct WifiNet { const char* ssid; const char* pass; };
static const WifiNet WIFI_NETS[] = {
  {"YOUR-PHONE-HOTSPOT-NAME", "hotspot-password"},   // the one used at the track
  {"SHOP-WIFI-NAME", "shop-wifi-password"},          // optional extras
};
static const int NUM_WIFI = sizeof(WIFI_NETS) / sizeof(WIFI_NETS[0]);

// The display's own Firebase login (see README, "Firebase setup").
#define FB_EMAIL    "keg@tracklog.team"
#define FB_PASSWORD "the-keg-login-password"
