#include "ota_check.h"
#include "version.h"
#include "web_server.h"

#include <DNSServer.h>
#include <WiFi.h>
#include <algorithm>
#include <cstring>
#include <WebServer.h>
#include <lvgl.h>

#include "bmp.h"
#include "evcc_client.h"
#include "mode_fsm.h"
#include "settings_store.h"
#include "setup_mode.h"
#include "web_fonts.h"

namespace {

WebServer g_server(80);
DNSServer g_dnsServer;
Config *g_cfg = nullptr;
volatile bool g_wakeLatch = false;
volatile bool g_sleepLatch = false;
bool g_setupMode = false;
volatile bool g_setupSavedLatch = false;
std::string g_setupError;

// The look of evcc's web UI (assets/css/app.css): Montserrat, grey page, white round boxes,
// uppercase bold headings, green primary buttons; dark when the phone or computer is dark.
const char STYLE_CSS[] = R"CSS(
@font-face{font-family:Montserrat;src:url(/font/medium.woff2) format("woff2");font-weight:normal}
@font-face{font-family:Montserrat;src:url(/font/bold.woff2) format("woff2");font-weight:bold}
:root{--bg:#f3f3f7;--box:#fff;--text:#28293e;--muted:#93949e;--line:rgba(0,0,0,.05);
--input:#fff;--input-line:#dee2e6;--primary:#0ba631;--primary-hover:#076f20;--danger:#fc440f;color-scheme:light dark}
@media (prefers-color-scheme:dark){:root{--bg:#010322;--box:#151630;--text:#fff;--muted:#b5b6c3;
--line:rgba(255,255,255,.08);--input:#151630;--input-line:#28293e;--primary:#0fde41;--primary-hover:#0ba631}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--text);font:14px/1.5 Montserrat,system-ui,-apple-system,"Segoe UI",Roboto,"Helvetica Neue",Arial,sans-serif}
main{max-width:36rem;margin:0 auto;padding:1.5rem 1rem 3rem}
h1{font-size:1.25rem;font-weight:bold;margin:.5rem 0 1.5rem}
h2{font-size:1.25rem;font-weight:bold;text-transform:uppercase;margin:0 0 1rem}
.box{background:var(--box);border:1px solid var(--line);border-radius:1rem;padding:1rem;margin-bottom:1.5rem}
label{display:block;margin-bottom:1rem}
label span{display:block;margin-bottom:.25rem}
small,.muted{color:var(--muted)}
input{width:100%;font:inherit;font-size:1rem;color:var(--text);background:var(--input);border:1px solid var(--input-line);border-radius:.375rem;padding:.375rem .75rem}
input:focus{outline:2px solid var(--primary);outline-offset:1px}
button{font:inherit;font-weight:bold;color:var(--bg);background:var(--primary);border:1px solid var(--primary);border-radius:.375rem;padding:.375rem .75rem;cursor:pointer}
button:hover{background:var(--primary-hover);border-color:var(--primary-hover)}
button.outline{color:var(--primary);background:transparent}
button.outline:hover{color:var(--primary-hover);background:transparent}
a{color:var(--primary)}a:hover{color:var(--primary-hover)}
.error{color:var(--danger);font-weight:bold}
.ok{color:var(--primary);font-weight:bold}
.actions{display:flex;flex-wrap:wrap;gap:.5rem;align-items:center}
button:disabled{opacity:.5;cursor:default}
.pw{position:relative;display:block}.pw input{padding-right:2.5rem}
.eye{position:absolute;right:.25rem;top:50%;transform:translateY(-50%);display:flex;padding:.25rem;color:var(--muted);background:none;border:0}
.eye:hover,.eye.on{color:var(--primary);background:none}
dl{display:grid;grid-template-columns:auto 1fr;gap:.25rem 1rem;margin:0 0 1rem}dt{color:var(--muted)}dd{margin:0}
)CSS";

// Text for an HTML attribute value or element body (SSIDs and URLs may contain " < &).
String esc(const std::string &raw) {
  String out;
  for (char c : raw) {
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '"') out += "&quot;";
    else out += c;
  }
  return out;
}

String pageStart(const char *title) {
  String html = "<!DOCTYPE html><html lang=\"de\"><head><meta charset=\"utf-8\">"
                "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                "<link rel=\"stylesheet\" href=\"/style.css\"><title>";
  html += title;
  html += "</title></head><body><main>";
  return html;
}

const char PAGE_END[] = "</main></body></html>";

String field(const char *label, const char *name, const char *type, const String &value,
             const char *hint = nullptr, const char *extra = "") {
  String html = "<label><span>";
  html += label;
  if (hint) html += String(" <small>") + hint + "</small>";
  bool pw = strcmp(type, "password") == 0;
  html += pw ? "</span><span class=\"pw\"><input type=\"" : "</span><input type=\"";
  html += type;
  html += "\" name=\"";
  html += name;
  html += "\" value=\"";
  html += value;
  html += "\" ";
  html += extra;
  html += ">";
  if (pw)
    html += "<button type=\"button\" class=\"eye\" aria-label=\"Passwort anzeigen\" "
            "onclick=\"var i=this.previousElementSibling;i.type=i.type=='password'?'text':'password';"
            "this.classList.toggle('on')\"><svg width=\"20\" height=\"20\" viewBox=\"0 0 24 24\" "
            "fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\" stroke-linecap=\"round\">"
            "<path d=\"M1 12s4-7 11-7 11 7 11 7-4 7-11 7S1 12 1 12z\"/><circle cx=\"12\" cy=\"12\" r=\"3\"/>"
            "</svg></button></span>";
  html += "</label>";
  return html;
}

String renderPage(const std::string &error = "") {
  String html = pageStart("evcc-knob-display");
  html += "<h1>evcc-knob-display</h1>";
  html += "<section class=\"box\"><h2>Anzeige</h2>";
  if (!error.empty()) html += "<p class=\"error\">" + esc(error) + "</p>";
  html += "<form method=\"POST\" action=\"/settings\">";
  html += field("Anzeige an nach Aufwecken", "wakeMinutes", "number", String(g_cfg->wakeMinutes), "Minuten, 1–1440",
                "min=\"1\" max=\"1440\" inputmode=\"numeric\" required");
  html += "<button type=\"submit\">Speichern</button></form></section>";
  html += "<section class=\"box\"><h2>Firmware</h2><dl><dt>Version</dt><dd>" FW_VERSION "</dd>"
          "<dt>Board</dt><dd>" FW_ENV "</dd>";
  std::string ota = otaLastResult();
  if (!ota.empty()) html += "<dt>Letzte Update-Prüfung</dt><dd>" + esc(ota) + "</dd>";
  html += "</dl><form method=\"POST\" action=\"/update\">"
          "<button class=\"outline\" type=\"submit\">Jetzt nach Updates suchen</button></form></section>";
  html += PAGE_END;
  return html;
}

// "Verbindung testen": joins the entered WiFi, then checks evcc, in a task of its own; the page
// polls GET /test. The setup WiFi (AP) stays up throughout, but moves to the router's channel when
// the device joins, so the phone may drop off for a few seconds.
const char TEST_JS[] = R"JS(
var f=document.forms[0],tb=document.getElementById('tb'),sb=document.getElementById('sb'),
t=document.getElementById('test'),ap=f.dataset.ap;
function show(m,c){t.textContent=m;t.className=c}
function wait(ms){return new Promise(function(r){setTimeout(r,ms)})}
tb.onclick=async function(){
tb.disabled=sb.disabled=true;show('Test startet …','muted');
try{var r=await fetch('/test',{method:'POST',body:new URLSearchParams(new FormData(f))});
if(!r.ok){show((await r.json()).msg,'error');tb.disabled=sb.disabled=false;return}}catch(e){}
var lost=0;
for(;;){await wait(1000);
try{var s=await (await fetch('/test',{cache:'no-store'})).json();lost=0;
if(!s.running){show(s.msg,s.ok?'ok':'error');break}show(s.msg,'muted')}
catch(e){if(++lost>45){show('Keine Antwort vom Gerät. Ist das Handy noch mit dem WLAN '+ap+' verbunden?','error');break}
show('Verbindung zum Gerät kurz weg – falls nötig das Handy wieder mit dem WLAN '+ap+' verbinden …','muted')}}
tb.disabled=sb.disabled=false}
)JS";

SemaphoreHandle_t g_testLock = nullptr;
volatile bool g_testRunning = false;
bool g_testOk = false;
std::string g_testMsg;
Config g_testCfg;
volatile int g_testWifiReason = 0;

void setTestStatus(bool running, bool ok, const std::string &msg) {
  xSemaphoreTake(g_testLock, portMAX_DELAY);
  g_testOk = ok;
  g_testMsg = msg;
  g_testRunning = running;
  xSemaphoreGive(g_testLock);
}

void testTask(void *) {
  const Config &c = g_testCfg;
  SetupTestResult r;
  setTestStatus(true, false, "WLAN „" + c.wifiSsid + "“ wird verbunden …");

  WiFi.disconnect(false, false);
  delay(300);
  g_testWifiReason = 0;
  wifi_event_id_t ev = WiFi.onEvent(
      [](WiFiEvent_t, WiFiEventInfo_t info) { g_testWifiReason = info.wifi_sta_disconnected.reason; },
      ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.begin(c.wifiSsid.c_str(), c.wifiPass.c_str());
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(250);
  WiFi.removeEvent(ev);
  r.wifiConnected = WiFi.status() == WL_CONNECTED;
  r.wifiReason = g_testWifiReason;
  Serial.printf("setup test: WiFi %s, reason %d\n", r.wifiConnected ? "ok" : "failed", r.wifiReason);

  if (r.wifiConnected) {
    setTestStatus(true, false, "WLAN ok, evcc wird geprüft …");
    evccProbe(c, r.evcc);
    Serial.printf("setup test: evcc HTTP %d, loadpoints %d\n", r.evcc.httpCode, r.evcc.loadpoints);
  }

  // Back to the stored WiFi (setup mode keeps retrying it), or none on a new device.
  if (c.wifiSsid != g_cfg->wifiSsid || c.wifiPass != g_cfg->wifiPass || !r.wifiConnected) {
    WiFi.disconnect(false, false);
    if (!g_cfg->wifiSsid.empty()) WiFi.begin(g_cfg->wifiSsid.c_str(), g_cfg->wifiPass.c_str());
  }

  bool ok = false;
  std::string msg = setupTestMessage(c, r, ok);
  setTestStatus(false, ok, msg);
  vTaskDelete(nullptr);
}

String jsonString(const std::string &raw) {
  String out = "\"";
  for (char c : raw) {
    if (c == '"' || c == '\\') out += '\\';
    if ((unsigned char)c >= 0x20) out += c;
  }
  return out + "\"";
}

String apSsid() { return WiFi.softAPSSID(); }

String renderSetupPage(const std::string &error = "") {
  String html = pageStart("evcc-knob-display einrichten");
  html += "<h1>evcc-knob-display einrichten</h1>";
  html += "<form method=\"POST\" action=\"/setup\" data-ap=\"" + esc(apSsid().c_str()) + "\">";
  if (!error.empty()) html += "<p class=\"error\">" + esc(error) + "</p>";
  html += "<section class=\"box\"><h2>WLAN</h2>";
  html += field("WLAN-Name", "ssid", "text", esc(g_cfg->wifiSsid), nullptr, "autocapitalize=\"off\"");
  const char *keep = g_cfg->wifiPass.empty() ? nullptr : "leer lassen = bisheriges behalten";
  html += field("Passwort", "wifiPass", "password", "", keep);
  html += "</section><section class=\"box\"><h2>evcc</h2>";
  html += field("evcc-Adresse", "evccUrl", "url", esc(g_cfg->evccUrl), nullptr,
                "placeholder=\"http://evcc.local:7070\" autocapitalize=\"off\"");
  html += field("Ladepunkt-Nummer", "loadpoint", "number", String(g_cfg->loadpoint), nullptr,
                "min=\"1\" inputmode=\"numeric\"");
  html += field("Passwort", "evccPass", "password", "",
                g_cfg->evccPass.empty() ? "falls evcc eines hat" : "leer lassen = bisheriges behalten");
  html += field("API-Token", "evccToken", "password", "",
                g_cfg->evccToken.empty() ? "statt Passwort, falls verwendet" : "leer lassen = bisheriges behalten");
  html += "</section><div class=\"actions\"><button type=\"button\" class=\"outline\" id=\"tb\">"
          "Verbindung testen</button><button type=\"submit\" id=\"sb\">Speichern</button></div>"
          "<p id=\"test\"></p></form><script>";
  html += TEST_JS;
  html += "</script>";
  html += PAGE_END;
  return html;
}

// POST /test: starts the connection test with the form as entered (blank passwords mean the
// stored ones, as for saving). Saves nothing.
void handleTestStart() {
  if (!g_setupMode) {
    g_server.send(404, "text/plain", "Not found");
    return;
  }
  if (g_testRunning) {
    g_server.send(200, "application/json", "{\"running\":true}");
    return;
  }
  SetupFormInput in;
  in.ssid = g_server.arg("ssid").c_str();
  in.wifiPass = g_server.arg("wifiPass").c_str();
  in.evccUrl = g_server.arg("evccUrl").c_str();
  in.loadpoint = g_server.arg("loadpoint").c_str();
  in.evccPass = g_server.arg("evccPass").c_str();
  in.evccToken = g_server.arg("evccToken").c_str();
  std::string error;
  if (!validateSetupForm(*g_cfg, in, g_testCfg, error)) {
    g_server.send(400, "application/json", "{\"msg\":" + jsonString(error) + "}");
    return;
  }
  if (!g_testLock) g_testLock = xSemaphoreCreateMutex();
  setTestStatus(true, false, "Test startet …");
  if (xTaskCreatePinnedToCore(testTask, "setuptest", 8192, nullptr, 1, nullptr, 1) != pdPASS) {
    setTestStatus(false, false, "Test konnte nicht starten");
  }
  g_server.send(200, "application/json", "{\"running\":true}");
}

// GET /test: the test's progress or result.
void handleTestStatus() {
  if (!g_testLock) {
    g_server.send(200, "application/json", "{\"running\":false,\"ok\":false,\"msg\":\"\"}");
    return;
  }
  xSemaphoreTake(g_testLock, portMAX_DELAY);
  String json = String("{\"running\":") + (g_testRunning ? "true" : "false") +
                ",\"ok\":" + (g_testOk ? "true" : "false") + ",\"msg\":" + jsonString(g_testMsg) + "}";
  xSemaphoreGive(g_testLock);
  g_server.sendHeader("Cache-Control", "no-store");
  g_server.send(200, "application/json", json);
}

void handleStyle() {
  g_server.sendHeader("Cache-Control", "max-age=86400");
  g_server.send_P(200, "text/css", STYLE_CSS, sizeof(STYLE_CSS) - 1);
}

void sendFont(const uint8_t *data, size_t len) {
  g_server.sendHeader("Cache-Control", "max-age=31536000, immutable");
  g_server.send_P(200, "font/woff2", (const char *)data, len);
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
  String html = pageStart("evcc-knob-display update");
  html += "<h1>evcc-knob-display</h1><section class=\"box\"><h2>Update</h2>"
          "<p>Es wird nach Updates gesucht. Das Ergebnis steht in ein paar Sekunden auf der "
          "<a href=\"/\">Einstellungsseite</a>.</p></section>";
  html += PAGE_END;
  g_server.send(200, "text/html", html);
}

// GET /screenshot: what the display shows right now, as a BMP (for docs and bug reports). Renders
// the active screen and the top layer (page dots, notices, the black sleep cover) into PSRAM and
// streams them blended, a few rows at a time. Runs in loop(), like all LVGL calls.
void handleScreenshot() {
  lv_draw_buf_t *screen = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_ARGB8888);
  lv_draw_buf_t *top = screen ? lv_snapshot_take(lv_layer_top(), LV_COLOR_FORMAT_ARGB8888) : nullptr;
  constexpr int ROWS = 8;
  int w = screen ? screen->header.w : 0, h = screen ? screen->header.h : 0;
  uint8_t *rows = screen ? (uint8_t *)malloc(bmpRowSize(w) * ROWS) : nullptr;
  if (!screen || !rows) {
    if (screen) lv_draw_buf_destroy(screen);
    if (top) lv_draw_buf_destroy(top);
    g_server.send(503, "text/plain", "Not enough memory for a screenshot");
    return;
  }
  if (top && (top->header.w != w || top->header.h != h)) {
    lv_draw_buf_destroy(top);
    top = nullptr;
  }
  uint8_t header[BMP_HEADER_SIZE];
  bmpHeader(w, h, header);
  g_server.sendHeader("Cache-Control", "no-store");
  g_server.sendHeader("Content-Disposition", "inline; filename=\"evcc-knob.bmp\"");
  g_server.setContentLength(bmpFileSize(w, h));
  g_server.send(200, "image/bmp", "");
  g_server.sendContent((const char *)header, sizeof(header));
  for (int y = 0; y < h; y += ROWS) {
    int n = std::min(ROWS, h - y);
    for (int i = 0; i < n; i++) {
      const uint8_t *s = screen->data + (size_t)(y + i) * screen->header.stride;
      const uint8_t *t = top ? top->data + (size_t)(y + i) * top->header.stride : nullptr;
      bmpRow(s, t, w, rows + bmpRowSize(w) * i);
    }
    g_server.sendContent((const char *)rows, bmpRowSize(w) * n);
  }
  free(rows);
  lv_draw_buf_destroy(screen);
  if (top) lv_draw_buf_destroy(top);
}

void handleSettings() {
  std::string raw = g_server.arg("wakeMinutes").c_str();
  uint16_t minutes;
  if (!parseWakeMinutes(raw, minutes)) {
    g_server.send(400, "text/html", renderPage("Ungültige Dauer: 1 bis 1440 Minuten"));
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
  if (g_testRunning) {
    g_server.send(409, "text/html", renderSetupPage("Der Verbindungstest läuft noch, bitte kurz warten"));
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
  g_server.on("/style.css", HTTP_GET, handleStyle);
  g_server.on("/font/medium.woff2", HTTP_GET, []() { sendFont(WEB_FONT_MEDIUM, WEB_FONT_MEDIUM_LEN); });
  g_server.on("/font/bold.woff2", HTTP_GET, []() { sendFont(WEB_FONT_BOLD, WEB_FONT_BOLD_LEN); });
  g_server.on("/wake", HTTP_GET, handleWake);
  g_server.on("/wake", HTTP_POST, handleWake);
  g_server.on("/sleep", HTTP_GET, handleSleep);
  g_server.on("/sleep", HTTP_POST, handleSleep);
  g_server.on("/settings", HTTP_POST, handleSettings);
  g_server.on("/update", HTTP_POST, handleUpdateCheck);
  g_server.on("/screenshot", HTTP_GET, handleScreenshot);
  g_server.on("/setup", HTTP_POST, handleSetup);
  g_server.on("/test", HTTP_POST, handleTestStart);
  g_server.on("/test", HTTP_GET, handleTestStatus);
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

bool webServerSetupTestRunning() { return g_testRunning; }

bool webServerTakeSetupSaved() {
  if (!g_setupSavedLatch) return false;
  g_setupSavedLatch = false;
  return true;
}
