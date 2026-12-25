#include <unity.h>

#include "held_writes.h"

void setUp() {}
void tearDown() {}

static EvccState polled(int mode, int limitPct = 80, int lp = 1) {
  EvccState s;
  s.valid = true;
  s.loadpoint = lp;
  s.mode = mode;
  s.limitPct = limitPct;
  return s;
}

static void test_held_mode_shown_until_evcc_reports_it() {
  HeldWrites h;
  h.holdMode(2, 1, 1000);
  EvccState s = polled(1);
  h.settle(s, 2000);  // evcc still reports the old mode
  h.apply(s, 2000);
  TEST_ASSERT_EQUAL(2, s.mode);
  EvccState now = polled(2);
  h.settle(now, 3000);  // evcc caught up
  TEST_ASSERT_EQUAL(-1, h.mode);
  EvccState later = polled(1);  // changed in evcc's own UI afterwards: shown as is
  h.apply(later, 4000);
  TEST_ASSERT_EQUAL(1, later.mode);
}

static void test_held_mode_expires() {
  HeldWrites h;
  h.holdMode(2, 1, 1000);
  EvccState s = polled(1);
  h.apply(s, 1000 + HELD_WRITE_MS);
  TEST_ASSERT_EQUAL(1, s.mode);
  h.settle(s, 1000 + HELD_WRITE_MS);
  TEST_ASSERT_EQUAL(-1, h.mode);
}

static void test_dropped_mode_not_shown() {
  HeldWrites h;
  h.holdMode(2, 1, 1000);
  h.dropMode();  // the write failed
  EvccState s = polled(1);
  h.apply(s, 1500);
  TEST_ASSERT_EQUAL(1, s.mode);
}

static void test_held_limit_percent_and_kwh() {
  HeldWrites h;
  h.holdLimit(90, true, 1, 0);
  EvccState s = polled(1, 80);
  h.apply(s, 100);
  TEST_ASSERT_EQUAL(90, s.limitPct);
  h.settle(polled(1, 90), 200);
  TEST_ASSERT_EQUAL(-1, h.limit);

  h.holdLimit(20, false, 1, 300);
  EvccState e = polled(1);
  e.socKnown = false;
  e.limitKwh = 10;
  h.apply(e, 400);
  TEST_ASSERT_EQUAL(20, e.limitKwh);
  TEST_ASSERT_EQUAL(80, e.limitPct);
}

static void test_other_loadpoint_drops_everything() {
  HeldWrites h;
  h.holdMode(2, 1, 0);
  h.holdLimit(90, true, 1, 0);
  EvccState other = polled(0, 50, 2);
  h.apply(other, 10);
  TEST_ASSERT_EQUAL(0, other.mode);
  h.settle(other, 10);
  TEST_ASSERT_EQUAL(-1, h.mode);
  TEST_ASSERT_EQUAL(-1, h.limit);
}

static void test_invalid_state_untouched() {
  HeldWrites h;
  h.holdMode(2, 1, 0);
  EvccState s;  // a failed poll
  s.loadpoint = 1;
  h.settle(s, 10);
  h.apply(s, 10);
  TEST_ASSERT_EQUAL(-1, s.mode);
  TEST_ASSERT_EQUAL(2, h.mode);
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_held_mode_shown_until_evcc_reports_it);
  RUN_TEST(test_held_mode_expires);
  RUN_TEST(test_dropped_mode_not_shown);
  RUN_TEST(test_held_limit_percent_and_kwh);
  RUN_TEST(test_other_loadpoint_drops_everything);
  RUN_TEST(test_invalid_state_untouched);
  return UNITY_END();
}
