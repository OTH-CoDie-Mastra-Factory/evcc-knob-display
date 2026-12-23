// Rate limit for haptic ticks, pure so it runs under the native tests: fast knob turns must not
// run the vibration motor continuously. Clicks and bumps (forced) always play.
#pragma once

#include <cstdint>

struct HapticGate {
  uint32_t lastAt = 0;
  bool played = false;

  // True if an effect may start at now (ms); forced effects always may.
  bool allow(uint32_t now, uint32_t minGapMs, bool forced) {
    if (!forced && played && now - lastAt < minGapMs) return false;
    played = true;
    lastAt = now;
    return true;
  }
};
