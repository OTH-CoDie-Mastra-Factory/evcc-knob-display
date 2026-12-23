#include "ota_check.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <psa/crypto.h>

#include "ota_logic.h"
#include "version.h"

// The core marks a new version valid at startup unless this returns true; we confirm it ourselves
// once it has reached WiFi and evcc (otaBootTick), and roll it back otherwise.
extern "C" bool verifyRollbackLater() { return true; }

namespace {

const char *NVS_NS = "ota";
const char *KEY_INSTALLED = "installed";  // version the last install wrote, until it is confirmed
const char *KEY_REJECTED = "rejected";    // version that was rolled back

SemaphoreHandle_t g_lock = nullptr;
volatile OtaPhase g_phase = OTA_IDLE;
volatile int g_percent = 0;
std::string g_version;  // guarded by g_lock
std::string g_last;     // guarded by g_lock
std::string g_rejected;
bool g_mustVerify = false;  // running image is PENDING_VERIFY
bool g_justUpdated = false;
bool g_bootDone = false;

void lock() {
  if (!g_lock) g_lock = xSemaphoreCreateMutex();
  xSemaphoreTake(g_lock, portMAX_DELAY);
}
void unlock() { xSemaphoreGive(g_lock); }

void setResult(const std::string &text) {
  Serial.printf("ota: %s\n", text.c_str());
  lock();
  g_last = text;
  unlock();
}

std::string nvsGet(const char *key) {
  Preferences p;
  p.begin(NVS_NS, true);
  std::string v = p.getString(key, "").c_str();
  p.end();
  return v;
}
void nvsPut(const char *key, const std::string &value) {
  Preferences p;
  p.begin(NVS_NS, false);
  if (value.empty()) p.remove(key);
  else p.putString(key, value.c_str());
  p.end();
}

void beginTls(NetworkClientSecure &tls, HTTPClient &http, uint32_t timeoutMs) {
  tls.useBuiltinCACertBundle();  // verifies github.com and its download host
  http.setTimeout(timeoutMs);
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);  // -> objects.githubusercontent.com
}

bool fetchManifest(OtaManifest &manifest, std::string &error) {
  std::string url = otaManifestUrl(FW_REPO, FW_ENV);
  NetworkClientSecure tls;
  HTTPClient http;
  beginTls(tls, http, 10000);
  if (!http.begin(tls, url.c_str())) {
    error = "bad URL";
    return false;
  }
  int code = http.GET();
  String body = code == 200 ? http.getString() : String();
  http.end();
  if (code != 200) {
    error = "HTTP " + std::to_string(code);
    return false;
  }
  JsonDocument doc;
  if (deserializeJson(doc, body.c_str())) {
    error = "manifest is not JSON";
    return false;
  }
  return parseOtaManifest(doc, manifest, error);
}

// Streams the image into the update slot while hashing it. Nothing changes for the next boot
// unless every byte arrived and the sha256 matches (Rule 2); a power cut meanwhile keeps the old one.
bool download(const OtaManifest &m, std::string &error) {
  NetworkClientSecure tls;
  HTTPClient http;
  beginTls(tls, http, 15000);
  if (!http.begin(tls, m.url.c_str())) {
    error = "bad URL";
    return false;
  }
  int code = http.GET();
  if (code != 200) {
    http.end();
    error = "download HTTP " + std::to_string(code);
    return false;
  }
  int len = http.getSize();
  if (len >= 0 && (uint32_t)len != m.size) {
    http.end();
    error = "download is " + std::to_string(len) + " bytes, manifest says " + std::to_string(m.size);
    return false;
  }
  if (!Update.begin(m.size, U_FLASH)) {
    http.end();
    error = std::string("cannot start: ") + Update.errorString();
    return false;
  }
  psa_crypto_init();  // idempotent; TLS has usually done it already
  psa_hash_operation_t sha = PSA_HASH_OPERATION_INIT;
  if (psa_hash_setup(&sha, PSA_ALG_SHA_256) != PSA_SUCCESS) {
    Update.abort();
    http.end();
    error = "sha256 unavailable";
    return false;
  }
  static uint8_t buf[4096];
  NetworkClient *stream = http.getStreamPtr();
  uint32_t done = 0, lastData = millis();
  while (done < m.size) {
    size_t avail = stream->available();
    if (!avail) {
      if (!http.connected() || millis() - lastData > 20000) break;
      delay(5);
      continue;
    }
    size_t want = avail;
    if (want > sizeof(buf)) want = sizeof(buf);
    if (want > m.size - done) want = m.size - done;
    size_t n = stream->readBytes(buf, want);
    if (!n) continue;
    psa_hash_update(&sha, buf, n);
    if (Update.write(buf, n) != n) {
      error = std::string("flash write failed: ") + Update.errorString();
      break;
    }
    done += n;
    lastData = millis();
    g_percent = otaPercent(done, m.size);
  }
  http.end();
  uint8_t digest[32] = {};
  size_t digestLen = 0;
  if (psa_hash_finish(&sha, digest, sizeof(digest), &digestLen) != PSA_SUCCESS) psa_hash_abort(&sha);
  if (error.empty() && done != m.size)
    error = "download stopped at " + std::to_string(done) + " of " + std::to_string(m.size) + " bytes";
  if (error.empty() && toHex(digest, sizeof(digest)) != m.sha256) error = "sha256 does not match the manifest";
  if (!error.empty()) {
    Update.abort();
    return false;
  }
  if (!Update.end()) {
    error = std::string("image rejected: ") + Update.errorString();
    return false;
  }
  return true;
}

void run() {
  OtaManifest manifest;
  std::string error;
  if (!fetchManifest(manifest, error)) {
    setResult("check failed: " + error);
    return;
  }
  const esp_partition_t *slot = esp_ota_get_next_update_partition(nullptr);
  uint32_t slotSize = slot ? slot->size : 0;
  switch (otaDecide(FW_VERSION, manifest, slotSize, g_rejected.c_str())) {
    case OTA_UP_TO_DATE:
      setResult("up to date (" FW_VERSION ", latest " + manifest.version + ")");
      return;
    case OTA_TOO_LARGE:
      setResult(manifest.version + " is larger than the update slot (" + std::to_string(manifest.size) +
                " > " + std::to_string(slotSize) + " bytes), not installed");
      return;
    case OTA_DEV_BUILD:
      setResult("dev build, not updating (latest release " + manifest.version + ")");
      return;
    case OTA_REJECTED:
      setResult(manifest.version + " was rolled back before, not installed again");
      return;
    case OTA_UPDATE:
      break;
  }
  lock();
  g_version = manifest.version;
  unlock();
  g_percent = 0;
  g_phase = OTA_DOWNLOADING;
  setResult("downloading " + manifest.version + " (" + std::to_string(manifest.size) + " bytes)");
  uint32_t started = millis();
  if (!download(manifest, error)) {
    setResult("update to " + manifest.version + " failed: " + error);
    return;
  }
  nvsPut(KEY_INSTALLED, manifest.version);
  setResult("installed " + manifest.version + " in " + std::to_string((millis() - started) / 1000) +
            " s, restarting when the knob is idle");
  g_phase = OTA_READY;
}

void task(void *) {
  run();
  if (g_phase != OTA_READY) g_phase = OTA_IDLE;
  vTaskDelete(nullptr);
}

}  // namespace

void otaBootBegin() {
  lock();
  unlock();
  const esp_partition_t *running = esp_ota_get_running_partition();
  esp_ota_img_states_t state;
  g_mustVerify = esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY;
  g_rejected = nvsGet(KEY_REJECTED);
  std::string installed = nvsGet(KEY_INSTALLED);
  switch (otaBootOutcome(FW_VERSION, installed.c_str())) {
    case OTA_BOOT_NORMAL:
      break;
    case OTA_BOOT_UPDATED:
      g_justUpdated = true;
      Serial.printf("ota: first boot of %s%s\n", FW_VERSION, g_mustVerify ? ", confirming once WiFi and evcc work" : "");
      break;
    case OTA_BOOT_ROLLED_BACK:
      g_rejected = installed;
      nvsPut(KEY_REJECTED, installed);
      nvsPut(KEY_INSTALLED, "");
      setResult(installed + " did not start properly and was rolled back; staying on " FW_VERSION);
      break;
  }
  Serial.printf("ota: running from %s\n", running ? running->label : "?");
}

bool otaBootTick(uint32_t now, bool wifiConnected, bool evccDataSeen) {
  if (g_bootDone || (!g_mustVerify && !g_justUpdated)) return false;
  switch (otaHealth(now, wifiConnected, evccDataSeen)) {
    case OTA_HEALTH_WAIT:
      return false;
    case OTA_HEALTH_GOOD:
      g_bootDone = true;
      if (g_mustVerify) esp_ota_mark_app_valid_cancel_rollback();
      nvsPut(KEY_INSTALLED, "");
      if (g_justUpdated) setResult("updated to " FW_VERSION);
      return g_justUpdated;
    case OTA_HEALTH_ROLLBACK:
      g_bootDone = true;
      if (!g_mustVerify) return false;  // nothing to roll back to
      Serial.printf("ota: %s reached no WiFi and evcc data in 5 min, rolling back\n", FW_VERSION);
      nvsPut(KEY_REJECTED, FW_VERSION);  // KEY_INSTALLED stays: the old version reports the rollback
      delay(100);
      esp_ota_mark_app_invalid_rollback_and_reboot();
      return false;
  }
  return false;
}

bool otaCheckStart() {
  if (g_phase != OTA_IDLE) return false;
  lock();
  unlock();
  g_phase = OTA_CHECKING;
  // TLS needs a deeper stack than the evcc poll; the task ends after the check or install.
  if (xTaskCreatePinnedToCore(task, "ota", 12288, nullptr, 1, nullptr, 1) != pdPASS) {
    g_phase = OTA_IDLE;
    return false;
  }
  return true;
}

OtaStatus otaStatus() {
  OtaStatus s;
  s.phase = g_phase;
  s.percent = g_percent;
  lock();
  s.version = g_version;
  unlock();
  return s;
}

std::string otaLastResult() {
  lock();
  std::string copy = g_last;
  unlock();
  return copy;
}
