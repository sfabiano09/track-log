// Minimal driver for the NAU7802 load cell amplifier (Adafruit 4538).
// It talks through Board::i2c...() so it shares the display's I2C bus safely with the touch chip.
#pragma once
#include <stdint.h>

namespace NAU7802 {
  bool begin();                 // reset, power up, 3.0 V excitation, gain 128, 320 samples/s, calibrate
  bool available();             // a new reading is ready
  bool read(int32_t& raw);      // signed 24-bit reading
  bool present();               // answers on the bus
}
