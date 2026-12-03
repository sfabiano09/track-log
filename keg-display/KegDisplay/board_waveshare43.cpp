// Board glue for the Waveshare ESP32-S3-Touch-LCD-4.3, using Espressif's ESP32_Display_Panel library
// (it already knows this board) and its LVGL v8 helper files lvgl_v8_port.h / lvgl_v8_port.cpp.
//
// BUILD DAY: copy lvgl_v8_port.h and lvgl_v8_port.cpp from the ESP32_Display_Panel library's
// Arduino LVGL example into this folder (README, step 5). This file is the part most likely to
// need a small fix when it first compiles; everything else is board-independent.
#include "board.h"
#include <Arduino.h>
#include <esp_display_panel.hpp>
#include <lvgl.h>
#include "lvgl_v8_port.h"
#include <driver/i2c.h>

// (no "using namespace": the library class is also called Board)

static esp_panel::board::Board* board = nullptr;
static const i2c_port_t PORT = I2C_NUM_0;   // the library sets this bus up for the touch chip
static const TickType_t I2C_TIMEOUT = pdMS_TO_TICKS(20);

bool Board::begin() {
  board = new esp_panel::board::Board();
  board->init();
#if LVGL_PORT_AVOID_TEARING_MODE
  board->getLCD()->configFrameBufferNumber(LVGL_PORT_DISP_BUFFER_NUM);
#endif
  if (!board->begin()) return false;
  return lvgl_port_init(board->getLCD(), board->getTouch());
}

void Board::lvglLock() { lvgl_port_lock(-1); }
void Board::lvglUnlock() { lvgl_port_unlock(); }

// The I2C driver serializes access to the bus itself, so the touch chip and the NAU7802 can share it.
bool Board::i2cWrite(uint8_t addr, const uint8_t* data, size_t len) {
  return i2c_master_write_to_device(PORT, addr, data, len, I2C_TIMEOUT) == ESP_OK;
}
bool Board::i2cWriteRead(uint8_t addr, uint8_t reg, uint8_t* out, size_t len) {
  return i2c_master_write_read_device(PORT, addr, &reg, 1, out, len, I2C_TIMEOUT) == ESP_OK;
}
