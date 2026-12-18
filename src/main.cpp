// Real firmware entry point for the Elecrow CrowPanel 1.28" knob display.
//
// Wiring: displayBegin() -> optional factory reset (hold button 10s at boot; erases NVS
// and always enters setup mode this cycle, deferring any secrets.h reimport to the next
// boot) -> knobBegin() -> settingsStoreBoot() (loads NVS settings, imports secrets.h once,
// or leaves cfg unconfigured) -> webServerBegin() -> either setup mode (captive portal, no
// stored settings) or normal operation (WiFi connect -> evccClientBegin() background
// polling task). loop() drives the knob/mode-select state machine, the display, and -- in
// normal operation -- watches for the conditions that reopen setup mode (WiFi failing for
// 3 minutes, or the knob button held 5 seconds).
#include <Arduino.h>
#include <WiFi.h>

#include "config.h"
#include "display.h"
#include "evcc_client.h"
#include "evcc_state.h"
#include "knob.h"
#include "mode_fsm.h"
#include "settings_codec.h"
#include "settings_store.h"
#include "setup_mode.h"
#include "web_server.h"

namespace {

constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 20000;
constexpr uint32_t WIFI_SETUP_TIMEOUT_MS = 180000;   // 3 minutes of failed WiFi -> setup mode
constexpr uint32_t WIFI_FAILED_SCREEN_MS = 5000;
constexpr uint32_t BUTTON_HOLD_SETUP_MS = 5000;
constexpr uint32_t SETUP_IDLE_TIMEOUT_MS = 600000;  // 10 minutes
constexpr uint32_t RENDER_INTERVAL_MS = 500;
constexpr uint32_t ANIM_INTERVAL_MS = 400;
constexpr uint32_t FACTORY_RESET_HOLD_MS = 10000;

Config cfg;
UiState ui;
uint32_t lastActivity = 0;
uint32_t wakeAt = 0;  // millis() of the last explicit wake (HTTP /wake or knob-while-asleep)
uint32_t lastRenderMs = 0;
uint32_t lastAnimMs = 0;
uint32_t lastEvccVersion = 0;
bool displayAsleep = false;
bool g_configured = false;
bool evccStarted = false;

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
      lastActivity = now;
      wakeAt = now - wakeHoldMs(cfg.wakeMinutes);
    } else {
      displayRenderWifiFailed();
      delay(WIFI_FAILED_SCREEN_MS);
      enterSetupMode(false);
    }
    return;
  }

  if (!setupOpenedBecauseUnconfigured && WiFi.status() == WL_CONNECTED) {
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

// Applies a confirmed mode change: posts it to evcc and clears the pending selection.
void confirmPendingMode() {
  if (ui.pending < 0) return;
  evccClientSetMode(ui.pending);
  ui.pending = -1;
}

void wakeDisplay(uint32_t now) {
  displayAsleep = false;
  backlightSet(cfg.brightness);
  wakeAt = now;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("evcc-knob-display: boot (elecrow-knob-128)");

  displayBegin(cfg);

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

  webServerBegin(cfg);

  if (!g_configured) {
    Serial.println("settings: not configured");
    enterSetupMode(true);
    return;
  }

  logConfigSummary(cfg);

  connectWifi();
  wifiRetryStartedAt = WiFi.status() == WL_CONNECTED ? 0 : millis();
  startNetworkServices();

  lastActivity = millis();
  wakeAt = millis() - wakeHoldMs(cfg.wakeMinutes);  // hold inactive until an explicit wake
}

void loop() {
  uint32_t now = millis();

  webServerHandle();

  if (setupActive) {
    handleSetupModeLoop(now);
    delay(10);
    return;
  }

  if (!g_configured) {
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
    wakeDisplay(now);
  }

  int steps = knobTakeSteps();
  bool pressed = knobTakePress();

  EvccState state = evccClientGet();

  if (steps != 0) {
    lastActivity = now;
    if (displayAsleep) {
      // First input after sleep just wakes the display, it doesn't act on the turn.
      wakeDisplay(now);
    } else {
      int from = ui.pending >= 0 ? ui.pending : (state.mode >= 0 ? state.mode : MODE_OFF);
      int dir = steps > 0 ? 1 : -1;
      for (int i = 0; i < abs(steps); i++) {
        from = nextMode(from, dir, cfg);
      }
      ui.pending = from;
      ui.pendingAt = now;
    }
  }

  if (pressed) {
    lastActivity = now;
    if (displayAsleep) {
      wakeDisplay(now);
    } else {
      confirmPendingMode();
    }
  }

  if (ui.pending >= 0 && pendingExpired(ui.pendingAt, now)) {
    ui.pending = -1;
  }

  bool wakeHeld = wakeHoldActive(wakeAt, now, wakeHoldMs(cfg.wakeMinutes));
  if (!displayAsleep && !wakeHeld && displayShouldSleep(lastActivity, now, cfg.timeoutS)) {
    displayAsleep = true;
    backlightSet(0);
  }

  if (!displayAsleep && now - lastAnimMs >= ANIM_INTERVAL_MS) {
    lastAnimMs = now;
    if (isAnimationActive(state, cfg)) {
      ui.animStep = nextAnimStep(ui.animStep, 8);
    }
  }

  bool stateChanged = evccClientVersion() != lastEvccVersion;
  if (!displayAsleep && (stateChanged || now - lastRenderMs >= RENDER_INTERVAL_MS)) {
    lastRenderMs = now;
    lastEvccVersion = evccClientVersion();
    displayRender(state, ui, cfg);
  }

  delay(10);
}
