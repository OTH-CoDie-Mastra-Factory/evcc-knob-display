// See knob.h for the per-board electrical differences this file switches on.
#include "knob.h"

#include <Arduino.h>

#if defined(BOARD_ELECROW_2P1)
#include "board_io.h"
#endif

namespace {

#if defined(BOARD_ELECROW_2P1)
constexpr uint8_t PIN_ENC_A = 4;
constexpr uint8_t PIN_ENC_B = 42;
#elif defined(BOARD_ESP32S3_1P8)
constexpr uint8_t PIN_ENC_CW = 8;
constexpr uint8_t PIN_ENC_CCW = 7;
#endif

constexpr uint32_t BUTTON_GUARD_MS = 150;

volatile int32_t rawSteps = 0;
volatile bool buttonLatched = false;
volatile uint32_t lastEdgeMs = 0;
volatile uint32_t pressStartMs = 0;
volatile uint32_t lastPressDurationMs = 0;

#if defined(BOARD_ELECROW_2P1)
// One detent on this encoder produces two valid quadrature transitions.
constexpr int TRANSITIONS_PER_STEP = 2;

// Quadrature state-transition table, indexed by (previous AB << 2 | current AB).
// Non-zero entries are the valid single-step transitions; everything else is noise/bounce.
const int8_t TABLE[16] = {
    0, -1, 1, 0,   //
    1, 0,  0, -1,  //
    -1, 0, 0, 1,   //
    0, 1,  -1, 0,  //
};

volatile uint8_t prevState = 0;

void IRAM_ATTR encoderIsr() {
  uint8_t state = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  uint8_t index = (prevState << 2) | state;
  rawSteps += TABLE[index] != 0 ? TABLE[index] : 0;
  prevState = state;
}
#elif defined(BOARD_ESP32S3_1P8)
void IRAM_ATTR cwIsr() { rawSteps += 1; }
void IRAM_ATTR ccwIsr() { rawSteps -= 1; }
#endif

#if defined(BOARD_ELECROW_2P1)
// Fires on both press and release (CHANGE); latches a completed press (with its
// duration) on release, matching the "pressed and released" contract of knobTakePress().
// The button sits on the panel's PCF8574 expander, so this is polled from loop() via
// knobPollButton(), not an interrupt -- the expander has no usable interrupt line wired
// for it on this board.
void pollButton() {
  uint32_t now = millis();
  bool down = boardIoButtonIsDown();
  static bool wasDown = false;
  if (down == wasDown) return;
  if (now - lastEdgeMs <= BUTTON_GUARD_MS) return;
  lastEdgeMs = now;
  wasDown = down;
  if (down) {
    pressStartMs = now;
  } else {
    lastPressDurationMs = now - pressStartMs;
    buttonLatched = true;
  }
}
#endif

}  // namespace

bool knobFactoryResetHeld(uint32_t holdMs) {
#if defined(BOARD_ELECROW_2P1)
  if (!boardIoButtonIsDown()) return false;
  uint32_t start = millis();
  while (millis() - start < holdMs) {
    if (!boardIoButtonIsDown()) return false;
    delay(10);
  }
  return true;
#else
  (void)holdMs;
  return false;
#endif
}

void knobBegin() {
#if defined(BOARD_ELECROW_2P1)
  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  prevState = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), encoderIsr, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), encoderIsr, CHANGE);
#elif defined(BOARD_ESP32S3_1P8)
  pinMode(PIN_ENC_CW, INPUT_PULLUP);
  pinMode(PIN_ENC_CCW, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_CW), cwIsr, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_CCW), ccwIsr, FALLING);
#endif
}

int knobTakeSteps() {
#if defined(BOARD_ELECROW_2P1)
  noInterrupts();
  int32_t transitions = rawSteps;
  rawSteps = 0;
  interrupts();
  return (int)(transitions / TRANSITIONS_PER_STEP);
#else
  noInterrupts();
  int32_t steps = rawSteps;
  rawSteps = 0;
  interrupts();
  return (int)steps;
#endif
}

bool knobTakePress() {
#if defined(BOARD_ELECROW_2P1)
  pollButton();
  noInterrupts();
  bool pressed = buttonLatched;
  buttonLatched = false;
  interrupts();
  return pressed;
#else
  return false;
#endif
}

uint32_t knobTakePressDurationMs() { return lastPressDurationMs; }

bool knobButtonIsDown() {
#if defined(BOARD_ELECROW_2P1)
  return boardIoButtonIsDown();
#else
  return false;
#endif
}
