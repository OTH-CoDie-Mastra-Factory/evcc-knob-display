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

static void test_normalize_strips_fragment() {
  TEST_ASSERT_EQUAL_STRING("http://host:7070", normalizeBaseUrl("http://host:7070/#/").c_str());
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

static void test_parse_wake_minutes_accepts_in_range() {
  uint16_t minutes = 0;
  TEST_ASSERT_TRUE(parseWakeMinutes("10", minutes));
  TEST_ASSERT_EQUAL_UINT16(10, minutes);
  TEST_ASSERT_TRUE(parseWakeMinutes("1", minutes));
  TEST_ASSERT_EQUAL_UINT16(1, minutes);
  TEST_ASSERT_TRUE(parseWakeMinutes("1440", minutes));
  TEST_ASSERT_EQUAL_UINT16(1440, minutes);
}

static void test_parse_wake_minutes_rejects_out_of_range() {
  uint16_t minutes = 42;
  TEST_ASSERT_FALSE(parseWakeMinutes("0", minutes));
  TEST_ASSERT_FALSE(parseWakeMinutes("1441", minutes));
  TEST_ASSERT_EQUAL_UINT16(42, minutes);  // unchanged on rejection
}

static void test_parse_wake_minutes_rejects_non_numeric() {
  uint16_t minutes = 42;
  TEST_ASSERT_FALSE(parseWakeMinutes("", minutes));
  TEST_ASSERT_FALSE(parseWakeMinutes("abc", minutes));
  TEST_ASSERT_FALSE(parseWakeMinutes("10m", minutes));
  TEST_ASSERT_FALSE(parseWakeMinutes("-5", minutes));
  TEST_ASSERT_EQUAL_UINT16(42, minutes);  // unchanged on rejection
}

static void test_default_mode_labels_are_german() {
  Config cfg;
  TEST_ASSERT_EQUAL_STRING("Aus", cfg.label[MODE_OFF].c_str());
  TEST_ASSERT_EQUAL_STRING("Smart", cfg.label[MODE_SMART].c_str());
  TEST_ASSERT_EQUAL_STRING("Schnell", cfg.label[MODE_NOW].c_str());
}

int main(int argc, char **argv) {
  UNITY_BEGIN();
  RUN_TEST(test_normalize_adds_scheme);
  RUN_TEST(test_normalize_keeps_https);
  RUN_TEST(test_normalize_trims_whitespace_and_trailing_slash);
  RUN_TEST(test_normalize_strips_multiple_trailing_slashes);
  RUN_TEST(test_normalize_strips_fragment);
  RUN_TEST(test_valid_loadpoint_bounds);
  RUN_TEST(test_parse_wake_minutes_accepts_in_range);
  RUN_TEST(test_parse_wake_minutes_rejects_out_of_range);
  RUN_TEST(test_parse_wake_minutes_rejects_non_numeric);
  RUN_TEST(test_default_mode_labels_are_german);
  return UNITY_END();
}
