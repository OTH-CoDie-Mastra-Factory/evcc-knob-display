#include <unity.h>

#include <cstdlib>
#include <ctime>

#include "plan_ring.h"

void setUp() {}
void tearDown() {}

// 2026-01-15 00:00 CET = 2026-01-14 23:00 UTC
static const uint32_t MIDNIGHT = 1768431600;

static void fill(PlanHour *h, int n, const float *prices) {
  for (int i = 0; i < n; i++) h[i] = {MIDNIGHT + i * 3600u, prices[i]};
}

static void test_flat_price_makes_every_hour_cheap() {
  PlanHour h[24];
  float p[24];
  for (float &v : p) v = 0.2719f;
  fill(h, 24, p);
  PlanColor c[24];
  planRingColors(h, 24, 0, 0, c);
  for (int i = 0; i < 24; i++) TEST_ASSERT_EQUAL(PLAN_CHEAP, c[i]);
}

static void test_only_the_cheapest_third_of_the_range_is_cheap() {
  PlanHour h[4];
  const float p[4] = {0.10f, 0.20f, 0.40f, 0.13f};  // range 0.10..0.40, cheap <= 0.20
  fill(h, 4, p);
  PlanColor c[24];
  planRingColors(h, 4, 0, 0, c);
  TEST_ASSERT_EQUAL(PLAN_CHEAP, c[0]);
  TEST_ASSERT_EQUAL(PLAN_CHEAP, c[1]);
  TEST_ASSERT_EQUAL(PLAN_SEG, c[2]);
  TEST_ASSERT_EQUAL(PLAN_CHEAP, c[3]);
}

static void test_hours_overlapping_the_plan_window_are_planned() {
  PlanHour h[6];
  const float p[6] = {0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f};
  fill(h, 6, p);
  PlanColor c[24];
  // 01:30 to 03:00: hours 1 and 2
  planRingColors(h, 6, MIDNIGHT + 5400, MIDNIGHT + 3 * 3600, c);
  TEST_ASSERT_EQUAL(PLAN_CHEAP, c[0]);
  TEST_ASSERT_EQUAL(PLAN_PLANNED, c[1]);
  TEST_ASSERT_EQUAL(PLAN_PLANNED, c[2]);
  TEST_ASSERT_EQUAL(PLAN_CHEAP, c[3]);
}

static void test_hours_without_forecast_are_not_drawn() {
  PlanHour h[2];
  const float p[2] = {0.2f, 0.3f};
  fill(h, 2, p);
  PlanColor c[24];
  planRingColors(h, 2, 0, 0, c);
  for (int i = 2; i < 24; i++) TEST_ASSERT_EQUAL(PLAN_NONE, c[i]);
  planRingColors(h, 0, 0, 0, c);
  for (int i = 0; i < 24; i++) TEST_ASSERT_EQUAL(PLAN_NONE, c[i]);
}

static void test_segment_is_the_local_hour_of_day() {
  PlanHour h[1] = {{MIDNIGHT + 22 * 3600u, 0.3f}};  // 22:00 local
  PlanColor c[24];
  planRingColors(h, 1, 0, 0, c);
  TEST_ASSERT_EQUAL(PLAN_CHEAP, c[22]);
  TEST_ASSERT_EQUAL(PLAN_NONE, c[21]);
}

int main(int, char **) {
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);  // as on the device
  tzset();
  UNITY_BEGIN();
  RUN_TEST(test_flat_price_makes_every_hour_cheap);
  RUN_TEST(test_only_the_cheapest_third_of_the_range_is_cheap);
  RUN_TEST(test_hours_overlapping_the_plan_window_are_planned);
  RUN_TEST(test_hours_without_forecast_are_not_drawn);
  RUN_TEST(test_segment_is_the_local_hour_of_day);
  return UNITY_END();
}
