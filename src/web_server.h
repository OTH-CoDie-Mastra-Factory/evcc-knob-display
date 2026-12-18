// LAN-only HTTP server for waking the display and editing the wake-hold duration.
// Arduino-only (WebServer/Preferences), not part of the native test build -- the
// parsing/persistence-adjacent logic it calls (parseWakeMinutes, wakeHoldMs) lives in
// config.cpp/mode_fsm.cpp and is tested there.
#pragma once

#include "config.h"

// Starts the WebServer on port 80 and loads any persisted wakeMinutes override from NVS
// into cfg.wakeMinutes. Call once from setup(), after cfg is populated.
void webServerBegin(Config &cfg);

// Services pending HTTP requests. Call once per loop() iteration.
void webServerHandle();

// Returns true once if GET/POST /wake was hit since the last call, and clears the latch.
bool webServerTakeWake();
