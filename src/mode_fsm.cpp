#include "mode_fsm.h"

#include <cmath>

int nextMode(int from, int dir, const Config &cfg) {
  int m = from;
  for (int i = 0; i < MODE_COUNT; i++) {
    m = (m + dir + MODE_COUNT) % MODE_COUNT;
    if (cfg.modeEnabled[m]) return m;
  }
  return from;
}

bool pendingExpired(uint32_t pendingAt, uint32_t now, uint32_t timeoutMs) {
  return now - pendingAt > timeoutMs;
}

bool displayShouldSleep(uint32_t lastActivity, uint32_t now, uint16_t timeoutS) {
  return timeoutS > 0 && now - lastActivity > (uint32_t)timeoutS * 1000;
}

uint32_t wakeHoldMs(uint16_t wakeMinutes) { return (uint32_t)wakeMinutes * 60000; }

bool wakeHoldActive(uint32_t wakeAt, uint32_t now, uint32_t holdMs) {
  return now - wakeAt < holdMs;
}

int nextAnimStep(int step, int animSteps) { return (step + 1) % (animSteps + 3); }

bool isAnimationActive(const EvccState &s, const Config &cfg, float threshold) {
  return s.charging || (cfg.showHomeBatt && !std::isnan(s.battW) && std::fabs(s.battW) > threshold);
}
