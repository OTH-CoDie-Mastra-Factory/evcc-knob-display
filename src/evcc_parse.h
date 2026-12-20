// Pure parsing of evcc's /api/state response and mode-request formatting.
// No HTTPClient/WiFi dependency, so this builds and runs under the native test target.
#pragma once

#include <ArduinoJson.h>

#include <string>

#include "config.h"
#include "evcc_state.h"

// Parses a filtered /api/state JsonDocument (as produced by evcc_client.cpp) into an EvccState.
// Handles legacy "result"-wrapped bodies and the top-level batterySoc/batteryPower fallback.
EvccState parseEvccState(const JsonDocument &doc, const Config &cfg);

// Resolves an evcc mode name (loadpoint["mode"]) to a Mode index, or -1 if unknown.
// Legacy "pv"/"minpv" both resolve to MODE_SMART.
int modeIndex(const char *apiName, const Config &cfg);

// Builds the "/api/loadpoints/<n>/mode/<name>" path used to POST a mode change.
std::string modeRequestPath(const Config &cfg, int mode);

// Builds the "/api/loadpoints/<n>/limitsoc/<value>" (socKnown) or ".../limitenergy/<value>"
// (vehicle reports kWh only) path used to POST a SoC/energy limit change.
std::string limitRequestPath(const Config &cfg, int value, bool socKnown);
