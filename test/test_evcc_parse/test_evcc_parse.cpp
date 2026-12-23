#include <ArduinoJson.h>
#include <unity.h>

#include <cmath>
#include <cstdlib>
#include <ctime>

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
    "homePower": 650.0,
    "gridPower": -200.0,
    "battery": {"soc": 80.0, "power": -120.0},
    "loadpoints": [
      {"chargePower": 7400.0, "charging": true, "connected": true, "mode": "smart",
       "phasesActive": 3, "vehicleSoc": 55.0, "vehicleTitle": "ZOE",
       "limitSoc": 90, "limitEnergy": 0,
       "effectivePlanSoc": 80, "planEnergy": 0,
       "effectivePlanTime": "2023-03-05T06:00:00Z", "title": "Carport"}
    ]
  })");

  EvccState s = parseEvccState(doc, testConfig());

  TEST_ASSERT_TRUE(s.valid);
  TEST_ASSERT_EQUAL_STRING("", s.error.c_str());
  TEST_ASSERT_EQUAL_FLOAT(1500.0f, s.pvW);
  TEST_ASSERT_EQUAL_FLOAT(650.0f, s.homeW);
  TEST_ASSERT_EQUAL_FLOAT(-200.0f, s.gridW);
  TEST_ASSERT_EQUAL_FLOAT(80.0f, s.battSoc);
  TEST_ASSERT_EQUAL_FLOAT(-120.0f, s.battW);
  TEST_ASSERT_EQUAL_FLOAT(7400.0f, s.chargeW);
  TEST_ASSERT_TRUE(s.charging);
  TEST_ASSERT_TRUE(s.connected);
  TEST_ASSERT_EQUAL(3, s.phases);
  TEST_ASSERT_EQUAL_FLOAT(55.0f, s.carSoc);
  TEST_ASSERT_EQUAL(MODE_SMART, s.mode);
  TEST_ASSERT_TRUE(s.socKnown);
  TEST_ASSERT_EQUAL_STRING("ZOE", s.vehicleName.c_str());
  TEST_ASSERT_EQUAL(90, s.limitPct);
  TEST_ASSERT_EQUAL(80, s.targetPct);
  TEST_ASSERT_TRUE(s.hasPlan);
  TEST_ASSERT_EQUAL_STRING("07:00", s.departure.c_str());
  TEST_ASSERT_EQUAL_STRING("Carport", s.lpTitle.c_str());
}

static void test_departure_is_shown_in_local_time() {
  const char *cases[][2] = {{"2026-12-21T06:00:00Z", "07:00"},        // winter, UTC+1
                            {"2026-07-01T05:30:00Z", "07:30"},        // summer, UTC+2
                            {"2026-12-21T07:15:00+01:00", "07:15"},   // explicit offset
                            {"2026-12-21T06:00:00.123Z", "07:00"}};   // fractional seconds
  for (auto &c : cases) {
    JsonDocument doc;
    std::string json = std::string(R"({"loadpoints": [{"connected": true, "effectivePlanTime": ")") +
                       c[0] + "\"}]}";
    deserializeJson(doc, json);
    TEST_ASSERT_EQUAL_STRING(c[1], parseEvccState(doc, testConfig()).departure.c_str());
  }
}

static void test_unset_loadpoint_limit_falls_back_to_effective_limit() {
  JsonDocument doc;
  deserializeJson(doc, R"({"loadpoints": [{"limitSoc": 0, "effectiveLimitSoc": 80}]})");
  TEST_ASSERT_EQUAL(80, parseEvccState(doc, testConfig()).limitPct);
}

static void test_lists_all_loadpoint_titles() {
  JsonDocument doc;
  deserializeJson(doc, R"({"loadpoints": [{"title": "Carport links"}, {}]})");
  EvccState s = parseEvccState(doc, testConfig());
  TEST_ASSERT_EQUAL(2, (int)s.lpTitles.size());
  TEST_ASSERT_EQUAL_STRING("Carport links", s.lpTitles[0].c_str());
  TEST_ASSERT_EQUAL_STRING("Ladepunkt 2", s.lpTitles[1].c_str());
  TEST_ASSERT_EQUAL(1, s.loadpoint);
}

static void test_parses_nested_grid_power() {
  JsonDocument doc;
  deserializeJson(doc, R"({"grid": {"name": "my_grid", "power": 1827.16}, "loadpoints": [{}]})");
  TEST_ASSERT_EQUAL_FLOAT(1827.16f, parseEvccState(doc, testConfig()).gridW);
}

static void test_soc_unknown_vehicle_reports_energy_limit_instead() {
  JsonDocument doc;
  deserializeJson(doc, R"({
    "pvPower": 0.0,
    "loadpoints": [
      {"chargePower": 1200.0, "charging": true, "connected": true, "mode": "now",
       "phasesActive": 1, "limitSoc": 0, "limitEnergy": 20.0,
       "planEnergy": 40.0, "effectivePlanTime": "0001-01-01T00:00:00Z"}
    ]
  })");

  EvccState s = parseEvccState(doc, testConfig());

  TEST_ASSERT_TRUE(s.valid);
  TEST_ASSERT_FALSE(s.socKnown);
  TEST_ASSERT_EQUAL(20, s.limitKwh);
  TEST_ASSERT_EQUAL(40, s.targetKwh);
  TEST_ASSERT_FALSE(s.hasPlan);
  TEST_ASSERT_EQUAL_STRING("", s.departure.c_str());
}

static void test_no_active_plan_has_no_departure() {
  JsonDocument doc;
  deserializeJson(doc, R"({
    "pvPower": 0.0,
    "loadpoints": [
      {"chargePower": 0.0, "charging": false, "connected": false, "mode": "off",
       "phasesActive": 0, "planTime": "0001-01-01T00:00:00Z"}
    ]
  })");

  EvccState s = parseEvccState(doc, testConfig());

  TEST_ASSERT_TRUE(s.valid);
  TEST_ASSERT_FALSE(s.hasPlan);
  TEST_ASSERT_EQUAL_STRING("", s.departure.c_str());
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

static void test_limit_request_path_soc_known() {
  Config cfg = testConfig();
  cfg.loadpoint = 2;
  TEST_ASSERT_EQUAL_STRING("/api/loadpoints/2/limitsoc/80", limitRequestPath(cfg, 80, true).c_str());
}

static void test_limit_request_path_soc_unknown_uses_energy() {
  Config cfg = testConfig();
  cfg.loadpoint = 1;
  TEST_ASSERT_EQUAL_STRING("/api/loadpoints/1/limitenergy/40", limitRequestPath(cfg, 40, false).c_str());
}

static void test_limit_request_path_rejects_negative_value() {
  Config cfg = testConfig();
  TEST_ASSERT_EQUAL_STRING("", limitRequestPath(cfg, -1, true).c_str());
}

static void test_plan_window_from_projected_start_and_end() {
  JsonDocument doc;
  deserializeJson(doc, R"({"loadpoints": [{"connected": true, "mode": "smart",
    "effectivePlanTime": "2026-01-15T06:00:00Z",
    "planProjectedStart": "2026-01-15T02:00:00Z", "planProjectedEnd": "2026-01-15T04:30:00Z"}]})");
  EvccState s = parseEvccState(doc, testConfig());
  TEST_ASSERT_EQUAL_UINT32(1768442400u, s.planFrom);
  TEST_ASSERT_EQUAL_UINT32(1768451400u, s.planTo);
  TEST_ASSERT_EQUAL_STRING("03:00-05:30", s.planWindow.c_str());
}

static void test_no_projected_window_leaves_it_empty() {
  JsonDocument doc;
  deserializeJson(doc, R"({"loadpoints": [{"connected": true, "mode": "smart",
    "planProjectedStart": null, "planProjectedEnd": "0001-01-01T00:00:00Z"}]})");
  EvccState s = parseEvccState(doc, testConfig());
  TEST_ASSERT_EQUAL_UINT32(0u, s.planFrom);
  TEST_ASSERT_EQUAL_UINT32(0u, s.planTo);
  TEST_ASSERT_EQUAL_STRING("", s.planWindow.c_str());
}

static void test_parses_hourly_forecast() {
  JsonDocument doc;
  deserializeJson(doc, "[[1797847200,0.2719],[1797850800,0.31],[\"bad\"]]");
  PlanHour h[PLAN_FORECAST_HOURS];
  TEST_ASSERT_EQUAL(2, parseForecastHours(doc, h));
  TEST_ASSERT_EQUAL_UINT32(1797850800u, h[1].start);
  TEST_ASSERT_EQUAL_FLOAT(0.31f, h[1].price);
}

static void test_forecast_that_is_not_an_array_has_no_hours() {
  JsonDocument doc;
  deserializeJson(doc, R"({"pvPower": 1})");
  PlanHour h[PLAN_FORECAST_HOURS];
  TEST_ASSERT_EQUAL(0, parseForecastHours(doc, h));
}

int main(int argc, char **argv) {
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);  // as on the device
  tzset();
  UNITY_BEGIN();
  RUN_TEST(test_departure_is_shown_in_local_time);
  RUN_TEST(test_lists_all_loadpoint_titles);
  RUN_TEST(test_unset_loadpoint_limit_falls_back_to_effective_limit);
  RUN_TEST(test_parses_modern_shape);
  RUN_TEST(test_parses_nested_grid_power);
  RUN_TEST(test_soc_unknown_vehicle_reports_energy_limit_instead);
  RUN_TEST(test_no_active_plan_has_no_departure);
  RUN_TEST(test_parses_legacy_result_wrapped_shape_with_flat_battery);
  RUN_TEST(test_legacy_pv_and_minpv_map_to_smart);
  RUN_TEST(test_loadpoint_out_of_bounds_is_an_error);
  RUN_TEST(test_malformed_json_is_an_error_not_a_crash);
  RUN_TEST(test_mode_request_path);
  RUN_TEST(test_limit_request_path_soc_known);
  RUN_TEST(test_limit_request_path_soc_unknown_uses_energy);
  RUN_TEST(test_limit_request_path_rejects_negative_value);
  RUN_TEST(test_plan_window_from_projected_start_and_end);
  RUN_TEST(test_no_projected_window_leaves_it_empty);
  RUN_TEST(test_parses_hourly_forecast);
  RUN_TEST(test_forecast_that_is_not_an_array_has_no_hours);
  return UNITY_END();
}
