#include "held_writes.h"

namespace {
bool expired(uint32_t at, uint32_t now) { return now - at >= HELD_WRITE_MS; }
}  // namespace

void HeldWrites::holdMode(int value, int lp, uint32_t now) {
  if (lp != loadpoint) dropAll();
  loadpoint = lp;
  mode = value;
  modeAt = now;
}

void HeldWrites::holdLimit(int value, bool soc, int lp, uint32_t now) {
  if (lp != loadpoint) dropAll();
  loadpoint = lp;
  limit = value;
  limitSoc = soc;
  limitAt = now;
}

void HeldWrites::settle(const EvccState &polled, uint32_t now) {
  if (!polled.valid) return;
  if (polled.loadpoint != loadpoint) {
    dropAll();
    return;
  }
  if (mode >= 0 && (polled.mode == mode || expired(modeAt, now))) dropMode();
  if (limit >= 0) {
    int reported = limitSoc ? polled.limitPct : polled.limitKwh;
    if (reported == limit || polled.socKnown != limitSoc || expired(limitAt, now)) dropLimit();
  }
}

void HeldWrites::apply(EvccState &s, uint32_t now) const {
  if (!s.valid || s.loadpoint != loadpoint) return;
  if (mode >= 0 && !expired(modeAt, now)) s.mode = mode;
  if (limit >= 0 && !expired(limitAt, now) && s.socKnown == limitSoc)
    (limitSoc ? s.limitPct : s.limitKwh) = limit;
}
