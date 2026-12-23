// Minimal LVGL 9.x configuration for the evcc knob firmware (ESP32-S3, 16-bit RGB565
// panels, PSRAM available on both target boards). Mirrors the settings used by the
// browser prototype (see evcc-knob-display-concept/prototypes/_shell/lv_conf.h, D-001)
// but trimmed to what the firmware actually needs: no SDL driver, no demos/examples,
// and only the built-in Montserrat sizes the setup screens use (14/20); the main UI uses the
// generated fonts in src/fonts/.
//
// Anything not set here falls back to LVGL's own defaults via lv_conf_internal.h.
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_BUILTIN

// Uses the C library malloc/free (LV_STDLIB_CLIB) instead of a static pool: ESP32 Arduino
// routes malloc to PSRAM automatically when available, so LVGL's object/style allocations
// don't have to fit in the small internal DRAM segment alongside WiFi/FreeRTOS.

#define LV_USE_OS LV_OS_NONE

#define LV_COLOR_DEPTH 16

#define LV_DEF_REFR_PERIOD 16  // up to 60 frames/s while animating

// The tick source is set at runtime with lv_tick_set_cb() in the display drivers
// (LVGL 8's LV_TICK_CUSTOM no longer exists in LVGL 9).

#define LV_DPI_DEF 150

#define LV_USE_LOG 0

#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1
#define LV_USE_ASSERT_STYLE 0
#define LV_USE_ASSERT_MEM_INTEGRITY 0
#define LV_USE_ASSERT_OBJ 0

#define LV_USE_PERF_MONITOR 0
#define LV_USE_MEM_MONITOR 0

#define LV_USE_REFR_DEBUG 0

#define LV_DRAW_SW_SUPPORT_RGB565 1

#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

#define LV_USE_ARC 1
#define LV_USE_LABEL 1
#define LV_USE_BTN 1
#define LV_USE_IMG 1
#define LV_USE_FLEX 1
#define LV_USE_GROUP 1
#define LV_USE_SNAPSHOT 1  // GET /screenshot

#define LV_USE_SYSMON 0
#define LV_USE_PROFILER 0

#define LV_BUILD_EXAMPLES 0

#endif  // LV_CONF_H
