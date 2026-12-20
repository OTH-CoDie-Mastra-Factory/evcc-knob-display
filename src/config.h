// Settings model shared by the portable domain code and the real firmware.
#pragma once

#include <cstdint>
#include <string>

// Index into the evcc mode names. The knob cycles through the enabled ones.
enum Mode : uint8_t { MODE_OFF = 0, MODE_SMART, MODE_NOW, MODE_COUNT };

struct Config {
  std::string wifiSsid;
  std::string wifiPass;
  std::string hostname = "elecrow-knob";
  std::string evccUrl = "http://evcc.local:7070";
  uint8_t loadpoint = 1;             // evcc loadpoint number, 1-based
  std::string evccPass;              // evcc admin password, only needed if evcc requires login
  std::string evccToken;             // alternatively an evcc API key (Bearer), takes precedence
  uint16_t pollMs = 2000;
  uint16_t timeoutS = 120;           // display timeout, 0 = never off
  uint16_t wakeMinutes = 10;         // minutes the display stays on after an explicit
                                     // wake (HTTP /wake or knob input while asleep)
  float maxKw = 22.0f;               // full scale of the charge ring
  bool modeEnabled[MODE_COUNT] = {true, true, true};
  std::string label[MODE_COUNT] = {"Aus", "Smart", "Schnell"};
  // evcc mode names; current evcc: off / smart / now (older versions: off / pv / now, plus minpv)
  std::string modeApi[MODE_COUNT] = {"off", "smart", "now"};
  bool showHomeBatt = true;          // false = no home battery on the display
  uint8_t brightness = 100;          // %
  uint8_t rotation = 0;              // screen rotation in 90 deg steps clockwise (0..3)
};

// Trims whitespace, strips a #... fragment and trailing '/', and prefixes "http://" when the
// URL has no scheme.
std::string normalizeBaseUrl(std::string url);

// Bounds check used before indexing evcc's loadpoints array.
bool isValidLoadpoint(const Config &cfg, int lpCount);

// Parses the /settings web form's wakeMinutes field: digits-only, range 1..1440
// (1 minute .. 24h). Leaves outMinutes unchanged and returns false on anything else
// (empty, non-numeric, or out of range).
bool parseWakeMinutes(const std::string &s, uint16_t &outMinutes);

#if defined(ARDUINO) && __has_include("secrets.h")
#define HAS_SECRETS_H
// Builds a Config from the WIFI_SSID / WIFI_PASS / EVCC_URL / ... #defines in secrets.h.
// Not available under the native test build, or an Arduino build with no secrets.h: in
// both cases tests/the settings store build Config values without it.
Config configFromSecrets();
#endif
