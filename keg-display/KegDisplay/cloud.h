// Wi-Fi, the clock, and uploading saved pulls to Firebase (runs in the background).
#pragma once
#include <Arduino.h>

namespace Cloud {
  void begin();                     // starts the background task
  void setTimeZone(const char* tz); // call when the track changes
  bool wifiUp();
  bool clockSet();
  String status();                  // short text for the screen, e.g. "Uploaded" / "No Wi-Fi" / "Login failed"
  String lastError();               // why the last sign-in/upload failed (code and Firebase message), "" if none
  String lastUploadedId();          // id of the most recent pull that reached Firebase
}
