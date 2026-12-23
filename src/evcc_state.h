// Last-known evcc state, as consumed by the UI and the mode-select state machine.
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "plan_ring.h"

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

  // Added for the Energy flow / Plan / SoC limit editor screens (evcc-knob-remote spec).
  bool socKnown = true;             // false: vehicle only reports energy added, not SoC %
  int limitPct = -1;                // -1 = unknown; current SoC limit, percent (evcc limitSoc)
  int limitKwh = -1;                // energy-based limit when !socKnown (evcc limitEnergy)
  int targetPct = -1;               // charge plan target, percent
  int targetKwh = -1;               // charge plan target, kWh, when !socKnown
  float homeW = NAN;                // house consumption power (evcc homePower)
  float gridW = NAN;                // grid import power, positive = import (evcc gridPower)
  std::string vehicleName;          // empty = "Auto" fallback per spec
  std::string lpTitle;              // loadpoint title, e.g. "Carport"
  std::vector<std::string> lpTitles; // titles of all loadpoints, for the loadpoint picker
  int loadpoint = 0;                // 1-based loadpoint this state describes
  std::string departure;            // "HH:MM" target finish time, empty = no plan
  std::string planWindow;           // "HH:MM-HH:MM" projected charge window, empty = none
  bool hasPlan = false;
  uint32_t planFrom = 0, planTo = 0;  // projected charge window, epoch seconds, 0 = none
  PlanHour planHours[PLAN_FORECAST_HOURS] = {};  // grid price per hour from now (separate fetch)
  int planHourCount = 0;
};
