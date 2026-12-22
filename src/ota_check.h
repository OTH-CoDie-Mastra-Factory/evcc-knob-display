// Checks GitHub for a newer release (issue #8, PR A): fetches this build's manifest over HTTPS,
// validates it and decides; PR B adds download and install. Runs in its own short-lived task so
// the display stays responsive.
#pragma once

#include <string>

// Starts a check in the background; false if one is still running.
bool otaCheckStart();

// One line about the last check, for the log and the settings page ("" before the first).
std::string otaLastResult();
