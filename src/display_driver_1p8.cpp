// LVGL display + touch bring-up for the Waveshare ESP32-S3-Knob-Touch-LCD-1.8 (ST77916 QSPI
// panel, 360x360, CST816 touch). Pins and panel init follow the
// community's verified references for this board: teetotum-rs/firmware (docs/hardware),
// xon94010/WiimKnob and IngoDuesentrieb/esp32-s3-knob-hardware-explorer. Not yet run here on
// a unit of our own.
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>

#include "backlight_fade.h"
#include "display.h"
#include "panel_st77916_knob18.h"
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
constexpr uint8_t PIN_TOUCH_RST = 10;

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
  // On release the controller reports no position (0, 0): keep the last pressed point, so a
  // tap is handled where the finger was (LVGL's click comes on release).
  static lv_point_t last = {SCREEN_W / 2, SCREEN_H / 2};
  TouchPoint pt = touchCst8xxRead();
  data->state = pt.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  if (pt.pressed) {
    // The board is mounted with the USB-C port at the bottom; then the panel's own frame is
    // upright (rotation 0), and the touch controller reports in that same frame.
    last.x = pt.x;
    last.y = pt.y;
  }
  data->point = last;
}

}  // namespace

void displayBegin(const Config &) {
  pinMode(PIN_BACKLIGHT, OUTPUT);
  // 12-bit PWM: smooth fades without visible steps near black.
  analogWriteResolution(PIN_BACKLIGHT, 12);
  analogWrite(PIN_BACKLIGHT, 0);

  bus = new Arduino_ESP32QSPI(PIN_LCD_CS, PIN_LCD_SCK, PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2,
                               PIN_LCD_D3);
  // Rotation 0 = MADCTL 0x00: upright with the USB-C port at the bottom (rotation 2 would turn
  // the picture for the port at the top). ips = true keeps inversion on, as the factory does
  // after its table.
  gfx = new Arduino_ST77916(bus, PIN_LCD_RST, 0 /* rotation */, true /* IPS */, SCREEN_W,
                             SCREEN_H, 0, 0, 0, 0, st77916_knob18_init_operations,
                             sizeof(st77916_knob18_init_operations));
  gfx->begin(80000000);  // 80 MHz QSPI, verified on this panel by WiimKnob and teetotum

  touchCst8xxBegin(PIN_TOUCH_SDA, PIN_TOUCH_SCL, TOUCH_ADDR, PIN_TOUCH_RST);

  lv_init();
  // LVGL 9 has no compile-time tick source; without this its clock stays at 0 and it
  // never redraws or polls touch.
  lv_tick_set_cb([]() -> uint32_t { return millis(); });
  lvDisplay = lv_display_create(SCREEN_W, SCREEN_H);
  // LVGL draws into fast internal RAM (drawing into PSRAM made a full redraw ~4x slower);
  // PSRAM only if internal RAM is short.
  size_t bufPixels = (size_t)SCREEN_W * 40;
  drawBuf = (lv_color_t *)heap_caps_malloc(bufPixels * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!drawBuf)
    drawBuf = (lv_color_t *)heap_caps_malloc(bufPixels * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
  lv_display_set_buffers(lvDisplay, drawBuf, nullptr, bufPixels * sizeof(lv_color_t),
                          LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(lvDisplay, lvglFlushCb);

  lvTouch = lv_indev_create();
  lv_indev_set_type(lvTouch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(lvTouch, lvglTouchReadCb);

  backlightSet(100);
}

void backlightSetPermille(uint16_t permille) { analogWrite(PIN_BACKLIGHT, backlightDuty(permille)); }
