#include <ArduinoJson.h>
#include <unity.h>

#include "ota_logic.h"

void setUp() {}
void tearDown() {}

static const char *SHA = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

static OtaManifest manifest(const char *version, uint32_t size = 2000000) {
  OtaManifest m;
  m.version = version;
  m.url = "https://example.org/firmware.bin";
  m.sha256 = SHA;
  m.size = size;
  return m;
}

// Rule 1: only strictly newer releases are installed (issue #8)
static void test_newer_release_updates() {
  TEST_ASSERT_EQUAL(OTA_UPDATE, otaDecide("1.2.0", manifest("1.3.0"), 3342336));
}
static void test_same_release_does_nothing() {
  TEST_ASSERT_EQUAL(OTA_UP_TO_DATE, otaDecide("1.3.0", manifest("1.3.0"), 3342336));
}
static void test_older_release_is_no_downgrade() {
  TEST_ASSERT_EQUAL(OTA_UP_TO_DATE, otaDecide("1.3.0", manifest("1.2.9"), 3342336));
}
static void test_versions_compare_numerically() {
  TEST_ASSERT_EQUAL(OTA_UPDATE, otaDecide("1.9.0", manifest("1.10.0"), 3342336));
  TEST_ASSERT_EQUAL(OTA_UPDATE, otaDecide("1.9.9", manifest("2.0.0"), 3342336));
}
// Rule 2: an image larger than the update slot is not downloaded
static void test_too_large_image_is_not_started() {
  TEST_ASSERT_EQUAL(OTA_TOO_LARGE, otaDecide("1.2.0", manifest("1.3.0", 3342337), 3342336));
  TEST_ASSERT_EQUAL(OTA_UPDATE, otaDecide("1.2.0", manifest("1.3.0", 3342336), 3342336));
}
static void test_dev_build_never_updates() {
  TEST_ASSERT_EQUAL(OTA_DEV_BUILD, otaDecide("dev", manifest("9.9.9"), 3342336));
}

// Rule 6: a version that was rolled back is not installed again; a newer one is
static void test_rolled_back_version_is_not_reinstalled() {
  TEST_ASSERT_EQUAL(OTA_REJECTED, otaDecide("1.2.0", manifest("1.3.0"), 3342336, "1.3.0"));
  TEST_ASSERT_EQUAL(OTA_UPDATE, otaDecide("1.2.0", manifest("1.3.1"), 3342336, "1.3.0"));
  TEST_ASSERT_EQUAL(OTA_UPDATE, otaDecide("1.2.0", manifest("1.3.0"), 3342336, ""));
}
static void test_new_version_must_reach_wifi_and_evcc_in_five_minutes() {
  TEST_ASSERT_EQUAL(OTA_HEALTH_WAIT, otaHealth(10000, false, false));
  TEST_ASSERT_EQUAL(OTA_HEALTH_WAIT, otaHealth(OTA_HEALTH_TIMEOUT_MS - 1, true, false));
  TEST_ASSERT_EQUAL(OTA_HEALTH_GOOD, otaHealth(20000, true, true));
  TEST_ASSERT_EQUAL(OTA_HEALTH_ROLLBACK, otaHealth(OTA_HEALTH_TIMEOUT_MS, true, false));
  TEST_ASSERT_EQUAL(OTA_HEALTH_ROLLBACK, otaHealth(OTA_HEALTH_TIMEOUT_MS, false, true));
}
static void test_boot_outcome_after_an_install() {
  TEST_ASSERT_EQUAL(OTA_BOOT_NORMAL, otaBootOutcome("1.2.0", ""));
  TEST_ASSERT_EQUAL(OTA_BOOT_UPDATED, otaBootOutcome("1.3.0", "1.3.0"));
  TEST_ASSERT_EQUAL(OTA_BOOT_ROLLED_BACK, otaBootOutcome("1.2.0", "1.3.0"));
}
// Rule 4: the restart after an install waits until the knob has been left alone for a minute
static void test_restart_waits_for_a_quiet_minute() {
  TEST_ASSERT_FALSE(otaMayRestart(59999));
  TEST_ASSERT_TRUE(otaMayRestart(60000));
}
// Rule 2: the digest is compared as lowercase hex, like the manifest's sha256
static void test_digest_hex_and_percent() {
  const uint8_t d[] = {0x00, 0x9f, 0xa0, 0xff};
  TEST_ASSERT_EQUAL_STRING("009fa0ff", toHex(d, 4).c_str());
  TEST_ASSERT_EQUAL(0, otaPercent(0, 0));
  TEST_ASSERT_EQUAL(42, otaPercent(42, 100));
  TEST_ASSERT_EQUAL(99, otaPercent(1999999, 2000000));
  TEST_ASSERT_EQUAL(100, otaPercent(2000001, 2000000));
}

static void test_semver_parsing() {
  Semver v;
  TEST_ASSERT_TRUE(parseSemver("v1.10.3", v));
  TEST_ASSERT_EQUAL(1, v.major);
  TEST_ASSERT_EQUAL(10, v.minor);
  TEST_ASSERT_EQUAL(3, v.patch);
  for (const char *bad : {"dev", "", "1.3", "1.3.0-rc1", "1.3.0.1", "a.b.c", "1..3", "-1.2.3", "1.2.3 "})
    TEST_ASSERT_FALSE_MESSAGE(parseSemver(bad, v), bad);
  TEST_ASSERT_FALSE(parseSemver(nullptr, v));
}

static bool parse(const char *json, OtaManifest &m, std::string &err) {
  JsonDocument doc;
  deserializeJson(doc, json);
  return parseOtaManifest(doc, m, err);
}

static void test_valid_manifest_parses() {
  OtaManifest m;
  std::string err;
  TEST_ASSERT_TRUE(parse(R"({"version":"1.3.0","url":"https://github.com/x/releases/download/v1.3.0/firmware-a.bin",
    "sha256":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef","size":1923456})", m, err));
  TEST_ASSERT_EQUAL_STRING("1.3.0", m.version.c_str());
  TEST_ASSERT_EQUAL_UINT32(1923456, m.size);
}

// Rule 3: a broken manifest is a failed check, not a crash
static void test_invalid_manifests_are_rejected() {
  OtaManifest m;
  std::string err;
  TEST_ASSERT_FALSE(parse("not json", m, err));
  TEST_ASSERT_FALSE(parse("[1,2]", m, err));
  TEST_ASSERT_FALSE(parse(R"({"version":"dev","url":"https://a","sha256":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef","size":1})", m, err));
  TEST_ASSERT_FALSE(parse(R"({"version":"1.3.0","url":"http://a","sha256":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef","size":1})", m, err));
  TEST_ASSERT_FALSE(parse(R"({"version":"1.3.0","url":"https://a","sha256":"0123456789ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef","size":1})", m, err));
  TEST_ASSERT_FALSE(parse(R"({"version":"1.3.0","url":"https://a","sha256":"abc","size":1})", m, err));
  TEST_ASSERT_FALSE(parse(R"({"version":"1.3.0","url":"https://a","sha256":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef","size":0})", m, err));
  TEST_ASSERT_FALSE(parse(R"({"version":"1.3.0","url":"https://a","sha256":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"})", m, err));
  TEST_ASSERT_TRUE(err.size() > 0);
}

static void test_manifest_url_per_board() {
  TEST_ASSERT_EQUAL_STRING(
      "https://github.com/o/r/releases/latest/download/manifest-esp32s3-knob-1p8.json",
      otaManifestUrl("o/r", "esp32s3-knob-1p8").c_str());
}

static void test_first_check_one_minute_after_boot() {
  OtaSchedule s;
  s.begin(1000);
  TEST_ASSERT_FALSE(s.due(1000 + 59999, 1000000));
  TEST_ASSERT_TRUE(s.due(1000 + 60000, 1000000));
}
static void test_then_every_six_hours() {
  OtaSchedule s;
  s.begin(0);
  s.checked(60000);
  TEST_ASSERT_FALSE(s.due(60000 + OtaSchedule::INTERVAL_MS - 1, 1000000));
  TEST_ASSERT_TRUE(s.due(60000 + OtaSchedule::INTERVAL_MS, 1000000));
}
// Rule 4: updates don't interrupt someone using the knob
static void test_recent_input_postpones_by_five_minutes() {
  OtaSchedule s;
  s.begin(0);
  TEST_ASSERT_FALSE(s.due(60000, 30000));  // knob turned 30 s ago
  TEST_ASSERT_FALSE(s.due(60000 + OtaSchedule::POSTPONE_MS - 1, 1000000));
  TEST_ASSERT_TRUE(s.due(60000 + OtaSchedule::POSTPONE_MS, 1000000));
}
static void test_schedule_survives_millis_wraparound() {
  OtaSchedule s;
  s.begin(0xFFFFFFFFu - 1000);  // due 59 s after the wrap
  TEST_ASSERT_FALSE(s.due(0xFFFFFFFFu, 1000000));
  TEST_ASSERT_FALSE(s.due(58000, 1000000));
  TEST_ASSERT_TRUE(s.due(59000, 1000000));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_newer_release_updates);
  RUN_TEST(test_same_release_does_nothing);
  RUN_TEST(test_older_release_is_no_downgrade);
  RUN_TEST(test_versions_compare_numerically);
  RUN_TEST(test_too_large_image_is_not_started);
  RUN_TEST(test_dev_build_never_updates);
  RUN_TEST(test_rolled_back_version_is_not_reinstalled);
  RUN_TEST(test_new_version_must_reach_wifi_and_evcc_in_five_minutes);
  RUN_TEST(test_boot_outcome_after_an_install);
  RUN_TEST(test_restart_waits_for_a_quiet_minute);
  RUN_TEST(test_digest_hex_and_percent);
  RUN_TEST(test_semver_parsing);
  RUN_TEST(test_valid_manifest_parses);
  RUN_TEST(test_invalid_manifests_are_rejected);
  RUN_TEST(test_manifest_url_per_board);
  RUN_TEST(test_first_check_one_minute_after_boot);
  RUN_TEST(test_then_every_six_hours);
  RUN_TEST(test_recent_input_postpones_by_five_minutes);
  RUN_TEST(test_schedule_survives_millis_wraparound);
  return UNITY_END();
}
