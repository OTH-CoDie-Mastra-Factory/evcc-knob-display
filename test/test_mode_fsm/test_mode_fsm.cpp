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
  return UNITY_END();
}
