// LAN-only HTTP server for waking the display and editing the wake-hold duration.
// Arduino-only (WebServer), not part of the native test build -- the parsing/persistence
// logic it calls (parseWakeMinutes, wakeHoldMs, settingsStoreSave) lives in
// config.cpp/mode_fsm.cpp/settings_codec.cpp and is tested there.
#pragma once

#include "config.h"

// Starts the WebServer on port 80. cfg must already be loaded (settingsStoreBoot) before
// calling this. Call once from setup().
void webServerBegin(Config &cfg);

// Services pending HTTP requests. Call once per loop() iteration.
void webServerHandle();

// Returns true once if GET/POST /wake was hit since the last call, and clears the latch.
bool webServerTakeWake();
