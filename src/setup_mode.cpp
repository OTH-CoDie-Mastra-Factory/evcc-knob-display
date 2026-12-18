#include "setup_mode.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace {
bool isAllDigits(const std::string &s) {
  if (s.empty()) return false;
  for (char c : s) {
    if (!std::isdigit(static_cast<unsigned char>(c))) return false;
  }
  return true;
}
}  // namespace

std::string setupApSsid(const uint8_t mac[6]) {
  char suffix[5];
  std::snprintf(suffix, sizeof(suffix), "%02x%02x", mac[4], mac[5]);
  return std::string("evcc-knob-") + suffix;
}

bool parseLoadpointField(const std::string &s, uint8_t &out) {
  if (!isAllDigits(s)) return false;
  long value = std::strtol(s.c_str(), nullptr, 10);
  if (value < 1 || value > 255) return false;
  out = static_cast<uint8_t>(value);
  return true;
}

bool validateSetupForm(const Config &existing, const SetupFormInput &in, Config &out,
                        std::string &error) {
  if (in.ssid.empty()) {
    error = "WiFi network name is required";
    return false;
  }

  std::string evccUrl = normalizeBaseUrl(in.evccUrl);
  if (evccUrl.empty()) {
    error = "evcc URL is required";
    return false;
  }

  uint8_t loadpoint = 0;
  if (!parseLoadpointField(in.loadpoint, loadpoint)) {
    error = "Loadpoint must be a number from 1 to 255";
    return false;
  }

  Config merged = existing;
  merged.wifiSsid = in.ssid;
  if (!in.wifiPass.empty()) merged.wifiPass = in.wifiPass;
  merged.evccUrl = evccUrl;
  merged.loadpoint = loadpoint;
  if (!in.evccPass.empty()) merged.evccPass = in.evccPass;
  if (!in.evccToken.empty()) merged.evccToken = in.evccToken;

  out = merged;
  return true;
}

bool shouldEnterSetupMode(bool hasStoredSettings, bool wifiConnected,
                          uint32_t msSinceWifiAttemptStarted, uint32_t timeoutMs) {
  if (!hasStoredSettings) return true;
  return !wifiConnected && msSinceWifiAttemptStarted > timeoutMs;
}

bool buttonHeldLongEnough(uint32_t heldMs, uint32_t thresholdMs) {
  return heldMs >= thresholdMs;
}

bool setupModeShouldExit(bool openedBecauseUnconfigured, uint32_t msSinceEntered,
                          uint32_t idleTimeoutMs) {
  if (openedBecauseUnconfigured) return false;
  return msSinceEntered > idleTimeoutMs;
}
