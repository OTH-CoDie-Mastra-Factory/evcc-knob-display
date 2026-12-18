// Setup-mode decision logic and setup-form validation. Pure, Arduino-free functions so
// they run unchanged under the native test target (see mode_fsm.h / settings_codec.h for
// the same split).
#pragma once

#include <cstdint>
#include <string>

#include "config.h"

// "evcc-knob-" + the last 2 bytes of the MAC as 4 lowercase hex digits, e.g. "evcc-knob-cdef".
std::string setupApSsid(const uint8_t mac[6]);

// Parses the setup/settings form's loadpoint field: digits-only, range 1..255 (matches
// Config::loadpoint's uint8_t). Leaves out unchanged and returns false on anything else.
bool parseLoadpointField(const std::string &s, uint8_t &out);

// Raw fields posted by the setup page. Empty wifiPass/evccPass/evccToken mean "leave the
// stored value unchanged" (Config fields never round-trip to the page).
struct SetupFormInput {
  std::string ssid;
  std::string wifiPass;
  std::string evccUrl;
  std::string loadpoint;
  std::string evccPass;
  std::string evccToken;
};

// Validates and merges `in` onto a copy of `existing`. On success, returns true and sets
// `out` to the merged Config. On failure, returns false, sets `error`, and leaves `out`
// unchanged. Rules: ssid and evccUrl are required (evccUrl is normalized with
// normalizeBaseUrl); loadpoint must parse via parseLoadpointField; wifiPass/evccPass/
// evccToken keep the existing value when left empty, independently of each other.
bool validateSetupForm(const Config &existing, const SetupFormInput &in, Config &out,
                        std::string &error);

// True when the device should enter setup mode: nothing is stored yet, or WiFi has failed
// to connect for longer than timeoutMs (default: 3 minutes).
bool shouldEnterSetupMode(bool hasStoredSettings, bool wifiConnected,
                          uint32_t msSinceWifiAttemptStarted, uint32_t timeoutMs = 180000);

// True once the knob button has been held at least thresholdMs (default: 5s).
bool buttonHeldLongEnough(uint32_t heldMs, uint32_t thresholdMs = 5000);

// True when setup mode should auto-close after being idle: only applies when it was opened
// by the button or a WiFi timeout, not when it was opened because nothing is stored yet
// (that case stays open indefinitely, see the issue's Rule 5).
bool setupModeShouldExit(bool openedBecauseUnconfigured, uint32_t msSinceEntered,
                          uint32_t idleTimeoutMs = 600000);
