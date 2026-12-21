// Minimal I2C driver for the CST8xx family of capacitive touch controllers (CST816,
// CST816D, CST826) used by both target boards' touch overlays. Only reads single-touch
// position/pressed state, which is all the UI needs (tap-to-advance, ring/chip taps).
//
// NEEDS HARDWARE VERIFICATION: register layout matches the common CST816-family map used
// by most Arduino/ESPHome drivers, but coordinate orientation (swap/invert X-Y) is not
// confirmed against either physical panel yet; check against real hardware in Phase 7's
// device checklist and adjust touchCst8xxRead()'s coordinate mapping if taps land
// mirrored or rotated.
#pragma once

#include <cstdint>

struct TouchPoint {
  bool pressed = false;
  int16_t x = 0;
  int16_t y = 0;
};

// addr is the controller's I2C address (0x15 for CST816/CST816D/CST826). rst, when given, is the
// controller's reset line, pulsed low before use.
void touchCst8xxBegin(uint8_t sda, uint8_t scl, uint8_t addr, int rst = -1);

// Polls the controller over I2C and returns the current single-touch point. pressed is
// false when no finger is on the panel.
TouchPoint touchCst8xxRead();
