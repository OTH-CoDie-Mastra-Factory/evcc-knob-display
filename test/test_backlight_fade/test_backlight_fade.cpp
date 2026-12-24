#include <unity.h>

#include "backlight_fade.h"

void setUp() {}
void tearDown() {}

static void test_duty_ends() {
  TEST_ASSERT_EQUAL_UINT16(0, backlightDuty(0));
  TEST_ASSERT_EQUAL_UINT16(4095, backlightDuty(1000));
  TEST_ASSERT_EQUAL_UINT16(4095, backlightDuty(1500));
  TEST_ASSERT_EQUAL_UINT16(1, backlightDuty(1));
}

static void test_duty_monotonic_and_gamma() {
  uint16_t prev = 0;
  for (uint16_t p = 0; p <= 1000; p++) {
    uint16_t d = backlightDuty(p);
    TEST_ASSERT_TRUE(d >= prev);
    prev = d;
  }
  // Half perceived brightness is about 22 % duty (0.5^2.2).
  TEST_ASSERT_UINT16_WITHIN(5, 891, backlightDuty(500));
}

static void test_fade_runs_from_to() {
  BacklightFade f;
  f.start(1000, 0, 1000, 5000);
  TEST_ASSERT_EQUAL_UINT16(1000, f.level(5000));
  TEST_ASSERT_EQUAL_UINT16(500, f.level(5500));
  TEST_ASSERT_FALSE(f.done(5999));
  TEST_ASSERT_TRUE(f.done(6000));
  TEST_ASSERT_EQUAL_UINT16(0, f.level(6000));
  TEST_ASSERT_EQUAL_UINT16(0, f.level(9000));
}

static void test_fade_reverses_mid_way() {
  BacklightFade f;
  f.start(1000, 0, 1000, 0);
  uint16_t now = f.level(400);  // 600, fading out
  f.start(now, 800, 250, 400);
  TEST_ASSERT_EQUAL_UINT16(600, f.level(400));
  TEST_ASSERT_EQUAL_UINT16(700, f.level(525));
  TEST_ASSERT_EQUAL_UINT16(800, f.level(650));
}

static void test_fade_millis_wraparound() {
  BacklightFade f;
  f.start(0, 1000, 250, 0xFFFFFF00u);
  TEST_ASSERT_FALSE(f.done(0xFFFFFFF0u));
  TEST_ASSERT_TRUE(f.level(0xFFFFFF80u) > 400 && f.level(0xFFFFFF80u) < 600);
  TEST_ASSERT_TRUE(f.done(0x00000010u));
  TEST_ASSERT_EQUAL_UINT16(1000, f.level(0x00000010u));
}

static void test_default_is_full_and_done() {
  BacklightFade f;
  TEST_ASSERT_TRUE(f.done(123));
  TEST_ASSERT_EQUAL_UINT16(1000, f.level(123));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_duty_ends);
  RUN_TEST(test_duty_monotonic_and_gamma);
  RUN_TEST(test_fade_runs_from_to);
  RUN_TEST(test_fade_reverses_mid_way);
  RUN_TEST(test_fade_millis_wraparound);
  RUN_TEST(test_default_is_full_and_done);
  return UNITY_END();
}
