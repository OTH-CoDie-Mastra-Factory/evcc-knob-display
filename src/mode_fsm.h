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
