// Backlight fades for wake and sleep. Pure, Arduino-free logic (native-tested); main.cpp drives it
// from loop() and the board drivers turn its level into PWM.
#pragma once

#include <cstdint>

constexpr uint32_t BACKLIGHT_FADE_IN_MS = 250;    // wake: quick, so it still feels immediate
constexpr uint32_t BACKLIGHT_FADE_OUT_MS = 1000;  // sleep: calm

// 12-bit PWM duty (0..4095) for a brightness in permille (0..1000), on a gamma 2.2 curve so equal
// steps look equally bright. 0 is fully off; any level above 0 gives at least duty 1.
uint16_t backlightDuty(uint16_t permille);

// A linear ramp in perceived brightness (permille) over time. millis() wraparound is safe.
struct BacklightFade {
  uint16_t from = 1000, to = 1000;
  uint32_t startMs = 0, durationMs = 0;

  void start(uint16_t fromPermille, uint16_t toPermille, uint32_t forMs, uint32_t nowMs) {
    from = fromPermille;
    to = toPermille;
    startMs = nowMs;
    durationMs = forMs;
  }
  bool done(uint32_t nowMs) const { return durationMs == 0 || nowMs - startMs >= durationMs; }
  uint16_t level(uint32_t nowMs) const {
    if (done(nowMs)) return to;
    int32_t span = (int32_t)to - (int32_t)from;
    return (uint16_t)((int32_t)from + span * (int32_t)(nowMs - startMs) / (int32_t)durationMs);
  }
};
