// Firmware version and build name. CI sets FW_VERSION from the release tag (v1.3.0 -> "1.3.0");
// local builds report "dev" and never update themselves over the air.
#pragma once

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

// The PlatformIO environment, which is also the release's file suffix (manifest-<env>.json).
#if defined(BOARD_ELECROW_2P1)
#define FW_ENV "elecrow-knob-2p1"
#elif defined(BOARD_ESP32S3_1P8)
#define FW_ENV "esp32s3-knob-1p8"
#else
#define FW_ENV "native"
#endif

#define FW_REPO "OTH-CoDie-Mastra-Factory/evcc-knob-display"
