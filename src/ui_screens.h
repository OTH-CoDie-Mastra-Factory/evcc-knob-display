// LVGL screens for the evcc knob remote: Home, Mode picker, SoC limit editor,
// Energy flow, Plan. Ported from evcc-knob-display-concept/prototypes/1/ui_app.c,
// driven by real evcc state (EvccState/Config) instead of the prototype's mock
// app_state_t. Shared by both target boards -- board-specific code only provides
// the LVGL display/touch/encoder drivers (display_driver_2p1.cpp / _1p8.cpp).
#pragma once

#include <cstdint>

#include "config.h"
#include "evcc_state.h"
#include "mode_fsm.h"

// Builds all five screens and loads the Energy-flow screen (the first screen shown
// after boot/reconnect, per spec). Call once after the board's LVGL display driver
// has initialised lv_init()/the display + indev drivers.
void uiScreensBegin(const Config &cfg);

// Feeds a new state snapshot in; re-renders the currently active screen if its
// content depends on evcc state (Home/Energy/Plan always do; Mode/Limit only show
// the locally-previewed value and ignore state updates while editing).
void uiScreensSetState(const EvccState &state, const Config &cfg);

Screen uiScreensCurrent();

// Knob/touch input, called from main.cpp's loop.
void uiScreensHandleRotate(int dir);
void uiScreensHandlePress(bool pressed, uint32_t pressDurationMs);

// Drives the 3s-idle auto-confirm on the Mode picker and SoC limit editor.
void uiScreensTick();

// The display starts going dark (true) or lights again (false). Going dark pauses animations and
// puts a transparent cover on top that takes the waking touch while the backlight fades out;
// uiScreensCoverBlack() then makes it all black. Waking redraws at once, before the caller turns
// the backlight up.
void uiScreensSetAsleep(bool asleep);
// The backlight fade-out finished: the cover turns opaque black, so no still image stays on the panel.
void uiScreensCoverBlack();

// A short line of text at the bottom of every screen (firmware version, update progress); "" hides
// it. forMs > 0 hides it again after that long.
void uiScreensShowNotice(const char *text, uint32_t forMs = 0);

// True once after the loadpoint picker confirmed a different loadpoint (1-based in `loadpoint`).
bool uiScreensTakeLoadpointChange(int &loadpoint);
