// Pure knob decoders, one per board, kept free of Arduino so they run in the native tests.
#pragma once

#include <cstdint>

// ELECROW 2.1": quadrature encoder, one detent per change of A (either edge). On both edges
// B differs from A when turned counter-clockwise (Elecrow's rule, RotaryScreen_2_1 encTaskSafe).
// Returns +1 (clockwise), -1 or 0 (A unchanged).
inline int quadratureStep(int prevA, int a, int b) {
  if (a == prevA) return 0;
  return b != a ? -1 : 1;
}

// Waveshare 1.8": not quadrature. Each detent pulls one line low for 15-30 ms: GPIO8 clockwise,
// GPIO7 counter-clockwise. The edges ring and both lines sometimes dip together, so edge counting
// loses or cancels detents (measured by xon94010/WiimKnob and teetotum-rs). Sampled every 1 ms:
// a level counts once it held for STABLE samples; a detent is counted the first time the settled
// state has exactly one line low after idle (both high); both-low is ignored; the next detent
// needs a return to idle.
struct PulseKnob {
  static constexpr uint8_t IDLE = 0b11, CW = 0b01, CCW = 0b10;  // bit 1 = CW line, bit 0 = CCW
  static constexpr int STABLE = 2;
  uint8_t candidate = IDLE;
  int count = STABLE;
  bool armed = true;

  // Line levels, true = high (idle). Returns +1 (clockwise), -1 or 0.
  int sample(bool cwHigh, bool ccwHigh) {
    uint8_t now = (uint8_t)((cwHigh ? 0b10 : 0) | (ccwHigh ? 0b01 : 0));
    if (now != candidate) {
      candidate = now;
      count = 1;
      return 0;
    }
    if (count >= STABLE || ++count < STABLE) return 0;
    if (candidate == IDLE) {
      armed = true;
      return 0;
    }
    if (candidate == 0 || !armed) return 0;
    armed = false;
    return candidate == CW ? 1 : -1;
  }
};
