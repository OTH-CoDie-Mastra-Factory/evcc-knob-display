#include <unity.h>

#include "haptic_gate.h"

void setUp() {}
void tearDown() {}

static void test_first_tick_plays() {
  HapticGate g;
  TEST_ASSERT_TRUE(g.allow(0, 30, false));
}

static void test_ticks_closer_than_the_gap_are_dropped() {
  HapticGate g;
  TEST_ASSERT_TRUE(g.allow(1000, 30, false));
  TEST_ASSERT_FALSE(g.allow(1010, 30, false));
  TEST_ASSERT_FALSE(g.allow(1029, 30, false));
  TEST_ASSERT_TRUE(g.allow(1030, 30, false));
}

static void test_forced_effects_always_play_and_restart_the_gap() {
  HapticGate g;
  TEST_ASSERT_TRUE(g.allow(1000, 30, false));
  TEST_ASSERT_TRUE(g.allow(1005, 30, true));   // a click right after a tick
  TEST_ASSERT_FALSE(g.allow(1020, 30, false));  // a tick right after the click
  TEST_ASSERT_TRUE(g.allow(1040, 30, false));
}

static void test_millis_wraparound() {
  HapticGate g;
  TEST_ASSERT_TRUE(g.allow(0xFFFFFFF0u, 30, false));
  TEST_ASSERT_FALSE(g.allow(0x00000005u, 30, false));  // 21 ms later
  TEST_ASSERT_TRUE(g.allow(0x00000010u, 30, false));   // 32 ms later
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_first_tick_plays);
  RUN_TEST(test_ticks_closer_than_the_gap_are_dropped);
  RUN_TEST(test_forced_effects_always_play_and_restart_the_gap);
  RUN_TEST(test_millis_wraparound);
  return UNITY_END();
}
