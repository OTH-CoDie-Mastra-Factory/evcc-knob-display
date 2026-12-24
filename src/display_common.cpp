// Shared, board-agnostic halves of the display.h interface: the pre-UI setup-mode and
// WiFi-failed screens. Board-specific panel/touch bring-up lives in display_driver_2p1.cpp
// and display_driver_1p8.cpp; both call lv_init()+register a display before these
// functions are used, so plain LVGL calls are enough here.
#include <lvgl.h>

#include "display.h"
#include "ui_style.h"

namespace {

// A black screen with a centred column of lines; the app's fonts, which have ä/ö/ü.
lv_obj_t *buildScreen(lv_obj_t *&column) {
  lv_obj_t *scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, lv_color_hex(ui::C_BG), 0);
  lv_obj_set_style_border_width(scr, 0, 0);
  column = lv_obj_create(scr);
  lv_obj_remove_style_all(column);
  lv_obj_set_size(column, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(column, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_center(column);
  return scr;
}

lv_obj_t *addLine(lv_obj_t *column, const char *text, const lv_font_t *font, uint32_t color, int gapAbove) {
  lv_obj_t *l = lv_label_create(column);
  lv_label_set_text(l, text);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_pad_top(l, gapAbove, 0);
  return l;
}

lv_obj_t *buildMessageScreen(const char *line1, const char *line2) {
  lv_obj_t *column;
  lv_obj_t *scr = buildScreen(column);
  addLine(column, line1, &font_semibold_22, ui::C_WHITE, 0);
  addLine(column, line2, &font_med_16, ui::C_GREY, 8);
  return scr;
}

}  // namespace

void displayRenderSetupMode(const std::string &apSsid) {
  // Two numbered steps: join the setup WiFi, then open the page. "http://" matters: without it
  // many browsers search for the address or try https.
  lv_obj_t *column;
  lv_obj_t *scr = buildScreen(column);
  addLine(column, "Einrichtung", &font_semibold_22, ui::C_WHITE, 0);
  addLine(column, "1. WLAN beitreten", &font_med_16, ui::C_GREY, 18);
  addLine(column, apSsid.c_str(), &font_med_22, ui::C_WHITE, 2);
  addLine(column, "2. Im Browser öffnen", &font_med_16, ui::C_GREY, 14);
  addLine(column, "http://192.168.4.1", &font_med_22, ui::C_WHITE, 2);
  lv_scr_load(scr);
  lv_timer_handler();
}

void displayRenderWifiFailed() {
  lv_obj_t *scr = buildMessageScreen("WLAN fehlgeschlagen", "Einrichtung wird neu geöffnet");
  lv_scr_load(scr);
  lv_timer_handler();
}
