// Rotary encoder + knob-button driver. Pin assignments and encoder electrical behaviour
// differ per board (selected by BOARD_ELECROW_2P1 / BOARD_ESP32S3_1P8 build flags):
//
// - ELECROW CrowPanel 2.1" Rotary: true quadrature encoder (A=GPIO4, B=GPIO42) plus a
//   push-button wired through the panel's PCF8574 I/O expander (see board_io.h).
// - ESP32-S3 1.8" Knob Display: dual-pulse encoder (one pulse per detent on a dedicated
//   clockwise pin and a dedicated counter-clockwise pin, GPIO8/GPIO7) with NO physical
//   push button on the purchased variant this was written against.
//   NEEDS HARDWARE VERIFICATION: confirm against the actual purchased unit -- some
//   vendors ship a 1.8" knob display with a press switch. Until confirmed,
//   knobTakePress()/knobButtonIsDown()/knobFactoryResetHeld() are no-ops on this board;
//   every action reachable by a knob press is still reachable by touch (ui_screens.cpp),
//   except factory reset, which currently has no non-button fallback -- see
//   docs/specs/evcc-knob-remote.md Phase 7 risk notes.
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

// Milliseconds the button was held down for the press knobTakePress() last reported.
// Only meaningful right after a knobTakePress() call that returned true.
uint32_t knobTakePressDurationMs();

// Returns the current raw button state (true = held down). Safe to call repeatedly from
// loop() to time a long-press without blocking; does not consume/affect knobTakePress().
bool knobButtonIsDown();
