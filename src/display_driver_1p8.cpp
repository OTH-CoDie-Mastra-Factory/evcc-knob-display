// LVGL display + touch bring-up for the ESP32-S3 1.8" Knob Display (ST77916 QSPI panel,
//360x360). Pin assignments match the Waveshare ESP32-S3-Knob-Touch-LCD-1.8 reference
// design, the closest confirmed match for "ESP32-S3 1.8" Knob Display" at plan time.
//
// NEEDS HARDWARE VERIFICATION: multiple vendors ship a board under this name with
// different pinouts (see docs/specs/evcc-knob-remote.md open question). Confirm against
// the actual purchased unit in Phase 7's device checklist before relying on this file;
// the pins below, the touch controller address, and the backlight sense are all copied
// from the Waveshare board's published pinout, not measured on real hardware.
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>

#include "display.h"
#include "touch_cst8xx.h"

namespace {

constexpr uint16_t SCREEN_W = 360;
constexpr uint16_t SCREEN_H = 360;

constexpr uint8_t PIN_LCD_CS = 14;
constexpr uint8_t PIN_LCD_SCK = 13;
constexpr uint8_t PIN_LCD_D0 = 15;
constexpr uint8_t PIN_LCD_D1 = 16;
constexpr uint8_t PIN_LCD_D2 = 17;
constexpr uint8_t PIN_LCD_D3 = 18;
constexpr uint8_t PIN_LCD_RST = 21;
constexpr uint8_t PIN_BACKLIGHT = 47;

constexpr uint8_t PIN_TOUCH_SDA = 11;
constexpr uint8_t PIN_TOUCH_SCL = 12;
constexpr uint8_t TOUCH_ADDR = 0x15;

Arduino_DataBus *bus = nullptr;
Arduino_GFX *gfx = nullptr;

lv_display_t *lvDisplay = nullptr;
lv_indev_t *lvTouch = nullptr;
lv_color_t *drawBuf = nullptr;

void lvglFlushCb(lv_display_t *disp, const lv_area_t *area, uint8_t *pxMap) {
  gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)pxMap, area->x2 - area->x1 + 1,
                           area->y2 - area->y1 + 1);
  lv_display_flush_ready(disp);
}

void lvglTouchReadCb(lv_indev_t *, lv_indev_data_t *data) {
  TouchPoint pt = touchCst8xxRead();
  data->state = pt.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  data->point.x = pt.x;
  data->point.y = pt.y;
}

}  // namespace

void displayBegin(const Config &) {
  pinMode(PIN_BACKLIGHT, OUTPUT);
  analogWrite(PIN_BACKLIGHT, 0);

  bus = new Arduino_ESP32QSPI(PIN_LCD_CS, PIN_LCD_SCK, PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2,
                               PIN_LCD_D3);
  gfx = new Arduino_ST77916(bus, PIN_LCD_RST, 0 /* rotation */, false /* IPS */, SCREEN_W,
                             SCREEN_H);
  gfx->begin();

  touchCst8xxBegin(PIN_TOUCH_SDA, PIN_TOUCH_SCL, TOUCH_ADDR);

  lv_init();
  // LVGL 9 has no compile-time tick source; without this its clock stays at 0 and it
  // never redraws or polls touch.
  lv_tick_set_cb([]() -> uint32_t { return millis(); });
  lvDisplay = lv_display_create(SCREEN_W, SCREEN_H);
  size_t bufPixels = (size_t)SCREEN_W * 40;
  drawBuf = (lv_color_t *)heap_caps_malloc(bufPixels * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
  lv_display_set_buffers(lvDisplay, drawBuf, nullptr, bufPixels * sizeof(lv_color_t),
                          LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(lvDisplay, lvglFlushCb);

  lvTouch = lv_indev_create();
  lv_indev_set_type(lvTouch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(lvTouch, lvglTouchReadCb);

  backlightSet(100);
}

void backlightSet(uint8_t percent) {
  analogWrite(PIN_BACKLIGHT, (uint32_t)percent * 255 / 100);
}
