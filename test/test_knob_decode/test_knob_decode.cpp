#include <unity.h>

#include "knob_decode.h"

void setUp() {}
void tearDown() {}

static void test_quadrature_counts_both_edges_of_a() {
  // Clockwise: B equals A after each change; one step per edge, rising and falling.
  TEST_ASSERT_EQUAL(1, quadratureStep(0, 1, 1));
  TEST_ASSERT_EQUAL(1, quadratureStep(1, 0, 0));
  TEST_ASSERT_EQUAL(-1, quadratureStep(0, 1, 0));
  TEST_ASSERT_EQUAL(-1, quadratureStep(1, 0, 1));
  TEST_ASSERT_EQUAL(0, quadratureStep(1, 1, 0));
}

// Feeds `ms` samples of one line state and returns the detents counted.
static int feed(PulseKnob &k, bool cw, bool ccw, int ms) {
  int sum = 0;
  for (int i = 0; i < ms; i++) sum += k.sample(cw, ccw);
  return sum;
}

static void test_pulse_knob_counts_one_detent_per_pulse() {
  PulseKnob k;
  TEST_ASSERT_EQUAL(0, feed(k, true, true, 5));
  TEST_ASSERT_EQUAL(1, feed(k, false, true, 20));  // GPIO8 low: clockwise
  TEST_ASSERT_EQUAL(0, feed(k, true, true, 5));
  TEST_ASSERT_EQUAL(-1, feed(k, true, false, 20));  // GPIO7 low: counter-clockwise
  TEST_ASSERT_EQUAL(0, feed(k, true, true, 5));
}

static void test_pulse_knob_ignores_ringing_and_both_low() {
  PulseKnob k;
  feed(k, true, true, 5);
  // Ringing edge: one-sample glitches don't count.
  TEST_ASSERT_EQUAL(0, feed(k, false, true, 1));
  TEST_ASSERT_EQUAL(0, feed(k, true, true, 1));
  // One pulse that dips to both-low and back counts once.
  int n = feed(k, false, true, 5) + feed(k, false, false, 5) + feed(k, false, true, 5);
  TEST_ASSERT_EQUAL(1, n);
  TEST_ASSERT_EQUAL(0, feed(k, true, true, 5));
  // A second pulse after idle counts again.
  TEST_ASSERT_EQUAL(1, feed(k, false, true, 5));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_quadrature_counts_both_edges_of_a);
  RUN_TEST(test_pulse_knob_counts_one_detent_per_pulse);
  RUN_TEST(test_pulse_knob_ignores_ringing_and_both_low);
  return UNITY_END();
}
