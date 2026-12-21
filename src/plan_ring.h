// The Plan page's 24 h clock ring, as andig/evcc-knob drawPlan(): one segment per hour of the
// day, midnight on top. Pure, so it runs under the native tests.
#pragma once

#include <cstdint>
#include <ctime>

constexpr int PLAN_FORECAST_HOURS = 24;

// One hour of evcc's grid price forecast: its start (epoch seconds, on the hour) and the
// average price of its slots.
struct PlanHour {
  uint32_t start;
  float price;
};

enum PlanColor : uint8_t {
  PLAN_NONE,     // no forecast for this hour: not drawn
  PLAN_SEG,      // forecast, not among the cheap hours
  PLAN_CHEAP,    // cheapest third of the price range (all hours when the price is flat)
  PLAN_PLANNED,  // evcc plans to charge in this hour
};

// Colour per local hour of the day (out[0] = midnight). An hour is planned when it overlaps
// evcc's projected plan window [from, to) (0 = no plan).
inline void planRingColors(const PlanHour *hours, int n, uint32_t from, uint32_t to,
                           PlanColor out[24]) {
  for (int h = 0; h < 24; h++) out[h] = PLAN_NONE;
  if (n <= 0) return;
  float lo = hours[0].price, hi = hours[0].price;
  for (int i = 1; i < n; i++) {
    if (hours[i].price < lo) lo = hours[i].price;
    if (hours[i].price > hi) hi = hours[i].price;
  }
  for (int i = 0; i < n; i++) {
    time_t t = hours[i].start;
    struct tm local;
    if (!localtime_r(&t, &local)) continue;
    bool planned = from && to && hours[i].start + 3600 > from && hours[i].start < to;
    out[local.tm_hour] = planned                                 ? PLAN_PLANNED
                         : hours[i].price <= lo + (hi - lo) / 3 ? PLAN_CHEAP
                                                                 : PLAN_SEG;
  }
}
