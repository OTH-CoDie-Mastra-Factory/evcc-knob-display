// See knob.h for the per-board electrical differences this file switches on.
#include "knob.h"

#include <Arduino.h>

#include "knob_decode.h"

#if defined(BOARD_ELECROW_2P1)
#include "board_io.h"
#endif

namespace {

#if defined(BOARD_ELECROW_2P1)
// Pins and decoding as in Elecrow's RotaryScreen_2_1 example (encTaskSafe).
constexpr uint8_t PIN_ENC_A = 42;
constexpr uint8_t PIN_ENC_B = 4;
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

void addStep(int step) {
  if (step == 0) return;
  noInterrupts();
  rawSteps += step;
  interrupts();
  Serial.printf("knob: step %+d\n", step);
}

#if defined(BOARD_ELECROW_2P1)
// Polled every 2 ms; one step per click: every change of A (see quadratureStep).
void encoderTask(void *) {
  int prevA = digitalRead(PIN_ENC_A);
  for (;;) {
    int a = digitalRead(PIN_ENC_A);
    addStep(quadratureStep(prevA, a, digitalRead(PIN_ENC_B)));
    prevA = a;
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}
#elif defined(BOARD_ESP32S3_1P8)
// Polled every 1 ms; one step per detent pulse (see PulseKnob).
void encoderTask(void *) {
  PulseKnob knob;
  for (;;) {
    addStep(knob.sample(digitalRead(PIN_ENC_CW), digitalRead(PIN_ENC_CCW)));
    vTaskDelay(pdMS_TO_TICKS(1));
  }
}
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
  pinMode(PIN_ENC_A, INPUT);
  pinMode(PIN_ENC_B, INPUT);
  xTaskCreatePinnedToCore(encoderTask, "knob", 3072, nullptr, 1, nullptr, 0);
#elif defined(BOARD_ESP32S3_1P8)
  pinMode(PIN_ENC_CW, INPUT);
  pinMode(PIN_ENC_CCW, INPUT);
  xTaskCreatePinnedToCore(encoderTask, "knob", 3072, nullptr, 1, nullptr, 0);
#endif
}

int knobTakeSteps() {
  noInterrupts();
  int32_t steps = rawSteps;
  rawSteps = 0;
  interrupts();
  return (int)steps;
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
