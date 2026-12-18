#include "web_server.h"

#include <Preferences.h>
#include <WebServer.h>

#include "mode_fsm.h"

namespace {

constexpr char PREFS_NAMESPACE[] = "wakecfg";
constexpr char PREFS_KEY_WAKE_MINUTES[] = "wakeMin";

WebServer g_server(80);
Config *g_cfg = nullptr;
volatile bool g_wakeLatch = false;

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
  html += "</body></html>";
  return html;
}

void handleRoot() { g_server.send(200, "text/html", renderPage()); }

void handleWake() {
  g_wakeLatch = true;
  g_server.send(200, "text/plain", "OK");
}

void handleSettings() {
  std::string raw = g_server.arg("wakeMinutes").c_str();
  uint16_t minutes;
  if (!parseWakeMinutes(raw, minutes)) {
    g_server.send(400, "text/html", renderPage("Invalid wake duration: must be 1-1440 minutes"));
    return;
  }

  g_cfg->wakeMinutes = minutes;
  Preferences prefs;
  prefs.begin(PREFS_NAMESPACE, false);
  prefs.putUShort(PREFS_KEY_WAKE_MINUTES, minutes);
  prefs.end();

  g_server.sendHeader("Location", "/");
  g_server.send(303);
}

}  // namespace

void webServerBegin(Config &cfg) {
  g_cfg = &cfg;

  Preferences prefs;
  prefs.begin(PREFS_NAMESPACE, true);
  if (prefs.isKey(PREFS_KEY_WAKE_MINUTES)) {
    cfg.wakeMinutes = prefs.getUShort(PREFS_KEY_WAKE_MINUTES, cfg.wakeMinutes);
  }
  prefs.end();

  g_server.on("/", HTTP_GET, handleRoot);
  g_server.on("/wake", HTTP_GET, handleWake);
  g_server.on("/wake", HTTP_POST, handleWake);
  g_server.on("/settings", HTTP_POST, handleSettings);
  g_server.begin();
}

void webServerHandle() { g_server.handleClient(); }

bool webServerTakeWake() {
  if (!g_wakeLatch) return false;
  g_wakeLatch = false;
  return true;
}
