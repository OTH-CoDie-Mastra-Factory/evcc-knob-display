#include "evcc_client.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>

#include "evcc_parse.h"
#include "held_writes.h"

namespace {

Config g_cfg;
SemaphoreHandle_t g_lock;
EvccState g_state;
HeldWrites g_held;  // guarded by g_lock
volatile uint32_t g_version = 0;
volatile int g_pendingMode = -1;
volatile int g_pendingLimit = -1;
volatile bool g_pendingLimitSocKnown = true;
// Bumped on every write request: a poll that overlapped one may carry the old value.
volatile uint32_t g_writeSeq = 0;
volatile int g_pendingLoadpoint = -1;
TaskHandle_t g_task = nullptr;
// Grid price forecast for the Plan ring, fetched apart from the poll: it changes at most hourly.
PlanHour g_hours[PLAN_FORECAST_HOURS];
int g_hourCount = 0;
String g_authCookie;

String url(const char *path) { return String(g_cfg.evccUrl.c_str()) + path; }

void addAuth(HTTPClient &http) {
  if (!g_cfg.evccToken.empty())
    http.addHeader("Authorization", String("Bearer ") + g_cfg.evccToken.c_str());
  else if (g_authCookie.length() > 0)
    http.addHeader("Cookie", g_authCookie);
}

// POSTs cfg's password to /api/auth/login. Returns the HTTP code (< 0: no connection) and, on
// success, evcc's session cookie ("auth=...") in cookie.
int loginRequest(const Config &cfg, String &cookie) {
  cookie = "";
  HTTPClient http;
  http.setTimeout(3000);
  if (!http.begin(String(cfg.evccUrl.c_str()) + "/api/auth/login")) return -1;
  http.useHTTP10(true);

  const char *headerKeys[] = {"Set-Cookie"};
  http.collectHeaders(headerKeys, 1);
  http.addHeader("Content-Type", "application/json");

  JsonDocument body;
  body["password"] = cfg.evccPass;
  String payload;
  serializeJson(body, payload);

  int code = http.POST(payload);
  String setCookie = http.header("Set-Cookie");
  http.end();

  int semi = setCookie.indexOf(';');
  if (semi > 0) setCookie = setCookie.substring(0, semi);
  if (code == 200 && setCookie.startsWith("auth=")) cookie = setCookie;
  return code;
}

// Logs in with the configured password and remembers evcc's session cookie for later
// requests. Only relevant when no API token is configured.
bool login() {
  if (g_cfg.evccPass.empty()) return false;
  loginRequest(g_cfg, g_authCookie);
  return g_authCookie.length() > 0;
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
    lp["effectiveLimitSoc"] = true;
    lp["title"] = true;
    lp["limitEnergy"] = true;
    lp["effectivePlanSoc"] = true;
    lp["planEnergy"] = true;
    lp["effectivePlanTime"] = true;
    lp["planTime"] = true;
    lp["planProjectedStart"] = true;
    lp["planProjectedEnd"] = true;
  }
}

// "?jq=" value: evcc's jq expressions contain characters that are not allowed in a URL.
String urlencode(const char *s) {
  String out;
  for (; *s; s++) {
    char ch = *s;
    if (isalnum((unsigned char)ch) || strchr("-_.~", ch)) {
      out += ch;
    } else {
      char hex[4];
      snprintf(hex, sizeof hex, "%%%02X", (unsigned char)ch);
      out += hex;
    }
  }
  return out;
}

// Fetches the hourly grid price forecast (FORECAST_JQ). The filter keeps only an array, so an
// evcc without jq support (whole state as an object) leaves nothing behind.
bool fetchForecast() {
  uint32_t t0 = millis();
  HTTPClient http;
  http.setTimeout(3000);
  if (!http.begin(url((String("/api/state?jq=") + urlencode(FORECAST_JQ)).c_str()))) return false;
  http.useHTTP10(true);
  addAuth(http);
  int code = http.GET();
  JsonDocument filter;
  filter[0] = true;
  JsonDocument doc;
  bool ok = code == 200 &&
            !deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter)) &&
            doc.is<JsonArray>();
  http.end();
  Serial.printf("evcc: forecast http %d, %d hours, %lu ms\n", code, ok ? (int)doc.size() : 0,
                (unsigned long)(millis() - t0));
  if (!ok) return false;
  g_hourCount = parseForecastHours(doc, g_hours);
  return true;
}

void publish(EvccState next) {
  next.updatedAt = millis();
  // Prices from the last forecast, on every state, failed polls included: the Plan ring then
  // stays, dimmed, instead of vanishing. The plan window comes from the poll itself.
  for (int i = 0; i < g_hourCount; i++) next.planHours[i] = g_hours[i];
  next.planHourCount = g_hourCount;
  static bool wasOk = false;
  if (!next.error.empty()) {
    Serial.printf("evcc: %s (rssi %d)\n", next.error.c_str(), (int)WiFi.RSSI());
  } else if (!wasOk) {
    Serial.printf("evcc: ok (rssi %d)\n", (int)WiFi.RSSI());
  }
  wasOk = next.error.empty();
  static bool hadData = false;
  if (wasOk && !hadData) {
    hadData = true;
    Serial.printf("evcc: first data %lu ms after boot\n", (unsigned long)millis());
  }
  xSemaphoreTake(g_lock, portMAX_DELAY);
  g_held.settle(next, millis());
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

  uint32_t seqAtStart = g_writeSeq;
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

  // A write was requested while this poll ran: its result may predate the write and would
  // briefly undo the value the UI already shows. The next poll comes after the write.
  if (g_writeSeq != seqAtStart || g_pendingMode >= 0 || g_pendingLimit >= 0 || g_pendingLoadpoint > 0)
    return;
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
    int lp = g_pendingLoadpoint;
    if (lp > 0) {
      g_pendingLoadpoint = -1;
      g_cfg.loadpoint = (uint8_t)lp;
    }
    int mode = g_pendingMode;
    if (mode >= 0) {
      g_pendingMode = -1;
      if (!postMode(mode)) {
        xSemaphoreTake(g_lock, portMAX_DELAY);
        g_held.dropMode();  // not written: show evcc's value again
        xSemaphoreGive(g_lock);
      }
    }
    int limit = g_pendingLimit;
    if (limit >= 0) {
      g_pendingLimit = -1;
      if (!postLimit(limit, g_pendingLimitSocKnown)) {
        xSemaphoreTake(g_lock, portMAX_DELAY);
        g_held.dropLimit();
        xSemaphoreGive(g_lock);
      }
    }
    // Forecast every 5 minutes once the clock is set; after a failure again in 1 minute.
    static uint32_t forecastAt = 0, forecastWait = 0;
    if (WiFi.status() == WL_CONNECTED && time(nullptr) > 1700000000 &&
        (forecastAt == 0 || millis() - forecastAt > forecastWait)) {
      forecastWait = fetchForecast() ? 5 * 60 * 1000 : 60 * 1000;
      forecastAt = millis() | 1;
    }
    uint32_t pollAt = millis();
    poll();
    if (millis() - pollAt > 1000)
      Serial.printf("evcc: slow poll, %lu ms\n", (unsigned long)(millis() - pollAt));
    // Sleeps until the next poll, or until a write or loadpoint switch wakes it early.
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(g_cfg.pollMs));
  }
}

}  // namespace

void evccClientBegin(const Config &cfg) {
  g_cfg = cfg;
  g_lock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(task, "evcc", 8192, nullptr, 1, &g_task, 1);
}

EvccState evccClientGet() {
  xSemaphoreTake(g_lock, portMAX_DELAY);
  EvccState copy = g_state;
  g_held.apply(copy, millis());
  xSemaphoreGive(g_lock);
  return copy;
}

uint32_t evccClientVersion() { return g_version; }

void evccClientSetMode(int mode) {
  xSemaphoreTake(g_lock, portMAX_DELAY);
  g_held.holdMode(mode, g_cfg.loadpoint, millis());
  xSemaphoreGive(g_lock);
  g_writeSeq++;
  g_pendingMode = mode;
  if (g_task) xTaskNotifyGive(g_task);
}

void evccClientSetLimit(int value, bool socKnown) {
  xSemaphoreTake(g_lock, portMAX_DELAY);
  g_held.holdLimit(value, socKnown, g_cfg.loadpoint, millis());
  xSemaphoreGive(g_lock);
  g_writeSeq++;
  g_pendingLimitSocKnown = socKnown;
  g_pendingLimit = value;
  if (g_task) xTaskNotifyGive(g_task);
}

void evccClientSetLoadpoint(int loadpoint) {
  xSemaphoreTake(g_lock, portMAX_DELAY);
  g_held.dropAll();
  xSemaphoreGive(g_lock);
  g_writeSeq++;
  g_pendingLoadpoint = loadpoint;
  if (g_task) xTaskNotifyGive(g_task);
}

void evccProbe(const Config &cfg, EvccProbe &out) {
  out = EvccProbe();
  String base = cfg.evccUrl.c_str();

  HTTPClient http;
  http.setTimeout(5000);
  if (!http.begin(base + "/api/state?jq=del(.forecast)")) {
    out.httpCode = -1;
    return;
  }
  http.useHTTP10(true);
  out.httpCode = http.GET();
  if (out.httpCode == 200) {
    JsonDocument filter;
    for (JsonVariant root : {filter.to<JsonVariant>(), filter["result"].to<JsonVariant>()})
      root["loadpoints"].add<JsonObject>()["title"] = true;
    JsonDocument doc;
    if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) {
      JsonArray lps = doc["loadpoints"].is<JsonArray>() ? doc["loadpoints"].as<JsonArray>()
                                                         : doc["result"]["loadpoints"].as<JsonArray>();
      if (!lps.isNull()) {
        out.isEvcc = true;
        out.loadpoints = (int)lps.size();
        if (cfg.loadpoint >= 1 && cfg.loadpoint <= out.loadpoints)
          out.title = (const char *)(lps[cfg.loadpoint - 1]["title"] | "");
      }
    }
  }
  http.end();
  if (!out.isEvcc) return;

  if (!cfg.evccToken.empty()) {
    // evcc answers true/false: whether the request is authorized.
    HTTPClient auth;
    auth.setTimeout(3000);
    out.auth = EvccAuthCheck::UNKNOWN;
    if (auth.begin(base + "/api/auth/status")) {
      auth.addHeader("Authorization", String("Bearer ") + cfg.evccToken.c_str());
      if (auth.GET() == 200) {
        String body = auth.getString();
        body.trim();
        if (body == "true") out.auth = EvccAuthCheck::OK;
        else if (body == "false") out.auth = EvccAuthCheck::WRONG;
      }
      auth.end();
    }
  } else if (!cfg.evccPass.empty()) {
    String cookie;
    int code = loginRequest(cfg, cookie);
    out.auth = cookie.length() > 0 ? EvccAuthCheck::OK
               : code == 401       ? EvccAuthCheck::WRONG
                                   : EvccAuthCheck::UNKNOWN;
  }
}
