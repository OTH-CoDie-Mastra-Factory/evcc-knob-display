#include "settings_store.h"

#include <Arduino.h>
#include <Preferences.h>

#include "settings_codec.h"

namespace {

constexpr char PREFS_NAMESPACE[] = "evccset";

class PreferencesKV : public SettingsKV {
 public:
  explicit PreferencesKV(bool readOnly) { prefs_.begin(PREFS_NAMESPACE, readOnly); }
  ~PreferencesKV() override { prefs_.end(); }

  bool hasKey(const std::string &key) const override { return prefs_.isKey(key.c_str()); }

  std::string getString(const std::string &key, const std::string &def) const override {
    return std::string(prefs_.getString(key.c_str(), def.c_str()).c_str());
  }
  uint32_t getUInt(const std::string &key, uint32_t def) const override {
    return prefs_.getUInt(key.c_str(), def);
  }
  float getFloat(const std::string &key, float def) const override {
    return prefs_.getFloat(key.c_str(), def);
  }
  bool getBool(const std::string &key, bool def) const override {
    return prefs_.getBool(key.c_str(), def);
  }

  void putString(const std::string &key, const std::string &value) override {
    prefs_.putString(key.c_str(), value.c_str());
  }
  void putUInt(const std::string &key, uint32_t value) override {
    prefs_.putUInt(key.c_str(), value);
  }
  void putFloat(const std::string &key, float value) override {
    prefs_.putFloat(key.c_str(), value);
  }
  void putBool(const std::string &key, bool value) override {
    prefs_.putBool(key.c_str(), value);
  }

 private:
  mutable Preferences prefs_;
};

}  // namespace

bool settingsStoreBoot(Config &cfg) {
  PreferencesKV kv(true);
  bool hasStored = hasStoredSettings(kv);
  uint16_t storedVersion = storedSettingsVersion(kv);
#ifdef HAS_SECRETS_H
  constexpr bool kHasSecrets = true;
#else
  constexpr bool kHasSecrets = false;
#endif

  switch (decideSettingsSource(hasStored, storedVersion, kHasSecrets)) {
    case SettingsSource::Stored:
      decodeConfig(cfg, kv);
      return true;

    case SettingsSource::Import: {
#ifdef HAS_SECRETS_H
      cfg = configFromSecrets();
      settingsStoreSave(cfg);
      Serial.println("settings: imported from secrets.h, stored to NVS");
      return true;
#else
      return false;
#endif
    }

    case SettingsSource::Incompatible:
      Serial.printf(
          "settings: stored format v%u is newer than this firmware understands (v%u) -- "
          "leaving untouched\n",
          storedVersion, SETTINGS_FORMAT_VERSION);
      return false;

    case SettingsSource::NotConfigured:
    default:
      return false;
  }
}

void settingsStoreSave(const Config &cfg) {
  PreferencesKV kv(false);
  encodeConfig(cfg, kv);
}

void settingsStoreReset() {
  Preferences prefs;
  prefs.begin(PREFS_NAMESPACE, false);
  prefs.clear();
  prefs.end();
}
