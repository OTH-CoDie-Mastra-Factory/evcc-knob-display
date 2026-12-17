// Rotary encoder + push-button driver for the CrowPanel 1.28" knob
// (encoder A = GPIO45, B = GPIO42, switch = GPIO41). Arduino-only, interrupt-driven.
#pragma once

void knobBegin();

// Returns accumulated encoder detents since the last call (positive = clockwise) and
// resets the counter to zero.
int knobTakeSteps();

// Returns true once if the button was pressed (and released) since the last call.
bool knobTakePress();
