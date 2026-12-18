// Interface between the firmware and the display driver. Kept separate from
// display_knob.cpp so main.cpp doesn't need to know about LovyanGFX.
#pragma once

#include <cstdint>

#include "config.h"
#include "evcc_state.h"

struct UiState {
  int pending = -1;        // mode the knob has pre-selected but not confirmed, -1 = none
  uint32_t pendingAt = 0;  // millis() the pending selection was made
  int animStep = 0;        // charge/battery animation phase
};

void displayBegin(const Config &cfg);
void displayRender(const EvccState &s, const UiState &ui, const Config &cfg);
// Shown while the device is in setup mode (captive portal open): the AP name to join and
// the setup URL.
void displayRenderSetupMode(const std::string &apSsid);
// Shown briefly after a WiFi connect attempt in setup mode failed, before reopening the
// captive portal.
void displayRenderWifiFailed();
void backlightSet(uint8_t percent);
