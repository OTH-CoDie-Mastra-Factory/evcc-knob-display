// Mode and limit changes made on the device, held on the display until evcc reports them (issue
// #45). evcc's data can lag behind a write by a poll or more; without this the display would jump
// back to the old value for a moment. Pure, Arduino-free logic (native-tested).
#pragma once

#include <cstdint>

#include "evcc_state.h"

// Longest a written value is held when evcc never reports it (evcc's default loadpoint interval
// is 30 s).
constexpr uint32_t HELD_WRITE_MS = 30000;

struct HeldWrites {
  int mode = -1;  // -1 = nothing held
  uint32_t modeAt = 0;
  int limit = -1;
  bool limitSoc = true;  // limit is a SoC percent (true) or kWh (false)
  uint32_t limitAt = 0;
  int loadpoint = 0;  // the loadpoint the held values belong to

  void holdMode(int value, int lp, uint32_t now);
  void holdLimit(int value, bool soc, int lp, uint32_t now);
  void dropMode() { mode = -1; }
  void dropLimit() { limit = -1; }
  void dropAll() { mode = limit = -1; }

  // A fresh poll: a held value evcc now reports is settled, an expired one dropped, and all of
  // them dropped when the poll is for another loadpoint.
  void settle(const EvccState &polled, uint32_t now);

  // Puts the held values over the polled state for the display.
  void apply(EvccState &s, uint32_t now) const;
};
