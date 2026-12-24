// LAN-only HTTP server for waking the display and editing the wake-hold duration.
// Arduino-only (WebServer), not part of the native test build -- the parsing/persistence
// logic it calls (parseWakeMinutes, wakeHoldMs, settingsStoreSave) lives in
// config.cpp/mode_fsm.cpp/settings_codec.cpp and is tested there.
#pragma once

#include "config.h"

// Starts the WebServer on port 80. cfg must already be loaded (settingsStoreBoot) before
// calling this. Call once from setup().
void webServerBegin(Config &cfg);

// Services pending HTTP requests (and, while in setup mode, pending DNS requests for the
// captive portal). Call once per loop() iteration.
void webServerHandle();

// Returns true once if GET/POST /wake was hit since the last call, and clears the latch.
bool webServerTakeWake();
// True once after a GET/POST /sleep: turn the display off now.
bool webServerTakeSleep();

// True once after the settings page's "Check for updates now" (POST /update).
bool webServerTakeUpdateCheck();

// Switches the server between normal operation (settings page at "/") and setup mode
// (captive-portal setup page at "/", DNS redirect for captive-portal probes). Call after
// webServerBegin(). Safe to call repeatedly with the same value.
void webServerSetSetupMode(bool active);

// Returns true once if the setup form was submitted and validated successfully since the
// last call (settings already saved to cfg/storage by the handler), and clears the latch.
bool webServerTakeSetupSaved();

// True while the setup page's connection test runs: it joins the entered WiFi, which must not
// count as "the stored WiFi is back" (main.cpp closes setup mode on that).
bool webServerSetupTestRunning();
