// Everything that depends on the exact display board lives here (Waveshare ESP32-S3-Touch-LCD-4.3).
#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <stddef.h>

namespace Board {
  bool begin();      // screen, touch, backlight, LVGL
  void lvglLock();   // hold while creating or changing anything on screen
  void lvglUnlock();
  void resyncScreen();
  String i2cDiag();      // which I2C chips answer: amplifier 0x2A, touch 0x5D/0x14, IO expander 0x24   // re-align the RGB screen after flash writes / Wi-Fi bursts (fixes a shifted picture)
  // The display's I2C bus (GPIO8 = SDA, GPIO9 = SCL), shared with the touch chip and the NAU7802.
  bool i2cWrite(uint8_t addr, const uint8_t* data, size_t len);
  bool i2cWriteRead(uint8_t addr, uint8_t reg, uint8_t* out, size_t len);
}
