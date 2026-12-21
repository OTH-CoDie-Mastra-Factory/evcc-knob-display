#include "evcc_client.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>

#include "evcc_parse.h"

namespace {

Config g_cfg;
SemaphoreHandle_t g_lock;
EvccState g_state;
volatile uint32_t g_version = 0;
volatile int g_pendingMode = -1;
volatile int g_pendingLimit = -1;
volatile bool g_pendingLimitSocKnown = true;
String g_authCookie;

String url(const char *path) { return String(g_cfg.evccUrl.c_str()) + path; }

void addAuth(HTTPClient &http) {
  if (!g_cfg.evccToken.empty())
    http.addHeader("Authorization", String("Bearer ") + g_cfg.evccToken.c_str());
  else if (g_authCookie.length() > 0)
    http.addHeader("Cookie", g_authCookie);
}

// Logs in with the configured password and remembers evcc's session cookie for later
// requests. Only relevant when no API token is configured.
bool login() {
  if (g_cfg.evccPass.empty()) return false;

  HTTPClient http;
  http.setTimeout(3000);
  if (!http.begin(url("/api/auth/login"))) return false;
  http.useHTTP10(true);

  const char *headerKeys[] = {"Set-Cookie"};
  http.collectHeaders(headerKeys, 1);
  http.addHeader("Content-Type", "application/json");

  JsonDocument body;
  body["password"] = g_cfg.evccPass;
  String payload;
  serializeJson(body, payload);

  int code = http.POST(payload);
  String cookie = http.header("Set-Cookie");
  http.end();

  int semi = cookie.indexOf(';');
  if (semi > 0) cookie = cookie.substring(0, semi);

  if (code == 200 && cookie.startsWith("auth=")) {
    g_authCookie = cookie;
    return true;
  }
  g_authCookie = "";
  return false;
}

// Builds the ArduinoJson filter so deserializeJson only keeps the fields parseEvccState
// needs -- matters on constrained RAM and keeps the client mirroring evcc_parse.cpp's shape.
void buildStateFilter(JsonDocument &filter) {
  for (JsonVariant root : {filter.to<JsonVariant>(), filter["result"].to<JsonVariant>()}) {
    root["pvPower"] = true;
    root["batterySoc"] = true;
    root["batteryPower"] = true;
    root["battery"]["soc"] = true;
    root["battery"]["power"] = true;
    root["homePower"] = true;
    root["gridPower"] = true;
    root["grid"]["power"] = true;
    JsonObject lp = root["loadpoints"].add<JsonObject>();
    lp["chargePower"] = true;
    lp["charging"] = true;
    lp["connected"] = true;
    lp["mode"] = true;
    lp["phasesActive"] = true;
    lp["vehicleSoc"] = true;
    lp["vehicleTitle"] = true;
    lp["limitSoc"] = true;
    lp["limitEnergy"] = true;
    lp["effectivePlanSoc"] = true;
    lp["planEnergy"] = true;
    lp["effectivePlanTime"] = true;
    lp["planTime"] = true;
  }
}

void publish(EvccState next) {
  next.updatedAt = millis();
  static bool wasOk = false;
  if (!next.error.empty()) {
    Serial.printf("evcc: %s (rssi %d)\n", next.error.c_str(), (int)WiFi.RSSI());
  } else if (!wasOk) {
    Serial.printf("evcc: ok (rssi %d)\n", (int)WiFi.RSSI());
  }
  wasOk = next.error.empty();
  xSemaphoreTake(g_lock, portMAX_DELAY);
  g_state = next;
  xSemaphoreGive(g_lock);
  g_version++;
}

void poll() {
  EvccState next;

  if (WiFi.status() != WL_CONNECTED) {
    next.error = "no WiFi";
    publish(next);
    return;
  }

  HTTPClient http;
  http.setTimeout(3000);
  // The forecast is ~90% of evcc's state (60+ KB) and unused here; downloading it on every
  // poll stalls the network stack. evcc versions without jq support ignore the parameter.
  if (!http.begin(url("/api/state?jq=del(.forecast)"))) {
    next.error = "invalid evcc URL";
    publish(next);
    return;
  }
  http.useHTTP10(true);
  addAuth(http);

  int code = http.GET();
  if (code != 200) {
    next.error = "HTTP " + std::to_string(code);
    http.end();
    publish(next);
    return;
  }

  JsonDocument filter;
  buildStateFilter(filter);

  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();

  if (err) {
    next.error = std::string("JSON: ") + err.c_str();
    publish(next);
    return;
  }

  publish(parseEvccState(doc, g_cfg));
}

// Sends the POST for a mode change; retries once after logging in if evcc rejects with 401.
bool postMode(int mode) {
  std::string path = modeRequestPath(g_cfg, mode);
  if (path.empty()) return false;

  for (int attempt = 0; attempt < 2; attempt++) {
    HTTPClient http;
    http.setTimeout(3000);
    if (!http.begin(url(path.c_str()))) return false;
    http.useHTTP10(true);
    addAuth(http);
    int code = http.POST("");
    http.end();

    if (code == 200) return true;
    if (code == 401 && attempt == 0 && g_cfg.evccToken.empty() && login()) continue;
    return false;
  }
  return false;
}

// Sends the POST for a SoC/energy limit change; retries once after logging in on a 401.
bool postLimit(int value, bool socKnown) {
  std::string path = limitRequestPath(g_cfg, value, socKnown);
  if (path.empty()) return false;

  for (int attempt = 0; attempt < 2; attempt++) {
    HTTPClient http;
    http.setTimeout(3000);
    if (!http.begin(url(path.c_str()))) return false;
    http.useHTTP10(true);
    addAuth(http);
    int code = http.POST("");
    http.end();

    if (code == 200) return true;
    if (code == 401 && attempt == 0 && g_cfg.evccToken.empty() && login()) continue;
    return false;
  }
  return false;
}

void task(void *) {
  for (;;) {
    int mode = g_pendingMode;
    if (mode >= 0) {
      g_pendingMode = -1;
      postMode(mode);
    }
    int limit = g_pendingLimit;
    if (limit >= 0) {
      g_pendingLimit = -1;
      postLimit(limit, g_pendingLimitSocKnown);
    }
    poll();
    vTaskDelay(pdMS_TO_TICKS(g_cfg.pollMs));
  }
}

}  // namespace

void evccClientBegin(const Config &cfg) {
  g_cfg = cfg;
  g_lock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(task, "evcc", 8192, nullptr, 1, nullptr, 1);
}

EvccState evccClientGet() {
  xSemaphoreTake(g_lock, portMAX_DELAY);
  EvccState copy = g_state;
  xSemaphoreGive(g_lock);
  return copy;
}

uint32_t evccClientVersion() { return g_version; }

void evccClientSetMode(int mode) { g_pendingMode = mode; }

void evccClientSetLimit(int value, bool socKnown) {
  g_pendingLimitSocKnown = socKnown;
  g_pendingLimit = value;
}
