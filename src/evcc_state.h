// Last-known evcc state, as consumed by the UI and the mode-select state machine.
#pragma once

#include <cmath>
#include <cstdint>
#include <string>

struct EvccState {
  bool valid = false;               // last poll succeeded
  float pvW = NAN;
  float chargeW = NAN;
  float battSoc = NAN;
  float battW = NAN;                // evcc: positive = discharging, negative = charging
  float carSoc = NAN;
  bool charging = false;
  bool connected = false;
  int phases = 0;
  int mode = -1;                    // Mode index or -1 = unknown
  std::string error;                // last error message, empty if ok
  uint32_t updatedAt = 0;
};
