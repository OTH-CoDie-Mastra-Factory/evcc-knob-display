// LVGL display + touch bring-up for the ELECROW CrowPanel 2.1" Rotary Display (ST7701
// RGB panel, 480x480, ESP32-S3R8). Pin assignments match Elecrow's own reference sketch
// for this panel (see docs/specs/evcc-knob-remote.md device table).
//
// NEEDS HARDWARE VERIFICATION: written from Elecrow's published wiki pinout, not tested
// against a physical unit. Check panel orientation/colour order and the touch controller
// variant (CST816 vs CST826, both reported for this board) in Phase 7's device checklist.
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>

#include "board_io.h"
#include "backlight_fade.h"
#include "display.h"
#include "touch_cst8xx.h"

namespace {

constexpr uint16_t SCREEN_W = 480;
constexpr uint16_t SCREEN_H = 480;
constexpr uint8_t PIN_BACKLIGHT = 6;
constexpr uint8_t PIN_TOUCH_SDA = 38;
constexpr uint8_t PIN_TOUCH_SCL = 39;
constexpr uint8_t TOUCH_ADDR = 0x15;

Arduino_ESP32RGBPanel *bus = nullptr;
Arduino_RGB_Display *gfx = nullptr;

lv_display_t *lvDisplay = nullptr;
lv_indev_t *lvTouch = nullptr;
lv_color_t *drawBuf = nullptr;

#if defined(UI_PERF_LOG)
// Build with -D UI_PERF_LOG: once a second with redraws, logs frames, average refresh time and
// the share spent copying to the panel.
uint32_t perfFrames, perfRefrUs, perfFlushUs, perfRefrStart, perfWindow;
void perfRefrCb(lv_event_t *e) {
  if (lv_event_get_code(e) == LV_EVENT_REFR_START) {
    perfRefrStart = micros();
    return;
  }
  perfFrames++;
  perfRefrUs += micros() - perfRefrStart;
  if (millis() - perfWindow >= 1000) {
    Serial.printf("perf: %u frames/s, refresh %u ms avg, flush %u ms avg\n", perfFrames,
                  perfRefrUs / perfFrames / 1000, perfFlushUs / perfFrames / 1000);
    perfFrames = perfRefrUs = perfFlushUs = 0;
    perfWindow = millis();
  }
}
#endif

void lvglFlushCb(lv_display_t *disp, const lv_area_t *area, uint8_t *pxMap) {
#if defined(UI_PERF_LOG)
  uint32_t t0 = micros();
#endif
  gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)pxMap, area->x2 - area->x1 + 1,
                           area->y2 - area->y1 + 1);
#if defined(UI_PERF_LOG)
  perfFlushUs += micros() - t0;
#endif
  lv_display_flush_ready(disp);
}

void lvglTouchReadCb(lv_indev_t *, lv_indev_data_t *data) {
  // On release keep the last pressed point: the click (on release) is handled where the finger
  // was, not at whatever position the controller reports with no finger.
  static lv_point_t last = {0, 0};
  TouchPoint pt = touchCst8xxRead();
  data->state = pt.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  if (pt.pressed) {
    last.x = pt.x;
    last.y = pt.y;
  }
  data->point = last;
}

}  // namespace

void displayBegin(const Config &) {
  boardIoBegin();
  boardIoLcdPowerEnable(true);
  delay(10);
  boardIoLcdReset(false);
  delay(10);
  boardIoLcdReset(true);
  delay(10);
  boardIoTouchReset();

  pinMode(PIN_BACKLIGHT, OUTPUT);
  // 12-bit PWM: smooth fades without visible steps near black.
  analogWriteResolution(PIN_BACKLIGHT, 12);
  analogWrite(PIN_BACKLIGHT, 0);

  // 3-wire SPI control bus (register writes) is separate from the RGB data bus below.
  // Pins per Elecrow's reference sketch for this board.
  Arduino_DataBus *ctrlBus =
      new Arduino_SWSPI(GFX_NOT_DEFINED /* DC */, 16 /* CS */, 2 /* SCK */, 1 /* SDA */,
                         GFX_NOT_DEFINED /* MISO */);
  // Timing and bounce buffers as in Elecrow's RotaryScreen_2_1 example for this panel.
  // Red and blue are passed swapped: this ST7701 wiring presents the two 5-bit fields the
  // other way round (Elecrow swaps them per pixel in its flush; swapping the pins is free).
  bus = new Arduino_ESP32RGBPanel(
      40 /* DE */, 7 /* VSYNC */, 15 /* HSYNC */, 41 /* PCLK */,                   //
      5 /* R0 = panel B0 */, 45 /* R1 */, 48 /* R2 */, 47 /* R3 */, 21 /* R4 */,  //
      14 /* G0 */, 13 /* G1 */, 12 /* G2 */, 11 /* G3 */, 10 /* G4 */, 9 /* G5 */, //
      46 /* B0 = panel R0 */, 3 /* B1 */, 8 /* B2 */, 18 /* B3 */, 17 /* B4 */,   //
      1 /* hsync_polarity */, 10 /* hsync_front_porch */, 4 /* hsync_pulse_width */,
      20 /* hsync_back_porch */,                                                  //
      1 /* vsync_polarity */, 10 /* vsync_front_porch */, 4 /* vsync_pulse_width */,
      20 /* vsync_back_porch */,                                                  //
      0 /* pclk_active_neg */, 12000000 /* pclk Hz */, false /* big endian */,
      0 /* de_idle_high */, 0 /* pclk_idle_high */,
      480 * 20 /* bounce buffer px: two internal-RAM buffers, 20 lines each */);
  gfx = new Arduino_RGB_Display(SCREEN_W, SCREEN_H, bus, 0 /* rotation */,
                                 true /* auto_flush */, ctrlBus,
                                 GFX_NOT_DEFINED /* RST already handled via board_io */,
                                 st7701_type5_init_operations,
                                 sizeof(st7701_type5_init_operations));
  gfx->begin();

  touchCst8xxBegin(PIN_TOUCH_SDA, PIN_TOUCH_SCL, TOUCH_ADDR);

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
#if defined(UI_PERF_LOG)
  lv_display_add_event_cb(lvDisplay, perfRefrCb, LV_EVENT_REFR_START, nullptr);
  lv_display_add_event_cb(lvDisplay, perfRefrCb, LV_EVENT_REFR_READY, nullptr);
#endif

  lvTouch = lv_indev_create();
  lv_indev_set_type(lvTouch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(lvTouch, lvglTouchReadCb);

  backlightSet(100);
}

void backlightSetPermille(uint16_t permille) { analogWrite(PIN_BACKLIGHT, backlightDuty(permille)); }
