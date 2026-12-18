// Rotary encoder + push-button driver for the CrowPanel 1.28" knob
// (encoder A = GPIO45, B = GPIO42, switch = GPIO41). Arduino-only, interrupt-driven.
#pragma once

#include <cstdint>

void knobBegin();

// Polls the button pin directly (no interrupts yet) for holdMs milliseconds. Returns true
// only if it stayed held (LOW, since the pin is pulled up) for the whole duration. Call
// before knobBegin() so the raw pin state isn't affected by the encoder/button ISRs.
bool knobFactoryResetHeld(uint32_t holdMs);

// Returns accumulated encoder detents since the last call (positive = clockwise) and
// resets the counter to zero.
int knobTakeSteps();

// Returns true once if the button was pressed (and released) since the last call.
bool knobTakePress();

// Returns the current raw button state (true = held down). Safe to call repeatedly from
// loop() to time a long-press without blocking; does not consume/affect knobTakePress().
bool knobButtonIsDown();
