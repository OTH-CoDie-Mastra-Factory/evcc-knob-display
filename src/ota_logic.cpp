#include "ota_logic.h"

#include <cctype>
#include <cstdlib>
#include <cstring>

namespace {
// Reads 1+ digits (no sign, no leading "+") as a non-negative int; returns the end or nullptr.
const char *readNumber(const char *p, int &out) {
  if (!isdigit((unsigned char)*p)) return nullptr;
  long v = 0;
  while (isdigit((unsigned char)*p)) {
    v = v * 10 + (*p++ - '0');
    if (v > 1000000) return nullptr;
  }
  out = (int)v;
  return p;
}
}  // namespace

bool parseSemver(const char *text, Semver &out) {
  if (!text) return false;
  const char *p = text;
  if (*p == 'v') p++;
  Semver v;
  if (!(p = readNumber(p, v.major)) || *p++ != '.') return false;
  if (!(p = readNumber(p, v.minor)) || *p++ != '.') return false;
  if (!(p = readNumber(p, v.patch)) || *p != '\0') return false;
  out = v;
  return true;
}

int compareSemver(const Semver &a, const Semver &b) {
  if (a.major != b.major) return a.major < b.major ? -1 : 1;
  if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
  if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;
  return 0;
}

bool parseOtaManifest(const JsonDocument &doc, OtaManifest &out, std::string &error) {
  if (!doc.is<JsonObjectConst>()) {
    error = "manifest is not a JSON object";
    return false;
  }
  OtaManifest m;
  m.version = doc["version"] | "";
  m.url = doc["url"] | "";
  m.sha256 = doc["sha256"] | "";
  Semver v;
  if (!parseSemver(m.version.c_str(), v)) {
    error = "invalid version '" + m.version + "'";
    return false;
  }
  if (m.url.rfind("https://", 0) != 0) {
    error = "url is not https";
    return false;
  }
  bool hex = m.sha256.size() == 64;
  for (char c : m.sha256) hex = hex && (isdigit((unsigned char)c) || (c >= 'a' && c <= 'f'));
  if (!hex) {
    error = "sha256 is not 64 lowercase hex digits";
    return false;
  }
  if (!doc["size"].is<uint32_t>() || doc["size"].as<uint32_t>() == 0) {
    error = "size missing or 0";
    return false;
  }
  m.size = doc["size"].as<uint32_t>();
  out = m;
  return true;
}

OtaDecision otaDecide(const char *runningVersion, const OtaManifest &manifest, uint32_t slotSize,
                      const char *rejectedVersion) {
  Semver running, latest, rejected;
  if (!parseSemver(runningVersion, running)) return OTA_DEV_BUILD;
  if (!parseSemver(manifest.version.c_str(), latest) || compareSemver(latest, running) <= 0)
    return OTA_UP_TO_DATE;
  if (rejectedVersion && parseSemver(rejectedVersion, rejected) && compareSemver(latest, rejected) == 0)
    return OTA_REJECTED;
  if (manifest.size > slotSize) return OTA_TOO_LARGE;
  return OTA_UPDATE;
}

OtaHealth otaHealth(uint32_t sinceBootMs, bool wifiConnected, bool evccDataSeen) {
  if (wifiConnected && evccDataSeen) return OTA_HEALTH_GOOD;
  return sinceBootMs >= OTA_HEALTH_TIMEOUT_MS ? OTA_HEALTH_ROLLBACK : OTA_HEALTH_WAIT;
}

OtaBootOutcome otaBootOutcome(const char *runningVersion, const char *installedVersion) {
  if (!installedVersion || !*installedVersion) return OTA_BOOT_NORMAL;
  return strcmp(runningVersion, installedVersion) == 0 ? OTA_BOOT_UPDATED : OTA_BOOT_ROLLED_BACK;
}

std::string toHex(const uint8_t *bytes, size_t n) {
  static const char digits[] = "0123456789abcdef";
  std::string out;
  out.reserve(n * 2);
  for (size_t i = 0; i < n; i++) {
    out += digits[bytes[i] >> 4];
    out += digits[bytes[i] & 15];
  }
  return out;
}

int otaPercent(uint32_t done, uint32_t total) {
  if (total == 0) return 0;
  if (done >= total) return 100;
  return (int)((uint64_t)done * 100 / total);
}

std::string otaManifestUrl(const char *repo, const char *env) {
  return std::string("https://github.com/") + repo + "/releases/latest/download/manifest-" + env +
         ".json";
}

bool OtaSchedule::due(uint32_t now, uint32_t sinceInputMs) {
  if ((int32_t)(now - nextAt) < 0) return false;
  if (sinceInputMs < INPUT_QUIET_MS) {
    nextAt = now + POSTPONE_MS;
    return false;
  }
  return true;
}
