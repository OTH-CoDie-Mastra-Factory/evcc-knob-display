// Rotary encoder + knob-button driver. Pin assignments and encoder electrical behaviour
// differ per board (selected by BOARD_ELECROW_2P1 / BOARD_ESP32S3_1P8 build flags):
//
// - ELECROW CrowPanel 2.1" Rotary: quadrature encoder (A=GPIO42, B=GPIO4, polled as in
//   Elecrow's example) plus a push-button wired through the panel's PCF8574 I/O expander
//   (see board_io.h).
// - Waveshare ESP32-S3-Knob-Touch-LCD-1.8: dual-pulse knob (one low pulse per detent on a
//   clockwise line, GPIO8, and a counter-clockwise line, GPIO7; polled, see knob_decode.h) and
//   no push button (confirmed by community pin maps: GPIO0 is the audio DAC enable). So
//   knobTakePress()/knobButtonIsDown()/knobFactoryResetHeld() are no-ops on this board;
//   every action reachable by a knob press is still reachable by touch (ui_screens.cpp),
//   except factory reset, which currently has no non-button fallback -- see
//   docs/specs/evcc-knob-remote.md Phase 7 risk notes.
#pragma once

#include <cstdint>

// Whether the knob can be pressed (the 2.1"). Without (the 1.8"), touch stands in for every
// press, and the mode picker takes the chosen mode when it closes after its idle timeout.
#if defined(BOARD_ELECROW_2P1)
constexpr bool KNOB_HAS_PRESS = true;
#else
constexpr bool KNOB_HAS_PRESS = false;
#endif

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
