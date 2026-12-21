#include "settings_codec.h"

namespace {

// Key names, kept inside the .cpp (never exposed via the header) and all within NVS's
// 15-character key limit.
constexpr char K_VERSION[] = "ver";
constexpr char K_SSID[] = "ssid";
constexpr char K_PASS[] = "pass";
constexpr char K_HOST[] = "host";
constexpr char K_URL[] = "url";
constexpr char K_LOADPOINT[] = "lp";
constexpr char K_EVCC_PASS[] = "epass";
constexpr char K_EVCC_TOKEN[] = "etok";
constexpr char K_POLL_MS[] = "poll";
constexpr char K_TIMEOUT_S[] = "to";
constexpr char K_WAKE_MIN[] = "wake";
constexpr char K_MAX_KW[] = "maxkw";
constexpr char K_SHOW_HOME_BATT[] = "shb";
constexpr char K_BRIGHTNESS[] = "bri";
constexpr char K_ROTATION[] = "rot";
constexpr char K_MODE_ENABLED[MODE_COUNT][6] = {"men0", "men1", "men2"};
constexpr char K_LABEL[MODE_COUNT][6] = {"lbl0", "lbl1", "lbl2"};
constexpr char K_MODE_API[MODE_COUNT][6] = {"api0", "api1", "api2"};

}  // namespace

void encodeConfig(const Config &cfg, SettingsKV &kv) {
  kv.putString(K_SSID, cfg.wifiSsid);
  kv.putString(K_PASS, cfg.wifiPass);
  kv.putString(K_HOST, cfg.hostname);
  kv.putString(K_URL, cfg.evccUrl);
  kv.putUInt(K_LOADPOINT, cfg.loadpoint);
  kv.putString(K_EVCC_PASS, cfg.evccPass);
  kv.putString(K_EVCC_TOKEN, cfg.evccToken);
  kv.putUInt(K_POLL_MS, cfg.pollMs);
  kv.putUInt(K_TIMEOUT_S, cfg.timeoutS);
  kv.putUInt(K_WAKE_MIN, cfg.wakeMinutes);
  kv.putFloat(K_MAX_KW, cfg.maxKw);
  kv.putBool(K_SHOW_HOME_BATT, cfg.showHomeBatt);
  kv.putUInt(K_BRIGHTNESS, cfg.brightness);
  kv.putUInt(K_ROTATION, cfg.rotation);
  for (int i = 0; i < MODE_COUNT; i++) {
    kv.putBool(K_MODE_ENABLED[i], cfg.modeEnabled[i]);
    kv.putString(K_LABEL[i], cfg.label[i]);
    kv.putString(K_MODE_API[i], cfg.modeApi[i]);
  }
  // Version last: marks the write as complete. See hasStoredSettings().
  kv.putUInt(K_VERSION, SETTINGS_FORMAT_VERSION);
}

void decodeConfig(Config &cfg, const SettingsKV &kv) {
  cfg.wifiSsid = kv.getString(K_SSID, cfg.wifiSsid);
  cfg.wifiPass = kv.getString(K_PASS, cfg.wifiPass);
  cfg.hostname = kv.getString(K_HOST, cfg.hostname);
  cfg.evccUrl = kv.getString(K_URL, cfg.evccUrl);
  {
    uint32_t lp = kv.getUInt(K_LOADPOINT, cfg.loadpoint);
    if (lp != 0) cfg.loadpoint = (uint8_t)lp;
  }
  cfg.evccPass = kv.getString(K_EVCC_PASS, cfg.evccPass);
  cfg.evccToken = kv.getString(K_EVCC_TOKEN, cfg.evccToken);
  cfg.pollMs = (uint16_t)kv.getUInt(K_POLL_MS, cfg.pollMs);
  cfg.timeoutS = (uint16_t)kv.getUInt(K_TIMEOUT_S, cfg.timeoutS);
  cfg.wakeMinutes = (uint16_t)kv.getUInt(K_WAKE_MIN, cfg.wakeMinutes);
  cfg.maxKw = kv.getFloat(K_MAX_KW, cfg.maxKw);
  cfg.showHomeBatt = kv.getBool(K_SHOW_HOME_BATT, cfg.showHomeBatt);
  cfg.brightness = (uint8_t)kv.getUInt(K_BRIGHTNESS, cfg.brightness);
  cfg.rotation = (uint8_t)kv.getUInt(K_ROTATION, cfg.rotation);
  for (int i = 0; i < MODE_COUNT; i++) {
    cfg.modeEnabled[i] = kv.getBool(K_MODE_ENABLED[i], cfg.modeEnabled[i]);
    cfg.label[i] = kv.getString(K_LABEL[i], cfg.label[i]);
    cfg.modeApi[i] = kv.getString(K_MODE_API[i], cfg.modeApi[i]);
  }
  // v1 stored the old 120 s default as a value; treat it as "default" and move it to the new
  // one. Any other timeout was chosen on purpose and stays.
  if (kv.hasKey(K_VERSION) && kv.getUInt(K_VERSION, 0) < 2 && cfg.timeoutS == 120) cfg.timeoutS = 600;
}

bool hasStoredSettings(const SettingsKV &kv) { return kv.hasKey(K_VERSION); }

uint16_t storedSettingsVersion(const SettingsKV &kv) {
  return (uint16_t)kv.getUInt(K_VERSION, 0);
}

SettingsSource decideSettingsSource(bool hasStored, uint16_t storedVersion,
                                     bool hasSecretsCompiledIn) {
  if (hasStored) {
    return storedVersion <= SETTINGS_FORMAT_VERSION ? SettingsSource::Stored
                                                      : SettingsSource::Incompatible;
  }
  return hasSecretsCompiledIn ? SettingsSource::Import : SettingsSource::NotConfigured;
}

std::string redactSecret(const std::string &secret) { return secret.empty() ? "" : "***"; }
