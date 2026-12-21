// Portable (Arduino-free) Config <-> key/value codec. Holds the logic that needs to be
// correct and is cheap to get wrong: the Config <-> key/value mapping, defaulting,
// validation, the format-version check, and the boot-time "which source wins" decision.
// Native-testable (pio test -e native). The real key/value store (src/settings_store.*)
// is just a thin Preferences-backed adapter over the SettingsKV interface below.
#pragma once

#include <cstdint>
#include <string>

#include "config.h"

// Bump when the key set or encoding changes in a way that is not forward-compatible
// (i.e. an older decodeConfig could no longer make sense of the new data).
// v2: display timeout default 120 s -> 600 s; v1 records still holding 120 s are upgraded.
constexpr uint16_t SETTINGS_FORMAT_VERSION = 2;

// Abstract key/value store. Implemented by a map for tests, and by Preferences on-device.
class SettingsKV {
 public:
  virtual ~SettingsKV() = default;

  virtual bool hasKey(const std::string &key) const = 0;

  virtual std::string getString(const std::string &key, const std::string &def) const = 0;
  virtual uint32_t getUInt(const std::string &key, uint32_t def) const = 0;
  virtual float getFloat(const std::string &key, float def) const = 0;
  virtual bool getBool(const std::string &key, bool def) const = 0;

  virtual void putString(const std::string &key, const std::string &value) = 0;
  virtual void putUInt(const std::string &key, uint32_t value) = 0;
  virtual void putFloat(const std::string &key, float value) = 0;
  virtual void putBool(const std::string &key, bool value) = 0;
};

// Writes every field of cfg into kv, then writes the format-version key last. If power is
// lost mid-write, hasStoredSettings() (which only checks the version key) reports "nothing
// stored" rather than a partially-overwritten Config, so the store is always either fully
// written or treated as absent.
void encodeConfig(const Config &cfg, SettingsKV &kv);

// Overlays stored fields onto cfg (does not reset it first): keys absent from kv leave
// cfg's existing/default value untouched. A stored loadpoint of 0 is treated as absent
// (falls back to whatever cfg.loadpoint already was), matching isValidLoadpoint's rules.
void decodeConfig(Config &cfg, const SettingsKV &kv);

// True once encodeConfig has written the format-version key.
bool hasStoredSettings(const SettingsKV &kv);

// 0 if nothing is stored yet.
uint16_t storedSettingsVersion(const SettingsKV &kv);

enum class SettingsSource {
  Stored,         // use what's in NVS
  Import,         // nothing stored yet, but secrets.h is compiled in: import it, then store it
  NotConfigured,  // nothing stored, no secrets.h compiled in
  Incompatible,   // stored data is from a newer format version than this firmware understands
};

// Decides where boot-time settings should come from. Never touches storage itself.
SettingsSource decideSettingsSource(bool hasStored, uint16_t storedVersion,
                                     bool hasSecretsCompiledIn);

// Returns "" for an empty secret, "***" otherwise. For boot-log lines, never log a
// password/token directly -- always pass it through this first.
std::string redactSecret(const std::string &secret);
