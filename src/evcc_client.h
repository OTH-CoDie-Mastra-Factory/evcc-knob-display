// Talks to evcc's REST API in its own FreeRTOS task. Arduino-only (HTTPClient/WiFi), not
// part of the native test build -- evcc_parse.cpp carries the testable parsing logic.
#pragma once

#include <cstdint>

#include "config.h"
#include "evcc_state.h"
#include "setup_mode.h"

void evccClientBegin(const Config &cfg);

// Thread-safe snapshot of the last poll result.
EvccState evccClientGet();

// Bumped every time a new EvccState is published; cheap way to detect updates without
// comparing structs.
uint32_t evccClientVersion();

// Queues a POST /api/loadpoints/<n>/mode/<name> for the background task to send on its
// next iteration (it re-polls immediately afterwards).
void evccClientSetMode(int mode);

// Queues a POST /api/loadpoints/<n>/limitsoc|limitenergy/<value> for the background task
// to send on its next iteration (it re-polls immediately afterwards).
void evccClientSetLimit(int value, bool socKnown);

// Switches the polled/controlled loadpoint (1-based) without a restart.
void evccClientSetLoadpoint(int loadpoint);

// For the setup page's connection test: checks evcc at cfg.evccUrl (reachable, is evcc, has
// cfg.loadpoint, password or token accepted) without touching the running client. Blocking
// (a few seconds at most); call from its own task. WiFi must already be connected.
void evccProbe(const Config &cfg, EvccProbe &out);
