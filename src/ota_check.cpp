#include "ota_check.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <esp_ota_ops.h>

#include "ota_logic.h"
#include "version.h"

namespace {

volatile bool g_running = false;
SemaphoreHandle_t g_lock = nullptr;
std::string g_last;

void setResult(const std::string &text) {
  Serial.printf("ota: %s\n", text.c_str());
  xSemaphoreTake(g_lock, portMAX_DELAY);
  g_last = text;
  xSemaphoreGive(g_lock);
}

void check() {
  std::string url = otaManifestUrl(FW_REPO, FW_ENV);
  NetworkClientSecure tls;
  tls.useBuiltinCACertBundle();  // verifies github.com and its download host
  HTTPClient http;
  http.setTimeout(10000);
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);  // releases/latest -> objects.githubusercontent.com
  if (!http.begin(tls, url.c_str())) {
    setResult("check failed: bad URL");
    return;
  }
  int code = http.GET();
  String body = code == 200 ? http.getString() : String();
  http.end();
  if (code != 200) {
    setResult("check failed: HTTP " + std::to_string(code));
    return;
  }
  JsonDocument doc;
  OtaManifest manifest;
  std::string error;
  if (deserializeJson(doc, body.c_str()) || !parseOtaManifest(doc, manifest, error)) {
    setResult("check failed: " + (error.empty() ? std::string("manifest is not JSON") : error));
    return;
  }
  const esp_partition_t *slot = esp_ota_get_next_update_partition(nullptr);
  uint32_t slotSize = slot ? slot->size : 0;
  switch (otaDecide(FW_VERSION, manifest, slotSize)) {
    case OTA_UP_TO_DATE:
      setResult("up to date (" FW_VERSION ", latest " + manifest.version + ")");
      break;
    case OTA_UPDATE:
      setResult("update available: " FW_VERSION " -> " + manifest.version + " (install comes with PR B)");
      break;
    case OTA_TOO_LARGE:
      setResult(manifest.version + " is larger than the update slot (" + std::to_string(manifest.size) +
                " > " + std::to_string(slotSize) + " bytes), not installed");
      break;
    case OTA_DEV_BUILD:
      setResult("dev build, not updating (latest release " + manifest.version + ")");
      break;
  }
}

void task(void *) {
  check();
  g_running = false;
  vTaskDelete(nullptr);
}

}  // namespace

bool otaCheckStart() {
  if (g_running) return false;
  if (!g_lock) g_lock = xSemaphoreCreateMutex();
  g_running = true;
  // TLS needs a deeper stack than the evcc poll; the task ends after the check.
  if (xTaskCreatePinnedToCore(task, "ota", 12288, nullptr, 1, nullptr, 1) != pdPASS) {
    g_running = false;
    return false;
  }
  return true;
}

std::string otaLastResult() {
  if (!g_lock) return "";
  xSemaphoreTake(g_lock, portMAX_DELAY);
  std::string copy = g_last;
  xSemaphoreGive(g_lock);
  return copy;
}
