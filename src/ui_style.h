// Colours and fonts of the main UI, taken from andig/evcc-knob's design (a 240 px dial).
// Text is only green, white or grey; rings use bright green, dark green and greys.
#pragma once

#include <lvgl.h>

namespace ui {

constexpr uint32_t C_BG = 0x020318;         // screen background
constexpr uint32_t C_TRACK = 0x1C2030;      // unlit part of a continuous arc
constexpr uint32_t C_SEG = 0x2A2E40;        // unlit ring segment
constexpr uint32_t C_GREY = 0x93949E;       // secondary text
constexpr uint32_t C_DIM = 0x6F7080;        // placeholder / inactive text
constexpr uint32_t C_GREEN = 0x0FDE41;      // lit ring, highlighted text
constexpr uint32_t C_DARKGREEN = 0x0B5C26;  // second ring tone
constexpr uint32_t C_PILL = 0x0B3D1C;       // mode chip background
constexpr uint32_t C_WHITE = 0xFFFFFF;      // primary text
// Energy flow ring and icons only, never text (andig/evcc-knob, as evcc's energy bar).
constexpr uint32_t C_BATTERY = 0x0BA631;    // battery discharge

// The design's fonts, scaled to the panel. NUMxx hold only "0123456789.:-+% ".
struct Fonts {
  const lv_font_t *small, *med, *unit, *large;
  const lv_font_t *num36, *num48, *num52, *num60;
  const lv_font_t *home;  // the big value on Home: 69 design px (issue #49), the design has 52
};

}  // namespace ui

LV_FONT_DECLARE(font_med_16)
LV_FONT_DECLARE(font_med_22)
LV_FONT_DECLARE(font_semibold_20)
LV_FONT_DECLARE(font_semibold_22)
LV_FONT_DECLARE(font_semibold_26)
LV_FONT_DECLARE(font_semibold_30)
LV_FONT_DECLARE(font_bold_45)
LV_FONT_DECLARE(font_bold_60)
LV_FONT_DECLARE(font_num_54)
LV_FONT_DECLARE(font_num_72)
LV_FONT_DECLARE(font_num_78)
LV_FONT_DECLARE(font_num_90)
LV_FONT_DECLARE(font_num_96)
LV_FONT_DECLARE(font_num_104)
LV_FONT_DECLARE(font_num_120)
LV_FONT_DECLARE(font_num_138)

namespace ui {

// Design sizes x1.5 on the 360 px 1.8" board, x2 on the 480 px 2.1" board.
inline const Fonts &fonts() {
#if defined(BOARD_ESP32S3_1P8)
  static const Fonts f{&font_med_16, &font_semibold_20, &font_semibold_22, &font_bold_45,
                       &font_num_54, &font_num_72,      &font_num_78,      &font_num_90,
                       &font_num_104};
#else
  static const Fonts f{&font_med_22, &font_semibold_26, &font_semibold_30, &font_bold_60,
                       &font_num_72, &font_num_96,      &font_num_104,     &font_num_120,
                       &font_num_138};
#endif
  return f;
}

}  // namespace ui
