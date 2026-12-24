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
    error = "Bitte den WLAN-Namen eingeben";
    return false;
  }

  std::string evccUrl = normalizeBaseUrl(in.evccUrl);
  if (evccUrl.empty()) {
    error = "Bitte die evcc-Adresse eingeben";
    return false;
  }

  uint8_t loadpoint = 0;
  if (!parseLoadpointField(in.loadpoint, loadpoint)) {
    error = "Der Ladepunkt muss eine Zahl von 1 bis 255 sein";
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

std::string setupTestMessage(const Config &cfg, const SetupTestResult &r, bool &ok) {
  ok = false;
  const std::string ssid = "„" + cfg.wifiSsid + "“";
  if (!r.wifiConnected) {
    switch (r.wifiReason) {
      case 201:  // NO_AP_FOUND
      case 210:  // NO_AP_FOUND_W_COMPATIBLE_SECURITY
      case 211:  // NO_AP_FOUND_IN_AUTHMODE_THRESHOLD
      case 212:  // NO_AP_FOUND_IN_RSSI_THRESHOLD
        return "WLAN " + ssid + " nicht gefunden. Bitte den Namen prüfen – das Gerät kann nur "
               "2,4-GHz-WLAN.";
      case 2:    // AUTH_EXPIRE
      case 15:   // 4WAY_HANDSHAKE_TIMEOUT
      case 202:  // AUTH_FAIL
      case 204:  // HANDSHAKE_TIMEOUT
        return "WLAN-Passwort für " + ssid + " falsch.";
      default:
        break;
    }
    std::string msg = "Keine Verbindung zum WLAN " + ssid;
    if (r.wifiReason) msg += " (Grund " + std::to_string(r.wifiReason) + ")";
    return msg + ".";
  }

  const EvccProbe &e = r.evcc;
  const std::string url = cfg.evccUrl;
  if (e.httpCode < 0 || e.httpCode == 0)
    return "WLAN ok, aber evcc ist unter " + url + " nicht erreichbar. Bitte Adresse und Port "
           "prüfen.";
  if (e.httpCode != 200)
    return "WLAN ok, aber " + url + " antwortet mit HTTP " + std::to_string(e.httpCode) + ".";
  if (!e.isEvcc) return "WLAN ok, aber unter " + url + " antwortet kein evcc.";
  if (cfg.loadpoint > e.loadpoints) {
    if (e.loadpoints == 0) return "evcc erreicht, hat aber keinen Ladepunkt.";
    return "Ladepunkt " + std::to_string(cfg.loadpoint) + " gibt es nicht – evcc hat " +
           (e.loadpoints == 1 ? std::string("nur einen") : std::to_string(e.loadpoints)) + ".";
  }
  if (e.auth == EvccAuthCheck::WRONG)
    return cfg.evccToken.empty() ? "evcc erreicht, aber das evcc-Passwort ist falsch."
                                 : "evcc erreicht, aber das API-Token gilt nicht.";

  ok = true;
  std::string msg = "Alles ok: WLAN verbunden, evcc erreicht, Ladepunkt " +
                    std::to_string(cfg.loadpoint);
  if (!e.title.empty()) msg += " „" + e.title + "“";
  msg += ".";
  if (e.auth == EvccAuthCheck::UNKNOWN) msg += " Passwort/Token ließ sich nicht prüfen.";
  return msg;
}
