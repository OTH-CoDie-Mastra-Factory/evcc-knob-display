#include <unity.h>

#include "config.h"
#include "evcc_state.h"
#include "mode_fsm.h"

void setUp() {}
void tearDown() {}

static Config testConfig() {
  Config cfg;
  return cfg;
}

static void test_next_mode_cycles_forward() {
  Config cfg = testConfig();
  TEST_ASSERT_EQUAL(MODE_SMART, nextMode(MODE_OFF, 1, cfg));
  TEST_ASSERT_EQUAL(MODE_NOW, nextMode(MODE_SMART, 1, cfg));
  TEST_ASSERT_EQUAL(MODE_OFF, nextMode(MODE_NOW, 1, cfg));
}

static void test_next_mode_cycles_backward() {
  Config cfg = testConfig();
  TEST_ASSERT_EQUAL(MODE_NOW, nextMode(MODE_OFF, -1, cfg));
}

static void test_next_mode_skips_disabled() {
  Config cfg = testConfig();
  cfg.modeEnabled[MODE_SMART] = false;
  TEST_ASSERT_EQUAL(MODE_NOW, nextMode(MODE_OFF, 1, cfg));
}

static void test_next_mode_stays_put_if_nothing_else_enabled() {
  Config cfg = testConfig();
  cfg.modeEnabled[MODE_SMART] = false;
  cfg.modeEnabled[MODE_NOW] = false;
  TEST_ASSERT_EQUAL(MODE_OFF, nextMode(MODE_OFF, 1, cfg));
}

static void test_pending_expired() {
  TEST_ASSERT_FALSE(pendingExpired(1000, 8000, 8000));
  TEST_ASSERT_TRUE(pendingExpired(1000, 9001, 8000));
}

static void test_display_should_sleep() {
  TEST_ASSERT_FALSE(displayShouldSleep(0, 119999, 120));
  TEST_ASSERT_TRUE(displayShouldSleep(0, 120001, 120));
  TEST_ASSERT_FALSE(displayShouldSleep(0, 999999, 0));  // 0 == never sleep
}

static void test_wake_hold_ms_converts_minutes() {
  TEST_ASSERT_EQUAL_UINT32(600000, wakeHoldMs(10));
  TEST_ASSERT_EQUAL_UINT32(60000, wakeHoldMs(1));
}

static void test_wake_hold_active() {
  uint32_t holdMs = wakeHoldMs(10);  // 600000 ms
  TEST_ASSERT_TRUE(wakeHoldActive(1000, 1000 + 599999, holdMs));
  TEST_ASSERT_FALSE(wakeHoldActive(1000, 1000 + 600001, holdMs));
}

static void test_anim_step_wraps() {
  int step = 0;
  for (int i = 0; i < 11; i++) step = nextAnimStep(step, 8);
  TEST_ASSERT_EQUAL(0, step);  // wraps every animSteps + 3 == 11 steps
}

static void test_animation_active_while_charging() {
  Config cfg = testConfig();
  EvccState s;
  s.charging = true;
  TEST_ASSERT_TRUE(isAnimationActive(s, cfg));
}

static void test_animation_active_while_home_battery_above_threshold() {
  Config cfg = testConfig();
  cfg.showHomeBatt = true;
  EvccState s;
  s.battW = 500.0f;
  TEST_ASSERT_TRUE(isAnimationActive(s, cfg));
  s.battW = 10.0f;
  TEST_ASSERT_FALSE(isAnimationActive(s, cfg));
}

static void test_animation_inactive_when_home_battery_hidden() {
  Config cfg = testConfig();
  cfg.showHomeBatt = false;
  EvccState s;
  s.battW = 500.0f;
  TEST_ASSERT_FALSE(isAnimationActive(s, cfg));
}

static void test_home_screen_for_short_press_is_energy() {
  TEST_ASSERT_EQUAL(SCREEN_LIMIT, homeScreenFor(true, 0));
  TEST_ASSERT_EQUAL(SCREEN_LIMIT, homeScreenFor(true, 999));
}

static void test_home_screen_for_long_press_is_limit() {
  TEST_ASSERT_EQUAL(SCREEN_LOADPOINT, homeScreenFor(true, 1000));
  TEST_ASSERT_EQUAL(SCREEN_LOADPOINT, homeScreenFor(true, 5000));
}

static void test_home_screen_for_no_press_is_mode() {
  TEST_ASSERT_EQUAL(SCREEN_MODE, homeScreenFor(false, 0));
}

static void test_cycle_next_energy_plan_home() {
  TEST_ASSERT_EQUAL(SCREEN_ENERGY, pageAfterSwipe(SCREEN_HOME, 1));
  TEST_ASSERT_EQUAL(SCREEN_PLAN, pageAfterSwipe(SCREEN_ENERGY, 1));
  TEST_ASSERT_EQUAL(SCREEN_PLAN, pageAfterSwipe(SCREEN_PLAN, 1));   // no wrap at the ends
  TEST_ASSERT_EQUAL(SCREEN_HOME, pageAfterSwipe(SCREEN_HOME, -1));
  TEST_ASSERT_EQUAL(SCREEN_ENERGY, pageAfterSwipe(SCREEN_PLAN, -1));
  TEST_ASSERT_EQUAL(SCREEN_HOME, pageAfterSwipe(SCREEN_ENERGY, -1));
  TEST_ASSERT_EQUAL(SCREEN_MODE, pageAfterSwipe(SCREEN_MODE, 1));
  TEST_ASSERT_EQUAL(SCREEN_LIMIT, pageAfterSwipe(SCREEN_LIMIT, -1));
}

static void test_next_limit_value_steps_by_five() {
  TEST_ASSERT_EQUAL(55, nextLimitValue(50, 1, true));
  TEST_ASSERT_EQUAL(45, nextLimitValue(50, -1, true));
}

static void test_next_limit_value_clamps_percent_range() {
  TEST_ASSERT_EQUAL(100, nextLimitValue(98, 1, true));
  TEST_ASSERT_EQUAL(0, nextLimitValue(2, -1, true));
}

static void test_next_limit_value_clamps_kwh_range() {
  TEST_ASSERT_EQUAL(60, nextLimitValue(58, 1, false));
  TEST_ASSERT_EQUAL(0, nextLimitValue(2, -1, false));
}

static void test_page_for_car() {
  TEST_ASSERT_EQUAL(SCREEN_HOME, pageForCar(true));
  TEST_ASSERT_EQUAL(SCREEN_ENERGY, pageForCar(false));
}

static void test_car_connects_switches_energy_to_home_only() {
  TEST_ASSERT_EQUAL(SCREEN_HOME, pageAfterCarChange(SCREEN_ENERGY, false, true));
  const Screen others[] = {SCREEN_HOME, SCREEN_PLAN, SCREEN_MODE, SCREEN_LIMIT, SCREEN_LOADPOINT};
  for (Screen s : others) TEST_ASSERT_EQUAL(s, pageAfterCarChange(s, false, true));
}

static void test_car_disconnects_switches_home_to_energy_only() {
  TEST_ASSERT_EQUAL(SCREEN_ENERGY, pageAfterCarChange(SCREEN_HOME, true, false));
  const Screen others[] = {SCREEN_ENERGY, SCREEN_PLAN, SCREEN_MODE, SCREEN_LIMIT, SCREEN_LOADPOINT};
  for (Screen s : others) TEST_ASSERT_EQUAL(s, pageAfterCarChange(s, true, false));
}

static void test_no_car_change_no_switch() {
  TEST_ASSERT_EQUAL(SCREEN_ENERGY, pageAfterCarChange(SCREEN_ENERGY, false, false));
  TEST_ASSERT_EQUAL(SCREEN_HOME, pageAfterCarChange(SCREEN_HOME, true, true));
}

static void test_sweep_wanted_needs_shown_power() {
  EvccState s;
  s.connected = true;
  s.charging = true;
  s.chargeW = 4100;
  TEST_ASSERT_TRUE(sweepWanted(s));
  s.chargeW = 49;  // shown as 0.0 kW
  TEST_ASSERT_FALSE(sweepWanted(s));
  s.chargeW = 50;
  TEST_ASSERT_TRUE(sweepWanted(s));
  s.chargeW = NAN;  // unknown power: the flag decides
  TEST_ASSERT_TRUE(sweepWanted(s));
  s.charging = false;
  s.chargeW = 4100;
  TEST_ASSERT_FALSE(sweepWanted(s));
  s.charging = true;
  s.connected = false;
  TEST_ASSERT_FALSE(sweepWanted(s));
}

int main(int argc, char **argv) {
  UNITY_BEGIN();
  RUN_TEST(test_next_mode_cycles_forward);
  RUN_TEST(test_next_mode_cycles_backward);
  RUN_TEST(test_next_mode_skips_disabled);
  RUN_TEST(test_next_mode_stays_put_if_nothing_else_enabled);
  RUN_TEST(test_pending_expired);
  RUN_TEST(test_display_should_sleep);
  RUN_TEST(test_wake_hold_ms_converts_minutes);
  RUN_TEST(test_wake_hold_active);
  RUN_TEST(test_anim_step_wraps);
  RUN_TEST(test_animation_active_while_charging);
  RUN_TEST(test_animation_active_while_home_battery_above_threshold);
  RUN_TEST(test_animation_inactive_when_home_battery_hidden);
  RUN_TEST(test_home_screen_for_short_press_is_energy);
  RUN_TEST(test_home_screen_for_long_press_is_limit);
  RUN_TEST(test_home_screen_for_no_press_is_mode);
  RUN_TEST(test_cycle_next_energy_plan_home);
  RUN_TEST(test_next_limit_value_steps_by_five);
  RUN_TEST(test_next_limit_value_clamps_percent_range);
  RUN_TEST(test_next_limit_value_clamps_kwh_range);
  RUN_TEST(test_page_for_car);
  RUN_TEST(test_car_connects_switches_energy_to_home_only);
  RUN_TEST(test_car_disconnects_switches_home_to_energy_only);
  RUN_TEST(test_no_car_change_no_switch);
  RUN_TEST(test_sweep_wanted_needs_shown_power);
  return UNITY_END();
}
