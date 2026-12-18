#include <unity.h>

#include "config.h"

void setUp() {}
void tearDown() {}

static void test_normalize_adds_scheme() {
  TEST_ASSERT_EQUAL_STRING("http://evcc.local:7070", normalizeBaseUrl("evcc.local:7070").c_str());
}

static void test_normalize_keeps_https() {
  TEST_ASSERT_EQUAL_STRING("https://evcc.example.com", normalizeBaseUrl("https://evcc.example.com/").c_str());
}

static void test_normalize_trims_whitespace_and_trailing_slash() {
  TEST_ASSERT_EQUAL_STRING("http://evcc.local", normalizeBaseUrl("  evcc.local/  ").c_str());
}

static void test_normalize_strips_multiple_trailing_slashes() {
  TEST_ASSERT_EQUAL_STRING("http://evcc.local:7070", normalizeBaseUrl("http://evcc.local:7070///").c_str());
}

static void test_valid_loadpoint_bounds() {
  Config cfg;
  cfg.loadpoint = 1;
  TEST_ASSERT_TRUE(isValidLoadpoint(cfg, 1));
  cfg.loadpoint = 2;
  TEST_ASSERT_FALSE(isValidLoadpoint(cfg, 1));
  cfg.loadpoint = 0;
  TEST_ASSERT_FALSE(isValidLoadpoint(cfg, 2));
}

int main(int argc, char **argv) {
  UNITY_BEGIN();
  RUN_TEST(test_normalize_adds_scheme);
  RUN_TEST(test_normalize_keeps_https);
  RUN_TEST(test_normalize_trims_whitespace_and_trailing_slash);
  RUN_TEST(test_normalize_strips_multiple_trailing_slashes);
  RUN_TEST(test_valid_loadpoint_bounds);
  return UNITY_END();
}
