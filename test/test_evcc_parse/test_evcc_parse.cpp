#include <ArduinoJson.h>
#include <unity.h>

#include <cmath>

#include "config.h"
#include "evcc_parse.h"

void setUp() {}
void tearDown() {}

static Config testConfig() {
  Config cfg;
  cfg.loadpoint = 1;
  return cfg;
}

static void test_parses_modern_shape() {
  JsonDocument doc;
  deserializeJson(doc, R"({
    "pvPower": 1500.0,
    "battery": {"soc": 80.0, "power": -120.0},
    "loadpoints": [
      {"chargePower": 7400.0, "charging": true, "connected": true, "mode": "smart",
       "phasesActive": 3, "vehicleSoc": 55.0}
    ]
  })");

  EvccState s = parseEvccState(doc, testConfig());

  TEST_ASSERT_TRUE(s.valid);
  TEST_ASSERT_EQUAL_STRING("", s.error.c_str());
  TEST_ASSERT_EQUAL_FLOAT(1500.0f, s.pvW);
  TEST_ASSERT_EQUAL_FLOAT(80.0f, s.battSoc);
  TEST_ASSERT_EQUAL_FLOAT(-120.0f, s.battW);
  TEST_ASSERT_EQUAL_FLOAT(7400.0f, s.chargeW);
  TEST_ASSERT_TRUE(s.charging);
  TEST_ASSERT_TRUE(s.connected);
  TEST_ASSERT_EQUAL(3, s.phases);
  TEST_ASSERT_EQUAL_FLOAT(55.0f, s.carSoc);
  TEST_ASSERT_EQUAL(MODE_SMART, s.mode);
}

static void test_parses_legacy_result_wrapped_shape_with_flat_battery() {
  JsonDocument doc;
  deserializeJson(doc, R"({
    "result": {
      "pvPower": 900.0,
      "batterySoc": 42.0,
      "batteryPower": 300.0,
      "loadpoints": [
        {"chargePower": 0.0, "charging": false, "connected": false, "mode": "off", "phasesActive": 0}
      ]
    }
  })");

  EvccState s = parseEvccState(doc, testConfig());

  TEST_ASSERT_TRUE(s.valid);
  TEST_ASSERT_EQUAL_FLOAT(42.0f, s.battSoc);
  TEST_ASSERT_EQUAL_FLOAT(300.0f, s.battW);
  TEST_ASSERT_FALSE(s.connected);
  TEST_ASSERT_TRUE(std::isnan(s.carSoc));
  TEST_ASSERT_EQUAL(MODE_OFF, s.mode);
}

static void test_legacy_pv_and_minpv_map_to_smart() {
  Config cfg = testConfig();
  TEST_ASSERT_EQUAL(MODE_SMART, modeIndex("pv", cfg));
  TEST_ASSERT_EQUAL(MODE_SMART, modeIndex("minpv", cfg));
  TEST_ASSERT_EQUAL(MODE_NOW, modeIndex("now", cfg));
  TEST_ASSERT_EQUAL(-1, modeIndex("unknown-mode", cfg));
}

static void test_loadpoint_out_of_bounds_is_an_error() {
  JsonDocument doc;
  deserializeJson(doc, R"({"pvPower": 0.0, "loadpoints": [{"chargePower": 0.0}]})");

  Config cfg = testConfig();
  cfg.loadpoint = 2;  // only one loadpoint in the response (index 0)

  EvccState s = parseEvccState(doc, cfg);

  TEST_ASSERT_FALSE(s.valid);
  TEST_ASSERT_FALSE(s.error.empty());
}

static void test_malformed_json_is_an_error_not_a_crash() {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, "{not valid json");
  TEST_ASSERT_TRUE(err);

  EvccState s = parseEvccState(doc, testConfig());

  TEST_ASSERT_FALSE(s.valid);
  TEST_ASSERT_FALSE(s.error.empty());
}

static void test_mode_request_path() {
  Config cfg = testConfig();
  cfg.loadpoint = 2;
  TEST_ASSERT_EQUAL_STRING("/api/loadpoints/2/mode/now", modeRequestPath(cfg, MODE_NOW).c_str());
  TEST_ASSERT_EQUAL_STRING("", modeRequestPath(cfg, -1).c_str());
  TEST_ASSERT_EQUAL_STRING("", modeRequestPath(cfg, MODE_COUNT).c_str());
}

int main(int argc, char **argv) {
  UNITY_BEGIN();
  RUN_TEST(test_parses_modern_shape);
  RUN_TEST(test_parses_legacy_result_wrapped_shape_with_flat_battery);
  RUN_TEST(test_legacy_pv_and_minpv_map_to_smart);
  RUN_TEST(test_loadpoint_out_of_bounds_is_an_error);
  RUN_TEST(test_malformed_json_is_an_error_not_a_crash);
  RUN_TEST(test_mode_request_path);
  return UNITY_END();
}
