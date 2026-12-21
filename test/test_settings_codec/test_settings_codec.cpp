#include <unity.h>

#include <map>

#include "settings_codec.h"

namespace {

// In-memory, map-backed SettingsKV for tests only -- never shipped.
class FakeKV : public SettingsKV {
 public:
  bool hasKey(const std::string &key) const override {
    return store_.find(key) != store_.end();
  }

  std::string getString(const std::string &key, const std::string &def) const override {
    auto it = store_.find(key);
    return it != store_.end() ? it->second : def;
  }
  uint32_t getUInt(const std::string &key, uint32_t def) const override {
    auto it = store_.find(key);
    return it != store_.end() ? (uint32_t)std::stoul(it->second) : def;
  }
  float getFloat(const std::string &key, float def) const override {
    auto it = store_.find(key);
    return it != store_.end() ? std::stof(it->second) : def;
  }
  bool getBool(const std::string &key, bool def) const override {
    auto it = store_.find(key);
    return it != store_.end() ? it->second == "1" : def;
  }

  void putString(const std::string &key, const std::string &value) override {
    store_[key] = value;
  }
  void putUInt(const std::string &key, uint32_t value) override {
    store_[key] = std::to_string(value);
  }
  void putFloat(const std::string &key, float value) override {
    store_[key] = std::to_string(value);
  }
  void putBool(const std::string &key, bool value) override {
    store_[key] = value ? "1" : "0";
  }

 private:
  std::map<std::string, std::string> store_;
};

Config nonDefaultConfig() {
  Config cfg;
  cfg.wifiSsid = "myssid";
  cfg.wifiPass = "mypass";
  cfg.hostname = "custom-host";
  cfg.evccUrl = "http://evcc.example.com:7070";
  cfg.loadpoint = 2;
  cfg.evccPass = "adminpw";
  cfg.evccToken = "tok123";
  cfg.pollMs = 5000;
  cfg.timeoutS = 60;
  cfg.wakeMinutes = 30;
  cfg.maxKw = 11.0f;
  cfg.modeEnabled[0] = false;
  cfg.modeEnabled[1] = true;
  cfg.modeEnabled[2] = false;
  cfg.label[0] = "Aus";
  cfg.label[1] = "PV";
  cfg.label[2] = "Schnell";
  cfg.modeApi[0] = "off";
  cfg.modeApi[1] = "pv";
  cfg.modeApi[2] = "now";
  cfg.showHomeBatt = false;
  cfg.brightness = 42;
  cfg.rotation = 2;
  return cfg;
}

}  // namespace

void setUp() {}
void tearDown() {}

static void test_round_trip_all_fields() {
  FakeKV kv;
  Config in = nonDefaultConfig();
  encodeConfig(in, kv);

  Config out;
  decodeConfig(out, kv);

  TEST_ASSERT_EQUAL_STRING(in.wifiSsid.c_str(), out.wifiSsid.c_str());
  TEST_ASSERT_EQUAL_STRING(in.wifiPass.c_str(), out.wifiPass.c_str());
  TEST_ASSERT_EQUAL_STRING(in.hostname.c_str(), out.hostname.c_str());
  TEST_ASSERT_EQUAL_STRING(in.evccUrl.c_str(), out.evccUrl.c_str());
  TEST_ASSERT_EQUAL_UINT8(in.loadpoint, out.loadpoint);
  TEST_ASSERT_EQUAL_STRING(in.evccPass.c_str(), out.evccPass.c_str());
  TEST_ASSERT_EQUAL_STRING(in.evccToken.c_str(), out.evccToken.c_str());
  TEST_ASSERT_EQUAL_UINT16(in.pollMs, out.pollMs);
  TEST_ASSERT_EQUAL_UINT16(in.timeoutS, out.timeoutS);
  TEST_ASSERT_EQUAL_UINT16(in.wakeMinutes, out.wakeMinutes);
  TEST_ASSERT_EQUAL_FLOAT(in.maxKw, out.maxKw);
  TEST_ASSERT_EQUAL(in.showHomeBatt, out.showHomeBatt);
  TEST_ASSERT_EQUAL_UINT8(in.brightness, out.brightness);
  TEST_ASSERT_EQUAL_UINT8(in.rotation, out.rotation);
  for (int i = 0; i < MODE_COUNT; i++) {
    TEST_ASSERT_EQUAL(in.modeEnabled[i], out.modeEnabled[i]);
    TEST_ASSERT_EQUAL_STRING(in.label[i].c_str(), out.label[i].c_str());
    TEST_ASSERT_EQUAL_STRING(in.modeApi[i].c_str(), out.modeApi[i].c_str());
  }
}

static void test_decode_keeps_defaults_for_missing_keys() {
  FakeKV kv;  // empty store
  Config out;
  Config defaults;
  decodeConfig(out, kv);

  TEST_ASSERT_EQUAL_STRING(defaults.wifiSsid.c_str(), out.wifiSsid.c_str());
  TEST_ASSERT_EQUAL_UINT8(defaults.loadpoint, out.loadpoint);
  TEST_ASSERT_EQUAL_UINT16(defaults.wakeMinutes, out.wakeMinutes);
  TEST_ASSERT_EQUAL_FLOAT(defaults.maxKw, out.maxKw);
}

static void test_decode_treats_stored_loadpoint_zero_as_missing() {
  FakeKV kv;
  kv.putUInt("lp", 0);
  Config out;
  out.loadpoint = 1;
  decodeConfig(out, kv);
  TEST_ASSERT_EQUAL_UINT8(1, out.loadpoint);
}

static void test_v1_default_timeout_is_upgraded_to_ten_minutes() {
  FakeKV kv;
  kv.putUInt("to", 120);
  kv.putUInt("ver", 1);
  Config cfg;
  decodeConfig(cfg, kv);
  TEST_ASSERT_EQUAL_UINT16(600, cfg.timeoutS);
}

static void test_v1_custom_timeout_and_v2_values_are_kept() {
  FakeKV v1;
  v1.putUInt("to", 300);
  v1.putUInt("ver", 1);
  Config a;
  decodeConfig(a, v1);
  TEST_ASSERT_EQUAL_UINT16(300, a.timeoutS);

  FakeKV v2;
  v2.putUInt("to", 120);
  v2.putUInt("ver", 2);
  Config b;
  decodeConfig(b, v2);
  TEST_ASSERT_EQUAL_UINT16(120, b.timeoutS);
}

static void test_has_stored_settings() {
  FakeKV kv;
  TEST_ASSERT_FALSE(hasStoredSettings(kv));
  encodeConfig(Config(), kv);
  TEST_ASSERT_TRUE(hasStoredSettings(kv));
}

static void test_stored_settings_version() {
  FakeKV kv;
  TEST_ASSERT_EQUAL_UINT16(0, storedSettingsVersion(kv));
  encodeConfig(Config(), kv);
  TEST_ASSERT_EQUAL_UINT16(SETTINGS_FORMAT_VERSION, storedSettingsVersion(kv));
}

static void test_decide_settings_source() {
  TEST_ASSERT_EQUAL(SettingsSource::Stored,
                     decideSettingsSource(true, SETTINGS_FORMAT_VERSION, false));
  TEST_ASSERT_EQUAL(SettingsSource::Stored,
                     decideSettingsSource(true, SETTINGS_FORMAT_VERSION, true));
  TEST_ASSERT_EQUAL(SettingsSource::Incompatible,
                     decideSettingsSource(true, SETTINGS_FORMAT_VERSION + 1, false));
  TEST_ASSERT_EQUAL(SettingsSource::Import, decideSettingsSource(false, 0, true));
  TEST_ASSERT_EQUAL(SettingsSource::NotConfigured, decideSettingsSource(false, 0, false));
}

static void test_redact_secret() {
  TEST_ASSERT_EQUAL_STRING("", redactSecret("").c_str());
  TEST_ASSERT_EQUAL_STRING("***", redactSecret("x").c_str());
  TEST_ASSERT_EQUAL_STRING("***", redactSecret("longer-secret").c_str());
}

int main(int argc, char **argv) {
  UNITY_BEGIN();
  RUN_TEST(test_round_trip_all_fields);
  RUN_TEST(test_decode_keeps_defaults_for_missing_keys);
  RUN_TEST(test_decode_treats_stored_loadpoint_zero_as_missing);
  RUN_TEST(test_v1_default_timeout_is_upgraded_to_ten_minutes);
  RUN_TEST(test_v1_custom_timeout_and_v2_values_are_kept);
  RUN_TEST(test_has_stored_settings);
  RUN_TEST(test_stored_settings_version);
  RUN_TEST(test_decide_settings_source);
  RUN_TEST(test_redact_secret);
  return UNITY_END();
}
