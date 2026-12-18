// Arduino-only adapter wiring the portable settings_codec against ESP32 Preferences (NVS).
// Not part of the native test build -- see settings_codec.h for the tested logic.
#pragma once

#include "config.h"

// Loads settings at boot:
// - stored settings present and understood -> loaded into cfg, returns true.
// - nothing stored and secrets.h was compiled in -> imports from secrets.h, persists that
//   import, returns true.
// - nothing stored and no secrets.h -> leaves cfg alone, returns false ("Not configured").
// - stored settings are from a newer format version than this firmware understands ->
//   leaves cfg and storage alone, returns false ("Not configured", protects against
//   downgrades silently misreading newer data).
bool settingsStoreBoot(Config &cfg);

// Re-encodes and persists all of cfg. Call after any on-device settings change.
void settingsStoreSave(const Config &cfg);

// Erases all stored settings (factory reset). The next boot behaves like a fresh device.
void settingsStoreReset();
