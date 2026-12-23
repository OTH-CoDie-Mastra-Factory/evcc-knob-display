// Over-the-air updates (issue #8): checks GitHub for a newer release of this board's firmware,
// downloads and installs it in a background task, restarts when the knob is idle, and confirms
// (or rolls back) the new version on its first boot.
#pragma once

#include <cstdint>
#include <string>

enum OtaPhase { OTA_IDLE, OTA_CHECKING, OTA_DOWNLOADING, OTA_READY };

struct OtaStatus {
  OtaPhase phase = OTA_IDLE;
  int percent = 0;      // while downloading
  std::string version;  // the version being downloaded / ready
};

// Call once at boot, before WiFi: reads what the last install left and the rollback state.
void otaBootBegin();

// Call every loop with whether WiFi is up and evcc data has arrived since boot. Confirms a freshly
// installed version once both are there, rolls it back if they aren't within 5 minutes. True once,
// when a just-installed version was confirmed (for "Updated to X").
bool otaBootTick(uint32_t now, bool wifiConnected, bool evccDataSeen);

// Starts a check (and an install if a newer release exists) in the background; false if one is
// still running or an update waits for its restart.
bool otaCheckStart();

OtaStatus otaStatus();

// One line about the last check or install, for the log and the settings page ("" before the first).
std::string otaLastResult();
