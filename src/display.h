// Interface between the firmware and the board's LVGL display driver. Screen content is
// owned by ui_screens.h; this covers only panel bring-up and the pre-UI setup/WiFi-failed
// screens shown before ui_screens is initialised.
#pragma once

#include <cstdint>
#include <string>

#include "config.h"

void displayBegin(const Config &cfg);
// Shown while the device is in setup mode (captive portal open): the AP name to join and
// the setup URL.
void displayRenderSetupMode(const std::string &apSsid);
// Shown briefly after a WiFi connect attempt in setup mode failed, before reopening the
// captive portal.
void displayRenderWifiFailed();
// Backlight brightness in permille (0..1000), on a perceptual curve (backlight_fade.h).
void backlightSetPermille(uint16_t permille);
inline void backlightSet(uint8_t percent) { backlightSetPermille((uint16_t)percent * 10); }
