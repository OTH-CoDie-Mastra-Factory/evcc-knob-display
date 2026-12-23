// Over-the-air update logic (issue #8), Arduino-free so it runs under the native tests: version
// comparison, release manifest parsing, the install decision and when to check.
#pragma once

#include <ArduinoJson.h>

#include <cstdint>
#include <string>

struct Semver {
  int major = 0, minor = 0, patch = 0;
};

// "1.3.0" or "v1.3.0" -> true; anything else ("dev", "1.3", "1.3.0-rc1", "") -> false.
bool parseSemver(const char *text, Semver &out);

// < 0, 0, > 0 as a is older than, equal to, newer than b (numeric: 1.10.0 > 1.9.0).
int compareSemver(const Semver &a, const Semver &b);

// A release's manifest-<env>.json: {"version", "url", "sha256", "size"}.
struct OtaManifest {
  std::string version;
  std::string url;
  std::string sha256;  // 64 lowercase hex digits
  uint32_t size = 0;
};

// Valid only with a semantic version, an https:// URL, a 64-hex-digit sha256 and a size > 0.
// On failure error says why.
bool parseOtaManifest(const JsonDocument &doc, OtaManifest &out, std::string &error);

enum OtaDecision {
  OTA_UP_TO_DATE,  // the release is not newer than what runs (no downgrades)
  OTA_UPDATE,      // newer and fits: download and install
  OTA_TOO_LARGE,   // newer but bigger than the update slot: don't start the download
  OTA_DEV_BUILD,   // the running firmware has no release version ("dev"): never updates
  OTA_REJECTED,    // this version was installed once and rolled back: not installed again
};

// rejectedVersion: the version that was last rolled back ("" = none).
OtaDecision otaDecide(const char *runningVersion, const OtaManifest &manifest, uint32_t slotSize,
                      const char *rejectedVersion = "");

// Rule 6: a freshly installed version must reach WiFi and evcc data within 5 minutes of its first
// boot, or it is rolled back to the previous one.
enum OtaHealth { OTA_HEALTH_WAIT, OTA_HEALTH_GOOD, OTA_HEALTH_ROLLBACK };
constexpr uint32_t OTA_HEALTH_TIMEOUT_MS = 5UL * 60 * 1000;
OtaHealth otaHealth(uint32_t sinceBootMs, bool wifiConnected, bool evccDataSeen);

// After an install: restart only once nobody has used the knob or touch for a minute.
constexpr uint32_t OTA_RESTART_QUIET_MS = 60UL * 1000;
inline bool otaMayRestart(uint32_t sinceInputMs) { return sinceInputMs >= OTA_RESTART_QUIET_MS; }

// What this boot is, from the version that the last install wrote ("" = no install pending):
// the same as the running one -> the first boot after an update; another -> that install did not
// stick (rolled back by us or by the bootloader after a crash), so it is rejected from now on.
enum OtaBootOutcome { OTA_BOOT_NORMAL, OTA_BOOT_UPDATED, OTA_BOOT_ROLLED_BACK };
OtaBootOutcome otaBootOutcome(const char *runningVersion, const char *installedVersion);

// Bytes as lowercase hex (the sha256 digest, to compare with the manifest).
std::string toHex(const uint8_t *bytes, size_t n);

// Download progress in whole percent, 0..100.
int otaPercent(uint32_t done, uint32_t total);

// Where a device finds the latest release's manifest for its build.
std::string otaManifestUrl(const char *repo, const char *env);

// When to check: about 1 minute after boot, then every 6 hours, a failed check included (it is
// retried at the next regular check). A check that falls due within 60 s of the last knob or touch
// input is postponed by 5 minutes, so it never interrupts someone using the knob.
struct OtaSchedule {
  static constexpr uint32_t FIRST_MS = 60UL * 1000;
  static constexpr uint32_t INTERVAL_MS = 6UL * 60 * 60 * 1000;
  static constexpr uint32_t INPUT_QUIET_MS = 60UL * 1000;
  static constexpr uint32_t POSTPONE_MS = 5UL * 60 * 1000;

  uint32_t nextAt = 0;

  void begin(uint32_t now) { nextAt = now + FIRST_MS; }
  // now and the time since the last input, in ms; millis() wraparound safe.
  bool due(uint32_t now, uint32_t sinceInputMs);
  // A check ran (whatever its result): the next one in 6 hours.
  void checked(uint32_t now) { nextAt = now + INTERVAL_MS; }
};
