#include <unity.h>

#include "config.h"
#include "setup_mode.h"

void setUp() {}
void tearDown() {}

static void test_setup_ap_ssid_from_mac() {
  const uint8_t mac[6] = {0x24, 0x6F, 0x28, 0xAB, 0xCD, 0xEF};
  TEST_ASSERT_EQUAL_STRING("evcc-knob-cdef", setupApSsid(mac).c_str());
}

static void test_setup_ap_ssid_from_mac_leading_zero() {
  const uint8_t mac[6] = {0x00, 0x11, 0x22, 0x33, 0x04, 0x09};
  TEST_ASSERT_EQUAL_STRING("evcc-knob-0409", setupApSsid(mac).c_str());
}

static void test_parse_loadpoint_field_accepts_in_range() {
  uint8_t lp = 0;
  TEST_ASSERT_TRUE(parseLoadpointField("1", lp));
  TEST_ASSERT_EQUAL_UINT8(1, lp);
  TEST_ASSERT_TRUE(parseLoadpointField("255", lp));
  TEST_ASSERT_EQUAL_UINT8(255, lp);
}

static void test_parse_loadpoint_field_rejects_zero_and_out_of_range() {
  uint8_t lp = 42;
  TEST_ASSERT_FALSE(parseLoadpointField("0", lp));
  TEST_ASSERT_EQUAL_UINT8(42, lp);
  TEST_ASSERT_FALSE(parseLoadpointField("256", lp));
  TEST_ASSERT_EQUAL_UINT8(42, lp);
}

static void test_parse_loadpoint_field_rejects_non_numeric() {
  uint8_t lp = 42;
  TEST_ASSERT_FALSE(parseLoadpointField("", lp));
  TEST_ASSERT_FALSE(parseLoadpointField("abc", lp));
  TEST_ASSERT_FALSE(parseLoadpointField("-1", lp));
  TEST_ASSERT_EQUAL_UINT8(42, lp);
}

static Config existingConfig() {
  Config cfg;
  cfg.wifiSsid = "old-ssid";
  cfg.wifiPass = "old-wifi-pass";
  cfg.evccUrl = "http://old.local:7070";
  cfg.loadpoint = 2;
  cfg.evccPass = "old-evcc-pass";
  cfg.evccToken = "old-evcc-token";
  return cfg;
}

static void test_validate_setup_form_requires_ssid() {
  Config existing = existingConfig();
  SetupFormInput in;
  in.ssid = "";
  in.evccUrl = "evcc.local:7070";
  in.loadpoint = "1";
  Config out = existing;
  std::string error;
  TEST_ASSERT_FALSE(validateSetupForm(existing, in, out, error));
  TEST_ASSERT_FALSE(error.empty());
  TEST_ASSERT_EQUAL_STRING("old-ssid", out.wifiSsid.c_str());
}

static void test_validate_setup_form_requires_evcc_url() {
  Config existing = existingConfig();
  SetupFormInput in;
  in.ssid = "home";
  in.evccUrl = "   ";
  in.loadpoint = "1";
  Config out = existing;
  std::string error;
  TEST_ASSERT_FALSE(validateSetupForm(existing, in, out, error));
  TEST_ASSERT_EQUAL_STRING("http://old.local:7070", out.evccUrl.c_str());
}

static void test_validate_setup_form_normalizes_evcc_url() {
  Config existing = existingConfig();
  SetupFormInput in;
  in.ssid = "home";
  in.evccUrl = "evcc.local:7070";
  in.loadpoint = "1";
  Config out;
  std::string error;
  TEST_ASSERT_TRUE(validateSetupForm(existing, in, out, error));
  TEST_ASSERT_EQUAL_STRING("http://evcc.local:7070", out.evccUrl.c_str());
}

static void test_validate_setup_form_rejects_invalid_loadpoint() {
  Config existing = existingConfig();
  std::string error;
  Config out;

  SetupFormInput zeroInput;
  zeroInput.ssid = "home";
  zeroInput.evccUrl = "evcc.local:7070";
  zeroInput.loadpoint = "0";
  TEST_ASSERT_FALSE(validateSetupForm(existing, zeroInput, out, error));

  SetupFormInput nonNumericInput;
  nonNumericInput.ssid = "home";
  nonNumericInput.evccUrl = "evcc.local:7070";
  nonNumericInput.loadpoint = "abc";
  TEST_ASSERT_FALSE(validateSetupForm(existing, nonNumericInput, out, error));
}

static void test_validate_setup_form_keeps_wifi_password_when_empty() {
  Config existing = existingConfig();
  SetupFormInput in;
  in.ssid = "home";
  in.wifiPass = "";
  in.evccUrl = "evcc.local:7070";
  in.loadpoint = "1";
  Config out;
  std::string error;
  TEST_ASSERT_TRUE(validateSetupForm(existing, in, out, error));
  TEST_ASSERT_EQUAL_STRING("old-wifi-pass", out.wifiPass.c_str());
}

static void test_validate_setup_form_keeps_evcc_secrets_when_empty() {
  Config existing = existingConfig();
  SetupFormInput in;
  in.ssid = "home";
  in.evccUrl = "evcc.local:7070";
  in.loadpoint = "1";
  in.evccPass = "";
  in.evccToken = "";
  Config out;
  std::string error;
  TEST_ASSERT_TRUE(validateSetupForm(existing, in, out, error));
  TEST_ASSERT_EQUAL_STRING("old-evcc-pass", out.evccPass.c_str());
  TEST_ASSERT_EQUAL_STRING("old-evcc-token", out.evccToken.c_str());
}

static void test_validate_setup_form_overwrites_when_fields_provided() {
  Config existing = existingConfig();
  SetupFormInput in;
  in.ssid = "new-ssid";
  in.wifiPass = "new-wifi-pass";
  in.evccUrl = "evcc.example.com";
  in.loadpoint = "3";
  in.evccPass = "new-evcc-pass";
  in.evccToken = "new-evcc-token";
  Config out;
  std::string error;
  TEST_ASSERT_TRUE(validateSetupForm(existing, in, out, error));
  TEST_ASSERT_EQUAL_STRING("new-ssid", out.wifiSsid.c_str());
  TEST_ASSERT_EQUAL_STRING("new-wifi-pass", out.wifiPass.c_str());
  TEST_ASSERT_EQUAL_STRING("http://evcc.example.com", out.evccUrl.c_str());
  TEST_ASSERT_EQUAL_UINT8(3, out.loadpoint);
  TEST_ASSERT_EQUAL_STRING("new-evcc-pass", out.evccPass.c_str());
  TEST_ASSERT_EQUAL_STRING("new-evcc-token", out.evccToken.c_str());
}

static void test_validate_setup_form_changing_only_loadpoint_leaves_rest() {
  Config existing = existingConfig();
  SetupFormInput in;
  in.ssid = existing.wifiSsid;
  in.evccUrl = existing.evccUrl;
  in.loadpoint = "5";
  Config out;
  std::string error;
  TEST_ASSERT_TRUE(validateSetupForm(existing, in, out, error));
  TEST_ASSERT_EQUAL_UINT8(5, out.loadpoint);
  TEST_ASSERT_EQUAL_STRING("old-wifi-pass", out.wifiPass.c_str());
  TEST_ASSERT_EQUAL_STRING("old-evcc-pass", out.evccPass.c_str());
  TEST_ASSERT_EQUAL_STRING("old-evcc-token", out.evccToken.c_str());
}

static void test_should_enter_setup_mode_when_not_configured() {
  TEST_ASSERT_TRUE(shouldEnterSetupMode(false, true, 0));
  TEST_ASSERT_TRUE(shouldEnterSetupMode(false, false, 999999));
}

static void test_should_enter_setup_mode_after_wifi_timeout() {
  TEST_ASSERT_TRUE(shouldEnterSetupMode(true, false, 180001));
}

static void test_should_not_enter_setup_mode_before_wifi_timeout() {
  TEST_ASSERT_FALSE(shouldEnterSetupMode(true, false, 179999));
}

static void test_should_not_enter_setup_mode_when_connected() {
  TEST_ASSERT_FALSE(shouldEnterSetupMode(true, true, 999999));
}

static void test_button_held_long_enough() {
  TEST_ASSERT_FALSE(buttonHeldLongEnough(4999));
  TEST_ASSERT_TRUE(buttonHeldLongEnough(5001));
}

static void test_setup_mode_should_exit_after_idle_when_opened_by_button() {
  TEST_ASSERT_TRUE(setupModeShouldExit(false, 600001));
  TEST_ASSERT_FALSE(setupModeShouldExit(false, 599999));
}

static void test_setup_mode_should_not_exit_when_opened_because_unconfigured() {
  TEST_ASSERT_FALSE(setupModeShouldExit(true, 600001));
}

int main(int argc, char **argv) {
  UNITY_BEGIN();
  RUN_TEST(test_setup_ap_ssid_from_mac);
  RUN_TEST(test_setup_ap_ssid_from_mac_leading_zero);
  RUN_TEST(test_parse_loadpoint_field_accepts_in_range);
  RUN_TEST(test_parse_loadpoint_field_rejects_zero_and_out_of_range);
  RUN_TEST(test_parse_loadpoint_field_rejects_non_numeric);
  RUN_TEST(test_validate_setup_form_requires_ssid);
  RUN_TEST(test_validate_setup_form_requires_evcc_url);
  RUN_TEST(test_validate_setup_form_normalizes_evcc_url);
  RUN_TEST(test_validate_setup_form_rejects_invalid_loadpoint);
  RUN_TEST(test_validate_setup_form_keeps_wifi_password_when_empty);
  RUN_TEST(test_validate_setup_form_keeps_evcc_secrets_when_empty);
  RUN_TEST(test_validate_setup_form_overwrites_when_fields_provided);
  RUN_TEST(test_validate_setup_form_changing_only_loadpoint_leaves_rest);
  RUN_TEST(test_should_enter_setup_mode_when_not_configured);
  RUN_TEST(test_should_enter_setup_mode_after_wifi_timeout);
  RUN_TEST(test_should_not_enter_setup_mode_before_wifi_timeout);
  RUN_TEST(test_should_not_enter_setup_mode_when_connected);
  RUN_TEST(test_button_held_long_enough);
  RUN_TEST(test_setup_mode_should_exit_after_idle_when_opened_by_button);
  RUN_TEST(test_setup_mode_should_not_exit_when_opened_because_unconfigured);
  return UNITY_END();
}
