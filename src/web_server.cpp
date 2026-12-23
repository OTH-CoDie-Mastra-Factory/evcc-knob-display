#include "ota_check.h"
#include "version.h"
#include "web_server.h"

#include <DNSServer.h>
#include <WebServer.h>

#include "mode_fsm.h"
#include "settings_store.h"
#include "setup_mode.h"

namespace {

WebServer g_server(80);
DNSServer g_dnsServer;
Config *g_cfg = nullptr;
volatile bool g_wakeLatch = false;
volatile bool g_sleepLatch = false;
bool g_setupMode = false;
volatile bool g_setupSavedLatch = false;
std::string g_setupError;

String renderPage(const std::string &error = "") {
  String html = "<!DOCTYPE html><html><head><title>evcc-knob-display</title></head><body>";
  html += "<h1>evcc-knob-display settings</h1>";
  if (!error.empty()) {
    html += "<p style=\"color:red\">" + String(error.c_str()) + "</p>";
  }
  html += "<form method=\"POST\" action=\"/settings\">";
  html += "<label>Wake duration (minutes, 1-1440): <input type=\"text\" name=\"wakeMinutes\" value=\"";
  html += String(g_cfg->wakeMinutes);
  html += "\"></label>";
  html += "<button type=\"submit\">Save</button>";
  html += "</form>";
  html += "<p>Firmware " FW_VERSION " (" FW_ENV ")";
  std::string ota = otaLastResult();
  if (!ota.empty()) html += String("<br>Last update check: ") + ota.c_str();
  html += "</p>";
  html += "<form method=\"POST\" action=\"/update\"><button type=\"submit\">Check for updates now</button></form>";
  html += "</body></html>";
  return html;
}

String renderSetupPage(const std::string &error = "") {
  String html = "<!DOCTYPE html><html><head><title>evcc-knob setup</title></head><body>";
  html += "<h1>evcc-knob-display setup</h1>";
  if (!error.empty()) {
    html += "<p style=\"color:red\">" + String(error.c_str()) + "</p>";
  }
  html += "<form method=\"POST\" action=\"/setup\">";
  html += "<label>WiFi network name: <input type=\"text\" name=\"ssid\" value=\"";
  html += String(g_cfg->wifiSsid.c_str());
  html += "\"></label><br>";
  html += "<label>WiFi password (leave blank to keep current): <input type=\"password\" name=\"wifiPass\"></label><br>";
  html += "<label>evcc URL: <input type=\"text\" name=\"evccUrl\" value=\"";
  html += String(g_cfg->evccUrl.c_str());
  html += "\"></label><br>";
  html += "<label>Loadpoint number: <input type=\"text\" name=\"loadpoint\" value=\"";
  html += String(g_cfg->loadpoint);
  html += "\"></label><br>";
  html += "<label>evcc password (leave blank to keep current): <input type=\"password\" name=\"evccPass\"></label><br>";
  html += "<label>evcc API token (leave blank to keep current): <input type=\"password\" name=\"evccToken\"></label><br>";
  html += "<button type=\"submit\">Save</button>";
  html += "</form>";
  html += "</body></html>";
  return html;
}

// WebServer uses the first handler registered for a path, so "/" is registered once and
// picks the page here instead of being re-registered when setup mode opens/closes.
void handleRoot() {
  g_server.send(200, "text/html", g_setupMode ? renderSetupPage(g_setupError) : renderPage());
}

void handleWake() {
  g_wakeLatch = true;
  g_server.send(200, "text/plain", "OK");
}

// Turns the display off now, as the timeout would (for testing /wake without waiting).
void handleSleep() {
  g_sleepLatch = true;
  g_server.send(200, "text/plain", "OK");
}

volatile bool g_updateCheckLatch = false;

// "Check for updates now": the check (and an install, if newer) runs in the background; reload the
// page later for its result.
void handleUpdateCheck() {
  g_updateCheckLatch = true;
  g_server.send(200, "text/html",
                "<!DOCTYPE html><html><body><p>Checking for updates. The result shows on "
                "<a href=\"/\">the settings page</a> in a few seconds.</p></body></html>");
}

void handleSettings() {
  std::string raw = g_server.arg("wakeMinutes").c_str();
  uint16_t minutes;
  if (!parseWakeMinutes(raw, minutes)) {
    g_server.send(400, "text/html", renderPage("Invalid wake duration: must be 1-1440 minutes"));
    return;
  }

  g_cfg->wakeMinutes = minutes;
  settingsStoreSave(*g_cfg);

  g_server.sendHeader("Location", "/");
  g_server.send(303);
}

void handleSetup() {
  if (!g_setupMode) {
    g_server.send(404, "text/plain", "Not found");
    return;
  }

  SetupFormInput in;
  in.ssid = g_server.arg("ssid").c_str();
  in.wifiPass = g_server.arg("wifiPass").c_str();
  in.evccUrl = g_server.arg("evccUrl").c_str();
  in.loadpoint = g_server.arg("loadpoint").c_str();
  in.evccPass = g_server.arg("evccPass").c_str();
  in.evccToken = g_server.arg("evccToken").c_str();

  Config merged;
  std::string error;
  if (!validateSetupForm(*g_cfg, in, merged, error)) {
    g_setupError = error;
    g_server.send(400, "text/html", renderSetupPage(error));
    return;
  }

  *g_cfg = merged;
  settingsStoreSave(*g_cfg);
  g_setupError.clear();
  g_setupSavedLatch = true;

  g_server.sendHeader("Location", "/");
  g_server.send(303);
}

// Most phones/laptops probe a handful of well-known URLs to detect a captive portal; redirect
// anything unknown to "/" so that probe opens the setup page automatically.
void handleCaptivePortalRedirect() {
  g_server.sendHeader("Location", "http://192.168.4.1/", true);
  g_server.send(302, "text/plain", "");
}

}  // namespace

void webServerBegin(Config &cfg) {
  g_cfg = &cfg;

  g_server.on("/", HTTP_GET, handleRoot);
  g_server.on("/wake", HTTP_GET, handleWake);
  g_server.on("/wake", HTTP_POST, handleWake);
  g_server.on("/sleep", HTTP_GET, handleSleep);
  g_server.on("/sleep", HTTP_POST, handleSleep);
  g_server.on("/settings", HTTP_POST, handleSettings);
  g_server.on("/update", HTTP_POST, handleUpdateCheck);
  g_server.on("/setup", HTTP_POST, handleSetup);
  g_server.begin();
}

void webServerHandle() {
  if (g_setupMode) g_dnsServer.processNextRequest();
  g_server.handleClient();
}

bool webServerTakeWake() {
  if (!g_wakeLatch) return false;
  g_wakeLatch = false;
  return true;
}

bool webServerTakeUpdateCheck() {
  if (!g_updateCheckLatch) return false;
  g_updateCheckLatch = false;
  return true;
}

bool webServerTakeSleep() {
  if (!g_sleepLatch) return false;
  g_sleepLatch = false;
  return true;
}

void webServerSetSetupMode(bool active) {
  if (active == g_setupMode) return;
  g_setupMode = active;

  if (active) {
    g_setupError.clear();
    g_server.onNotFound(handleCaptivePortalRedirect);
    g_dnsServer.start(53, "*", IPAddress(192, 168, 4, 1));
  } else {
    g_dnsServer.stop();
    g_server.onNotFound([]() { g_server.send(404, "text/plain", "Not found"); });
  }
}

bool webServerTakeSetupSaved() {
  if (!g_setupSavedLatch) return false;
  g_setupSavedLatch = false;
  return true;
}
