// Shared, board-agnostic halves of the display.h interface: the pre-UI setup-mode and
// WiFi-failed screens. Board-specific panel/touch bring-up lives in display_driver_2p1.cpp
// and display_driver_1p8.cpp; both call lv_init()+register a display before these
// functions are used, so plain LVGL calls are enough here.
#include <lvgl.h>

#include "display.h"

namespace {

lv_obj_t *buildMessageScreen(const char *line1, const char *line2) {
  lv_obj_t *scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x0a0d10), 0);
  lv_obj_set_style_text_color(scr, lv_color_hex(0xf0f0f0), 0);
  lv_obj_set_style_border_width(scr, 0, 0);

  lv_obj_t *l1 = lv_label_create(scr);
  lv_label_set_text(l1, line1);
  lv_obj_set_style_text_font(l1, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_align(l1, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(l1, LV_ALIGN_CENTER, 0, -14);

  lv_obj_t *l2 = lv_label_create(scr);
  lv_label_set_text(l2, line2);
  lv_obj_set_style_text_font(l2, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(l2, lv_color_hex(0xb7c0c8), 0);
  lv_obj_set_style_text_align(l2, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(l2, LV_ALIGN_CENTER, 0, 20);

  return scr;
}

}  // namespace

void displayRenderSetupMode(const std::string &apSsid) {
  std::string line1 = "WLAN \"" + apSsid + "\"";
  lv_obj_t *scr = buildMessageScreen(line1.c_str(), "Einrichtung unter 192.168.4.1 oeffnen");
  lv_scr_load(scr);
  lv_timer_handler();
}

void displayRenderWifiFailed() {
  lv_obj_t *scr = buildMessageScreen("WLAN fehlgeschlagen", "Einrichtung wird neu geoeffnet");
  lv_scr_load(scr);
  lv_timer_handler();
}
