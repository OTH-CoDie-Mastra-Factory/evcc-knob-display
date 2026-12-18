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
void displayRenderNotConfigured();
void backlightSet(uint8_t percent);
