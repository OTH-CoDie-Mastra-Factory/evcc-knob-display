// Copy this file to secrets.h and fill in real values before flashing.
// secrets.h is gitignored so your credentials never get committed.

#pragma once

#define WIFI_SSID "your-wifi-ssid"
#define WIFI_PASS "your-wifi-password"

// Base URL of your evcc instance, e.g. "http://evcc.local:7070" or "http://192.168.1.50:7070"
#define EVCC_URL "http://evcc.local:7070"

// 1-based index of the loadpoint this display controls (first loadpoint = 1)
#define EVCC_LOADPOINT 1

// Only needed if your evcc instance requires authentication. Leave empty otherwise.
#define EVCC_PASSWORD ""

// Alternatively, an evcc API token (Bearer auth). Takes precedence over EVCC_PASSWORD. Leave empty otherwise.
#define EVCC_TOKEN ""
