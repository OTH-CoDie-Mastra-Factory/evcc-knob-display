#include "backlight_fade.h"

#include <cmath>

uint16_t backlightDuty(uint16_t permille) {
  if (permille == 0) return 0;
  if (permille >= 1000) return 4095;
  uint16_t duty = (uint16_t)lroundf(powf(permille / 1000.0f, 2.2f) * 4095.0f);
  return duty == 0 ? 1 : duty;
}
