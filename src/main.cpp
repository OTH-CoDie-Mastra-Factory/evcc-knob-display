// Real firmware entry point for the Elecrow CrowPanel 1.28" knob display.
//
// Wiring: displayBegin() -> optional factory reset (hold button 10s at boot; erases NVS
// and always shows "Not configured" this cycle, deferring any secrets.h reimport to the
// next boot) -> knobBegin() -> settingsStoreBoot() (loads NVS settings, imports secrets.h
// once, or shows "Not configured") -> WiFi connect -> evccClientBegin() background
// polling task -> loop() reads the knob, drives the mode-select state machine, posts mode
// changes, and redraws the display.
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
#include "web_server.h"

namespace {

constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 20000;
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

void logConfigSummary(const Config &cfg) {
  Serial.printf("settings: ssid=%s evccUrl=%s loadpoint=%d evccPass=%s evccToken=%s\n",
                cfg.wifiSsid.c_str(), cfg.evccUrl.c_str(), cfg.loadpoint,
                redactSecret(cfg.evccPass).c_str(), redactSecret(cfg.evccToken).c_str());
}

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
  // compiled in: land on "Not configured" as unambiguous confirmation of the erase. A
  // reimport from secrets.h (if present) happens on the next boot, like a fresh device.
  g_configured = !factoryReset && settingsStoreBoot(cfg);
  if (!g_configured) {
    Serial.println("settings: not configured");
    displayRenderNotConfigured();
    return;
  }

  logConfigSummary(cfg);

  connectWifi();
  evccClientBegin(cfg);
  webServerBegin(cfg);

  lastActivity = millis();
  wakeAt = millis() - wakeHoldMs(cfg.wakeMinutes);  // hold inactive until an explicit wake
}

void loop() {
  if (!g_configured) {
    delay(100);
    return;
  }

  uint32_t now = millis();

  webServerHandle();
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
