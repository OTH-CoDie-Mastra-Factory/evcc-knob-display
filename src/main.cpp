// Firmware entry point, shared by all target boards.
//
// Wiring: displayBegin() -> optional factory reset (hold button 10s at boot; erases NVS
// and always enters setup mode this cycle, deferring any secrets.h reimport to the next
// boot) -> knobBegin() -> settingsStoreBoot() (loads NVS settings, imports secrets.h once,
// or leaves cfg unconfigured) -> webServerBegin() -> either setup mode (captive portal, no
// stored settings) or normal operation (WiFi connect -> evccClientBegin() background
// polling task + uiScreensBegin()). loop() drives the knob/screen-nav state machine (via
// ui_screens), the display, and -- in normal operation -- watches for the conditions that
// reopen setup mode (WiFi failing for 3 minutes, or the knob button held 5 seconds).
#include <Arduino.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <lvgl.h>

#include "config.h"
#include "display.h"
#include "evcc_client.h"
#include "evcc_state.h"
#include "haptics.h"
#include "ota_check.h"
#include "ota_logic.h"
#include "knob.h"
#include "mode_fsm.h"
#include "settings_codec.h"
#include "settings_store.h"
#include "backlight_fade.h"
#include "setup_mode.h"
#include "ui_screens.h"
#include "version.h"
#include "web_server.h"

namespace {

constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 20000;
constexpr uint32_t WIFI_SETUP_TIMEOUT_MS = 180000;   // 3 minutes of failed WiFi -> setup mode
constexpr uint32_t WIFI_FAILED_SCREEN_MS = 5000;
constexpr uint32_t BUTTON_HOLD_SETUP_MS = 5000;
constexpr uint32_t SETUP_IDLE_TIMEOUT_MS = 600000;  // 10 minutes
constexpr uint32_t FACTORY_RESET_HOLD_MS = 10000;

Config cfg;
uint32_t lastActivity = 0;
OtaSchedule otaSchedule;  // update checks (issue #8)
bool evccDataSeen = false;  // since boot: a freshly installed version is confirmed once WiFi and this work
std::string otaNotice;      // what the screen's notice shows for the update, to set it only on change
uint32_t wakeAt = 0;  // millis() of the last explicit wake (HTTP /wake or knob-while-asleep)
uint32_t lastEvccVersion = 0;
bool displayAsleep = false;
bool g_configured = false;
bool evccStarted = false;
bool uiStarted = false;

bool setupActive = false;
bool setupOpenedBecauseUnconfigured = false;
uint32_t setupEnteredAt = 0;
uint32_t wifiRetryStartedAt = 0;  // 0 = currently connected / not tracking a failure
uint32_t buttonDownAt = 0;        // 0 = button currently up

void logConfigSummary(const Config &cfg) {
  Serial.printf("settings: ssid=%s evccUrl=%s loadpoint=%d evccPass=%s evccToken=%s\n",
                cfg.wifiSsid.c_str(), cfg.evccUrl.c_str(), cfg.loadpoint,
                redactSecret(cfg.evccPass).c_str(), redactSecret(cfg.evccToken).c_str());
}

// Blocking connect attempt, same as a fresh boot. Leaves WiFi auto-reconnecting in the
// background on failure/timeout.
void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());
  // Network time for the Plan ring's hours and its now-dot; keeps the Central European TZ.
  sntp_set_time_sync_notification_cb(
      [](struct timeval *) { Serial.printf("clock: set by NTP at %lu ms\n", (unsigned long)millis()); });
  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org");
  Serial.printf("WiFi: connecting to %s...\n", cfg.wifiSsid.c_str());

  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_CONNECT_TIMEOUT_MS) {
    delay(250);
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi: connected, IP %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("WiFi: connect timed out, will keep retrying in the background");
    WiFi.setAutoReconnect(true);
  }
}

void startNetworkServices() {
  if (evccStarted) return;
  evccClientBegin(cfg);
  evccStarted = true;
}

void startUi() {
  if (uiStarted) return;
  uiScreensBegin(cfg);
  uiStarted = true;
}

void enterSetupMode(bool becauseUnconfigured) {
  setupActive = true;
  setupOpenedBecauseUnconfigured = becauseUnconfigured;
  setupEnteredAt = millis();
  buttonDownAt = 0;
  knobTakeSteps();  // drop any rotation that accumulated just before entering
  knobTakePress();  // drop the press that triggered/accompanied entry

  uint8_t mac[6];
  WiFi.macAddress(mac);
  std::string ssid = setupApSsid(mac);

  // Keep retrying the stored WiFi credentials in the background (if any) while the setup
  // AP is open, so the device reconnects on its own once the router/WiFi is back.
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(ssid.c_str());

  webServerSetSetupMode(true);
  displayRenderSetupMode(ssid);
  Serial.printf("setup: captive portal open, AP ssid=%s\n", ssid.c_str());
}

void exitSetupMode() {
  setupActive = false;
  webServerSetSetupMode(false);
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  knobTakeSteps();
  knobTakePress();
  Serial.println("setup: captive portal closed");
}

// Runs while the captive portal is open: watches for a saved setup form and the idle
// timeout. Returns once there's nothing else to do this iteration.
void handleSetupModeLoop(uint32_t now) {
  if (webServerTakeSetupSaved()) {
    exitSetupMode();
    connectWifi();

    if (WiFi.status() == WL_CONNECTED) {
      wifiRetryStartedAt = 0;
      g_configured = true;
      startNetworkServices();
      startUi();
      lastActivity = now;
      wakeAt = now - wakeHoldMs(cfg.wakeMinutes);
    } else {
      displayRenderWifiFailed();
      delay(WIFI_FAILED_SCREEN_MS);
      enterSetupMode(false);
    }
    return;
  }

  if (!setupOpenedBecauseUnconfigured && !webServerSetupTestRunning() &&
      WiFi.status() == WL_CONNECTED) {
    // Stored WiFi reconnected in the background while setup was open for a WiFi failure
    // or a manual long-press -- no need to keep the portal open.
    wifiRetryStartedAt = 0;
    exitSetupMode();
    return;
  }

  if (setupModeShouldExit(setupOpenedBecauseUnconfigured, now - setupEnteredAt,
                          SETUP_IDLE_TIMEOUT_MS)) {
    exitSetupMode();
  }
}

BacklightFade backlightFade;
bool backlightFading = false;
bool fadingToSleep = false;

void fadeBacklight(uint16_t toPermille, uint32_t forMs, uint32_t now) {
  backlightFade.start(backlightFade.level(now), toPermille, forMs, now);
  backlightFading = true;
}

// Writes the fade's level while one runs; at the end of a fade-out the screen turns black.
void backlightTick(uint32_t now) {
  if (!backlightFading) return;
  backlightSetPermille(backlightFade.level(now));
  if (!backlightFade.done(now)) return;
  backlightFading = false;
  if (fadingToSleep) {
    fadingToSleep = false;
    uiScreensCoverBlack();
  }
}

void wakeDisplay(uint32_t now, const char *why) {
  if (displayAsleep) Serial.printf("display: wake (%s) at %lu ms\n", why, (unsigned long)now);
  displayAsleep = false;
  fadingToSleep = false;
  uiScreensSetAsleep(false);
  fadeBacklight((uint16_t)cfg.brightness * 10, BACKLIGHT_FADE_IN_MS, now);
  wakeAt = now;
}

void sleepDisplay(uint32_t now, const char *why) {
  Serial.printf("display: sleep (%s) at %lu ms\n", why, (unsigned long)now);
  displayAsleep = true;
  fadingToSleep = true;
  uiScreensSetAsleep(true);
  fadeBacklight(0, BACKLIGHT_FADE_OUT_MS, now);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("evcc-knob-display: boot, version " FW_VERSION " (" FW_ENV ")");
  // Plan times from evcc are UTC; shown in Central European time, as in andig/evcc-knob.
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();

  displayBegin(cfg);
  hapticsBegin();  // on the touch I2C bus, started by displayBegin()

  bool factoryReset = knobFactoryResetHeld(FACTORY_RESET_HOLD_MS);
  if (factoryReset) {
    Serial.println("settings: factory reset held at boot, erasing stored settings");
    settingsStoreReset();
  }
  knobBegin();

  // Skip settingsStoreBoot() this cycle after a factory reset, even if secrets.h is
  // compiled in: land in setup mode as unambiguous confirmation of the erase. A reimport
  // from secrets.h (if present) happens on the next boot, like a fresh device.
  g_configured = !factoryReset && settingsStoreBoot(cfg);

  // Starts the network stack; opening the web server's socket before this aborts.
  WiFi.mode(WIFI_STA);
  // Mains-powered: modem sleep only adds latency and dropped connections.
  WiFi.setSleep(false);
  WiFi.onEvent(
      [](WiFiEvent_t, WiFiEventInfo_t info) {
        Serial.printf("WiFi: disconnected, reason %d, rssi %d\n",
                      (int)info.wifi_sta_disconnected.reason, (int)info.wifi_sta_disconnected.rssi);
      },
      ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  // Join the strongest mesh point; the default fast scan takes the first one it finds.
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.onEvent(
      [](WiFiEvent_t, WiFiEventInfo_t info) {
#if defined(BOARD_ELECROW_2P1)
        // At full transmit power this board stays joined but stalls for seconds and loses
        // packets (measured on hardware); 11 dBm is reliable. Reapplied on every join.
        WiFi.setTxPower(WIFI_POWER_11dBm);
#endif
        Serial.printf("WiFi: joined channel %d, tx power %d (x0.25 dBm)\n",
                      (int)info.wifi_sta_connected.channel, (int)WiFi.getTxPower());
      },
      ARDUINO_EVENT_WIFI_STA_CONNECTED);
  webServerBegin(cfg);

  if (!g_configured) {
    Serial.println("settings: not configured");
    enterSetupMode(true);
    return;
  }

  logConfigSummary(cfg);
  otaBootBegin();

  connectWifi();
  wifiRetryStartedAt = WiFi.status() == WL_CONNECTED ? 0 : millis();
  startNetworkServices();
  startUi();
  uiScreensShowNotice(FW_VERSION, 4000);

  lastActivity = millis();
  otaSchedule.begin(millis());
  wakeAt = millis() - wakeHoldMs(cfg.wakeMinutes);  // hold inactive until an explicit wake
}

void loop() {
  uint32_t now = millis();

  webServerHandle();

  if (setupActive) {
    handleSetupModeLoop(now);
    lv_timer_handler();
    delay(10);
    return;
  }

  if (!g_configured) {
    lv_timer_handler();
    delay(100);
    return;
  }

  bool buttonDown = knobButtonIsDown();
  if (buttonDown && buttonDownAt == 0) {
    buttonDownAt = now;
  } else if (!buttonDown) {
    buttonDownAt = 0;
  }
  if (buttonDown && buttonHeldLongEnough(now - buttonDownAt, BUTTON_HOLD_SETUP_MS)) {
    enterSetupMode(false);
    delay(10);
    return;
  }

  bool wifiConnected = WiFi.status() == WL_CONNECTED;
  // Update check: a minute after boot, then every 6 h, never right after knob or touch input. A
  // check that falls due offline waits for WiFi.
  if (wifiConnected && !setupActive && otaSchedule.due(now, now - lastActivity) && otaCheckStart())
    otaSchedule.checked(now);
  if (webServerTakeUpdateCheck() && wifiConnected && otaCheckStart()) otaSchedule.checked(now);
  if (otaBootTick(now, wifiConnected, evccDataSeen)) uiScreensShowNotice("Updated to " FW_VERSION, 8000);
  OtaStatus ota = otaStatus();
  std::string notice;
  if (ota.phase == OTA_DOWNLOADING) notice = "Update " + ota.version + ": " + std::to_string(ota.percent) + " %";
  if (ota.phase == OTA_READY) notice = "Restarting for " + ota.version;
  if (notice != otaNotice) {
    // An update's notice stays until it is done; a failed download just clears it.
    if (!notice.empty() || otaNotice.size()) uiScreensShowNotice(notice.c_str());
    otaNotice = notice;
  }
  if (ota.phase == OTA_READY && otaMayRestart(now - lastActivity)) {
    Serial.printf("ota: restarting into %s\n", ota.version.c_str());
    lv_timer_handler();
    delay(500);
    ESP.restart();
  }
  if (wifiConnected) {
    wifiRetryStartedAt = 0;
  } else if (wifiRetryStartedAt == 0) {
    wifiRetryStartedAt = now;
  }
  if (shouldEnterSetupMode(true, wifiConnected, now - wifiRetryStartedAt, WIFI_SETUP_TIMEOUT_MS)) {
    enterSetupMode(false);
    delay(10);
    return;
  }

  if (webServerTakeWake()) {
    wakeDisplay(now, "/wake");
  }
  if (webServerTakeSleep() && !displayAsleep) sleepDisplay(now, "/sleep");

  int steps = knobTakeSteps();
  bool pressed = knobTakePress();
  uint32_t pressDurationMs = pressed ? knobTakePressDurationMs() : 0;

  EvccState state = evccClientGet();
  if (state.valid) evccDataSeen = true;

  if (steps != 0) {
    lastActivity = now;
    if (displayAsleep) {
      // First input after sleep just wakes the display, it doesn't act on the turn.
      wakeDisplay(now, "knob");
    } else {
      int dir = steps > 0 ? 1 : -1;
      for (int i = 0; i < abs(steps); i++) {
        uiScreensHandleRotate(dir);
      }
    }
  }

  if (pressed) {
    lastActivity = now;
    if (displayAsleep) {
      wakeDisplay(now, "button");
    } else {
      uiScreensHandlePress(true, pressDurationMs);
    }
  }

  // Touch counts as activity too: LVGL tracks the last input on any input device.
  if (lv_display_get_inactive_time(nullptr) < 50) {
    lastActivity = now;
    if (displayAsleep) wakeDisplay(now, "touch");
  }

  uiScreensTick();
  backlightTick(now);

  lv_timer_handler();

  bool wakeHeld = wakeHoldActive(wakeAt, now, wakeHoldMs(cfg.wakeMinutes));
  if (!displayAsleep && !wakeHeld && displayShouldSleep(lastActivity, now, cfg.timeoutS)) {
    sleepDisplay(now, "timeout");
  }

  int loadpoint;
  if (uiScreensTakeLoadpointChange(loadpoint)) {
    cfg.loadpoint = (uint8_t)loadpoint;
    settingsStoreSave(cfg);
    evccClientSetLoadpoint(loadpoint);
  }

  bool stateChanged = evccClientVersion() != lastEvccVersion;
  if (stateChanged) {
    lastEvccVersion = evccClientVersion();
    uiScreensSetState(state, cfg);
  }

  delay(10);
}
