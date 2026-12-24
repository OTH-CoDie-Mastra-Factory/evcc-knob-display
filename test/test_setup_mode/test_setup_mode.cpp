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

// --- "Verbindung testen" messages ---

static Config testCfg() {
  Config c;
  c.wifiSsid = "Heim";
  c.evccUrl = "http://192.168.1.10:7070";
  c.loadpoint = 1;
  return c;
}

static SetupTestResult evccOk(int loadpoints = 2, const char *title = "Carport") {
  SetupTestResult r;
  r.wifiConnected = true;
  r.evcc.httpCode = 200;
  r.evcc.isEvcc = true;
  r.evcc.loadpoints = loadpoints;
  r.evcc.title = title;
  return r;
}

static void test_message_wifi_not_found() {
  SetupTestResult r;
  r.wifiReason = 201;
  bool ok = true;
  std::string m = setupTestMessage(testCfg(), r, ok);
  TEST_ASSERT_FALSE(ok);
  TEST_ASSERT_TRUE(m.find("nicht gefunden") != std::string::npos);
  TEST_ASSERT_TRUE(m.find("„Heim“") != std::string::npos);
}

static void test_message_wifi_wrong_password() {
  for (int reason : {2, 15, 202, 204}) {
    SetupTestResult r;
    r.wifiReason = reason;
    bool ok = true;
    std::string m = setupTestMessage(testCfg(), r, ok);
    TEST_ASSERT_FALSE(ok);
    TEST_ASSERT_TRUE(m.find("WLAN-Passwort") != std::string::npos);
  }
}

static void test_message_wifi_other_reason_and_timeout() {
  SetupTestResult r;
  r.wifiReason = 39;
  bool ok = true;
  TEST_ASSERT_EQUAL_STRING("Keine Verbindung zum WLAN „Heim“ (Grund 39).",
                           setupTestMessage(testCfg(), r, ok).c_str());
  r.wifiReason = 0;
  TEST_ASSERT_EQUAL_STRING("Keine Verbindung zum WLAN „Heim“.", setupTestMessage(testCfg(), r, ok).c_str());
  TEST_ASSERT_FALSE(ok);
}

static void test_message_evcc_unreachable() {
  SetupTestResult r = evccOk();
  r.evcc.httpCode = -1;
  bool ok = true;
  std::string m = setupTestMessage(testCfg(), r, ok);
  TEST_ASSERT_FALSE(ok);
  TEST_ASSERT_TRUE(m.find("nicht erreichbar") != std::string::npos);
  TEST_ASSERT_TRUE(m.find("http://192.168.1.10:7070") != std::string::npos);
}

static void test_message_evcc_http_error_and_not_evcc() {
  SetupTestResult r = evccOk();
  r.evcc.httpCode = 404;
  bool ok = true;
  TEST_ASSERT_TRUE(setupTestMessage(testCfg(), r, ok).find("HTTP 404") != std::string::npos);
  r = evccOk();
  r.evcc.isEvcc = false;
  TEST_ASSERT_TRUE(setupTestMessage(testCfg(), r, ok).find("kein evcc") != std::string::npos);
  TEST_ASSERT_FALSE(ok);
}

static void test_message_loadpoint_missing() {
  Config c = testCfg();
  c.loadpoint = 3;
  bool ok = true;
  TEST_ASSERT_EQUAL_STRING("Ladepunkt 3 gibt es nicht – evcc hat 2.",
                           setupTestMessage(c, evccOk(2, ""), ok).c_str());
  TEST_ASSERT_EQUAL_STRING("Ladepunkt 3 gibt es nicht – evcc hat nur einen.",
                           setupTestMessage(c, evccOk(1, ""), ok).c_str());
  TEST_ASSERT_FALSE(ok);
}

static void test_message_wrong_password_and_token() {
  Config c = testCfg();
  SetupTestResult r = evccOk();
  r.evcc.auth = EvccAuthCheck::WRONG;
  bool ok = true;
  TEST_ASSERT_TRUE(setupTestMessage(c, r, ok).find("evcc-Passwort") != std::string::npos);
  c.evccToken = "t";
  TEST_ASSERT_TRUE(setupTestMessage(c, r, ok).find("API-Token") != std::string::npos);
  TEST_ASSERT_FALSE(ok);
}

static void test_message_all_ok() {
  bool ok = false;
  TEST_ASSERT_EQUAL_STRING("Alles ok: WLAN verbunden, evcc erreicht, Ladepunkt 1 „Carport“.",
                           setupTestMessage(testCfg(), evccOk(), ok).c_str());
  TEST_ASSERT_TRUE(ok);
  SetupTestResult r = evccOk();
  r.evcc.auth = EvccAuthCheck::UNKNOWN;
  TEST_ASSERT_TRUE(setupTestMessage(testCfg(), r, ok).find("nicht prüfen") != std::string::npos);
  TEST_ASSERT_TRUE(ok);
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
  RUN_TEST(test_message_wifi_not_found);
  RUN_TEST(test_message_wifi_wrong_password);
  RUN_TEST(test_message_wifi_other_reason_and_timeout);
  RUN_TEST(test_message_evcc_unreachable);
  RUN_TEST(test_message_evcc_http_error_and_not_evcc);
  RUN_TEST(test_message_loadpoint_missing);
  RUN_TEST(test_message_wrong_password_and_token);
  RUN_TEST(test_message_all_ok);
  return UNITY_END();
}
