#include "nau7802.h"
#include "board.h"
#include <Arduino.h>

// Register map (NAU7802 datasheet)
static const uint8_t ADDR = 0x2A;
enum : uint8_t { PU_CTRL = 0x00, CTRL1 = 0x01, CTRL2 = 0x02, ADCO_B2 = 0x12, ADC_REG = 0x15, PGA_PWR = 0x1C };
// PU_CTRL bits
enum : uint8_t { RR = 1 << 0, PUD = 1 << 1, PUA = 1 << 2, PUR = 1 << 3, CS = 1 << 4, CR = 1 << 5, AVDDS = 1 << 7 };

static bool rd(uint8_t reg, uint8_t& v) { return Board::i2cWriteRead(ADDR, reg, &v, 1); }
static bool wr(uint8_t reg, uint8_t v) { uint8_t b[2] = {reg, v}; return Board::i2cWrite(ADDR, b, 2); }
static bool setBits(uint8_t reg, uint8_t mask, uint8_t val) {
  uint8_t v; if (!rd(reg, v)) return false; v = (v & ~mask) | (val & mask); return wr(reg, v);
}

bool NAU7802::present() { uint8_t v; return rd(PU_CTRL, v); }

bool NAU7802::begin() {
  if (!present()) return false;
  // Reset, then power up the digital and analog parts and wait for "ready".
  if (!setBits(PU_CTRL, RR, RR)) return false;
  delay(2);
  if (!setBits(PU_CTRL, RR, 0)) return false;
  if (!setBits(PU_CTRL, PUD | PUA, PUD | PUA)) return false;
  uint32_t t0 = millis(); uint8_t v = 0;
  do { delay(2); rd(PU_CTRL, v); } while (!(v & PUR) && millis() - t0 < 200);
  if (!(v & PUR)) return false;
  // Internal LDO at 3.0 V (VLDO = 101) powers the load cell; gain 128 (GAINS = 111).
  if (!setBits(CTRL1, 0x3F, (0b101 << 3) | 0b111)) return false;
  if (!setBits(PU_CTRL, AVDDS, AVDDS)) return false;
  // 320 samples per second (CRS = 111), channel 1.
  if (!setBits(CTRL2, 0x70 | 0x80, 0b111 << 4)) return false;
  // Recommended in the datasheet / reference drivers: chopper clock off, PGA output cap on.
  if (!setBits(ADC_REG, 0x30, 0x30)) return false;
  if (!setBits(PGA_PWR, 0x80, 0x80)) return false;
  // Start conversions, let the LDO settle, then run the internal offset calibration.
  if (!setBits(PU_CTRL, CS, CS)) return false;
  delay(300);
  if (!setBits(CTRL2, 0x03 | 0x04, 0x04)) return false;      // CALMOD = internal, CALS = start
  t0 = millis();
  do { delay(5); rd(CTRL2, v); } while ((v & 0x04) && millis() - t0 < 1000);
  return !(v & 0x08);                                         // CAL_ERR clear = good
}

bool NAU7802::available() { uint8_t v; return rd(PU_CTRL, v) && (v & CR); }

bool NAU7802::read(int32_t& raw) {
  uint8_t b[3];
  if (!Board::i2cWriteRead(ADDR, ADCO_B2, b, 3)) return false;
  uint32_t u = ((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[2];
  raw = (int32_t)(u << 8) >> 8;                                // sign-extend 24 bits
  return true;
}
