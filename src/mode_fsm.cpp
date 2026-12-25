#include "mode_fsm.h"

#include <algorithm>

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

bool sweepWanted(const EvccState &s) {
  if (!s.connected || !s.charging) return false;
  return std::isnan(s.chargeW) || std::fabs(s.chargeW) >= 50.0f;
}

Screen homeScreenFor(bool pressed, uint32_t pressDurationMs) {
  if (!pressed) return SCREEN_MODE;
  return pressDurationMs >= 1000 ? SCREEN_LOADPOINT : SCREEN_LIMIT;
}

Screen pageAfterSwipe(Screen current, int dir) {
  const Screen pages[] = {SCREEN_HOME, SCREEN_ENERGY, SCREEN_PLAN};
  for (int i = 0; i < 3; i++)
    if (pages[i] == current) return pages[std::min(std::max(i + (dir > 0 ? 1 : -1), 0), 2)];
  return current;
}

Screen pageForCar(bool connected) { return connected ? SCREEN_HOME : SCREEN_ENERGY; }

Screen pageAfterCarChange(Screen current, bool wasConnected, bool connected) {
  if (connected && !wasConnected && current == SCREEN_ENERGY) return SCREEN_HOME;
  if (!connected && wasConnected && current == SCREEN_HOME) return SCREEN_ENERGY;
  return current;
}

int nextLimitValue(int from, int dir, bool socKnown) {
  int maxValue = socKnown ? 100 : 60;
  int next = from + dir * 5;
  if (next < 0) return 0;
  if (next > maxValue) return maxValue;
  return next;
}
