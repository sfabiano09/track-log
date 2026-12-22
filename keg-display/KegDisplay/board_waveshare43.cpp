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
// New-style ESP-IDF I2C driver. The display library uses it, and the old <driver/i2c.h> driver
// cannot be linked alongside it (the board aborts at power-on with "i2c: CONFLICT!").
#include <driver/i2c_master.h>
#include <esp_lcd_panel_rgb.h>

// (no "using namespace": the library class is also called Board)

static esp_panel::board::Board* board = nullptr;
static const int I2C_TIMEOUT_MS = 20;

bool Board::begin() {
  board = new esp_panel::board::Board();
  board->init();
  // Bigger RGB bounce buffer (library default is width x 10): fewer glitch lines when flash
  // writes or Wi-Fi briefly hold up PSRAM. See the library's Arduino FAQ, "screen drift".
  auto bus = static_cast<esp_panel::drivers::BusRGB*>(board->getLCD()->getBus());
  bus->configRGB_BounceBufferSize(800 * 20);
#if LVGL_PORT_AVOID_TEARING_MODE
  board->getLCD()->configFrameBufferNumber(LVGL_PORT_DISP_BUFFER_NUM);
#endif
  if (!board->begin()) return false;
  return lvgl_port_init(board->getLCD(), board->getTouch());
}

// The RGB screen reads its picture from PSRAM continuously. When a flash write or a Wi-Fi burst
// stalls PSRAM, the screen can lose its place and show the picture shifted ("drift") until it is
// restarted. esp_lcd_rgb_panel_restart() restarts it at the start of the next frame, so it is invisible.
void Board::resyncScreen() {
  if (!board || !board->getLCD()) return;
  esp_lcd_panel_handle_t h = board->getLCD()->getRefreshPanelHandle();
  if (h) esp_lcd_rgb_panel_restart(h);
}

void Board::lvglLock() { lvgl_port_lock(-1); }
void Board::lvglUnlock() { lvgl_port_unlock(); }

// The display library has already set up the I2C bus (for the touch chip and IO expander).
// We borrow that bus and add the NAU7802 as one more device on it; the driver keeps
// the touch chip and the NAU7802 from talking over each other.
static i2c_master_bus_handle_t bus = nullptr;
struct Dev { uint8_t addr; i2c_master_dev_handle_t h; };
static Dev devs[4];
static int nDevs = 0;

static i2c_master_dev_handle_t devFor(uint8_t addr) {
  for (int i = 0; i < nDevs; i++) if (devs[i].addr == addr) return devs[i].h;
  if (!bus) {
    for (int p = 0; p < 2 && !bus; p++) {
      if (i2c_master_get_bus_handle((i2c_port_num_t)p, &bus) != ESP_OK) bus = nullptr;
    }
    if (!bus) return nullptr;
  }
  if (nDevs >= 4) return nullptr;
  i2c_device_config_t cfg = {};
  cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  cfg.device_address = addr;
  cfg.scl_speed_hz = 100000;
  i2c_master_dev_handle_t h = nullptr;
  if (i2c_master_bus_add_device(bus, &cfg, &h) != ESP_OK) return nullptr;
  devs[nDevs++] = {addr, h};
  return h;
}

String Board::i2cDiag() {
  if (!bus) {
    for (int p = 0; p < 2 && !bus; p++)
      if (i2c_master_get_bus_handle((i2c_port_num_t)p, &bus) != ESP_OK) bus = nullptr;
  }
  if (!bus) return "I2C: no bus handle";
  String s = "I2C:";
  const uint8_t addrs[] = {0x2A, 0x5D, 0x14, 0x24};
  const char* names[] = {"amp", "touch", "touch", "expander"};
  for (int i = 0; i < 4; i++) {
    esp_err_t e = i2c_master_probe(bus, addrs[i], 50);
    if (e == ESP_OK) s += String(" ") + names[i] + " 0x" + String(addrs[i], HEX) + " ok;";
    else if (i == 0) s += String(" amp 0x2A ") + esp_err_to_name(e) + ";";
  }
  return s;
}

bool Board::i2cWrite(uint8_t addr, const uint8_t* data, size_t len) {
  i2c_master_dev_handle_t h = devFor(addr);
  return h && i2c_master_transmit(h, data, len, I2C_TIMEOUT_MS) == ESP_OK;
}
bool Board::i2cWriteRead(uint8_t addr, uint8_t reg, uint8_t* out, size_t len) {
  i2c_master_dev_handle_t h = devFor(addr);
  return h && i2c_master_transmit_receive(h, &reg, 1, out, len, I2C_TIMEOUT_MS) == ESP_OK;
}
