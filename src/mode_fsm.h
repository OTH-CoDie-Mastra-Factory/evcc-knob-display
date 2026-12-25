// Mode-select / timing state machine. Pure, millis-parameterised functions so they run
// unchanged under the native test target.
#pragma once

#include <cstdint>

#include "config.h"
#include "evcc_state.h"

// Next enabled mode in direction dir (+1 / -1), starting from `from`. Skips disabled modes;
// returns `from` unchanged if no other mode is enabled.
int nextMode(int from, int dir, const Config &cfg);

// True once an unconfirmed mode selection has been pending for timeoutMs.
bool pendingExpired(uint32_t pendingAt, uint32_t now, uint32_t timeoutMs = 8000);

// True once the display should go to sleep. timeoutS == 0 means never sleep.
bool displayShouldSleep(uint32_t lastActivity, uint32_t now, uint16_t timeoutS);

// Converts the configured wake-hold window (minutes) to milliseconds.
uint32_t wakeHoldMs(uint16_t wakeMinutes);

// True while the display should be held awake after an explicit wake (HTTP /wake or
// a knob press while asleep), independent of the idle timeout.
bool wakeHoldActive(uint32_t wakeAt, uint32_t now, uint32_t holdMs);

// Advances the charge/battery animation step, cycling through 0..animSteps+2.
int nextAnimStep(int step, int animSteps);

// True while the charge/battery animation should keep advancing.
bool isAnimationActive(const EvccState &s, const Config &cfg, float threshold = 50.0f);

// The charging sweep on Home runs while a car charges and the power shown is above 0.0 kW (issue
// #46): evcc's charging flag can stay true for a while after the power has dropped, and the number
// shows anything below 50 W as 0.0. An unknown power (NaN) follows the flag alone.
bool sweepWanted(const EvccState &s);

// -- Screen navigation (evcc-knob-remote spec) --------------------------------------

enum Screen { SCREEN_ENERGY = 0, SCREEN_HOME, SCREEN_MODE, SCREEN_LIMIT, SCREEN_PLAN, SCREEN_LOADPOINT };

// Where a Home-screen knob press lands (as in andig/evcc-knob). `pressed` false means "no
// press happened" (the knob was only rotated, which opens the Mode picker).
// press < 1000ms -> SoC limit editor; press >= 1000ms -> loadpoint picker.
Screen homeScreenFor(bool pressed, uint32_t pressDurationMs);

// Swiping between the pages Home -> Energy flow -> Plan, stopping at both ends. dir +1 = next
// page (swipe left), -1 = previous (swipe right). Other screens don't swipe: returned unchanged.
Screen pageAfterSwipe(Screen current, int dir);

// The page for the car state (issue #43): Home with a car plugged in, otherwise Energy flow.
// Shown after waking from sleep.
Screen pageForCar(bool connected);

// The automatic switch when the car connects or disconnects: connecting turns Energy flow into
// Home, disconnecting Home into Energy flow. Any other screen (Plan, pickers, limit editor) stays.
Screen pageAfterCarChange(Screen current, bool wasConnected, bool connected);

// Clamp+step for the SoC/limit editor: steps by 5, clamped to 0-100 (percent) or 0-60 (kWh).
int nextLimitValue(int from, int dir, bool socKnown);
