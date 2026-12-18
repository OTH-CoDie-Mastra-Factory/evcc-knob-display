#include "knob.h"

#include <Arduino.h>

namespace {

constexpr uint8_t PIN_ENC_A = 45;
constexpr uint8_t PIN_ENC_B = 42;
constexpr uint8_t PIN_BUTTON = 41;

// One detent on this encoder produces two valid quadrature transitions.
constexpr int TRANSITIONS_PER_STEP = 2;
constexpr uint32_t BUTTON_GUARD_MS = 150;

// Quadrature state-transition table, indexed by (previous AB << 2 | current AB).
// Non-zero entries are the valid single-step transitions; everything else is noise/bounce.
const int8_t TABLE[16] = {
    0, -1, 1, 0,   //
    1, 0,  0, -1,  //
    -1, 0, 0, 1,   //
    0, 1,  -1, 0,  //
};

volatile uint8_t prevState = 0;
volatile int32_t rawTransitions = 0;
volatile bool buttonLatched = false;
volatile uint32_t lastPressMs = 0;

void IRAM_ATTR encoderIsr() {
  uint8_t state = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  uint8_t index = (prevState << 2) | state;
  rawTransitions += TABLE[index];
  prevState = state;
}

void IRAM_ATTR buttonIsr() {
  uint32_t now = millis();
  if (now - lastPressMs > BUTTON_GUARD_MS) {
    buttonLatched = true;
    lastPressMs = now;
  }
}

}  // namespace

bool knobFactoryResetHeld(uint32_t holdMs) {
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  if (digitalRead(PIN_BUTTON) != LOW) return false;

  uint32_t start = millis();
  while (millis() - start < holdMs) {
    if (digitalRead(PIN_BUTTON) != LOW) return false;
    delay(10);
  }
  return true;
}

void knobBegin() {
  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  prevState = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);

  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), encoderIsr, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), encoderIsr, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_BUTTON), buttonIsr, FALLING);
}

int knobTakeSteps() {
  noInterrupts();
  int32_t transitions = rawTransitions;
  rawTransitions = 0;
  interrupts();
  return (int)(transitions / TRANSITIONS_PER_STEP);
}

bool knobTakePress() {
  noInterrupts();
  bool pressed = buttonLatched;
  buttonLatched = false;
  interrupts();
  return pressed;
}

bool knobButtonIsDown() {
  return digitalRead(PIN_BUTTON) == LOW;
}
