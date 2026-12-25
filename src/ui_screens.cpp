#include "ui_screens.h"

#include <lvgl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "evcc_client.h"
#include "icons/icons.h"
#include "haptics.h"
#include "knob.h"
#include "plan_ring.h"
#include <ctime>
#include "ui_style.h"

using namespace ui;

namespace {

// Layout follows andig/evcc-knob's 240 px design: every position below is in design pixels
// and scaled to the panel with P(). Text y values are baselines, as in the design.
int SZ() { return lv_display_get_horizontal_resolution(lv_display_get_default()); }
int P(float designPx) { return (int)lroundf(designPx * SZ() / 240.0f); }
const Fonts &F() { return fonts(); }

// Pickers and the limit editor left alone close unchanged after this long.
constexpr uint32_t PICKER_IDLE_MS = 3000;
constexpr uint32_t LIMIT_IDLE_MS = 3000;
constexpr uint32_t SWITCH_TIMEOUT_MS = 10000;  // loadpoint picked, its first data not here yet
constexpr uint32_t PICK_ANIM_MS = 200;
constexpr int PLAN_HOURS = 24;
constexpr const char *DOT = " \xC2\xB7 ";  // separator used in the design

// Ring: outer edge 4 design px from the panel edge, 10 px wide (design radii 106..116).
int ringMargin() { return P(4); }
int ringWidth() { return P(10); }
int ringRadius() { return SZ() / 2 - ringMargin() - ringWidth() / 2; }

// LVGL's builtin sprintf has no %f support; format one-decimal kW by hand. NAN -> "--".
void fmtKw(char *buf, size_t n, float watts, bool forceSign) {
  if (std::isnan(watts)) {
    snprintf(buf, n, "--");
    return;
  }
  float kw = fabsf(watts) < 50.0f ? 0.0f : watts / 1000.0f;
  bool neg = kw < 0.0f;
  float av = neg ? -kw : kw;
  int tenths = (int)(av * 10.0f + 0.5f);
  const char *sign = neg ? "-" : (forceSign && tenths > 0 ? "+" : "");
  snprintf(buf, n, "%s%d.%d", sign, tenths / 10, tenths % 10);
}

// -- Building blocks --------------------------------------------------------

void swipeCb(lv_event_t *e);

lv_obj_t *roundScreen() {
  lv_obj_t *s = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_BG), 0);
  lv_obj_set_style_text_color(s, lv_color_hex(C_WHITE), 0);
  lv_obj_set_style_border_width(s, 0, 0);
  lv_obj_set_style_radius(s, 0, 0);
  lv_obj_set_style_pad_all(s, 0, 0);
  lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(s, swipeCb, LV_EVENT_GESTURE, nullptr);
  return s;
}

lv_obj_t *fullHotspot(lv_obj_t *parent) {
  lv_obj_t *h = lv_obj_create(parent);
  lv_obj_remove_style_all(h);
  lv_obj_set_size(h, SZ(), SZ());
  lv_obj_center(h);
  lv_obj_add_flag(h, LV_OBJ_FLAG_CLICKABLE);
  return h;
}

lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, "");
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
  return l;
}

const lv_font_t *fontOf(lv_obj_t *l) { return lv_obj_get_style_text_font(l, LV_PART_MAIN); }

// Top of a label's box whose baseline lies at design y.
int topForBaseline(lv_obj_t *l, float designY) {
  const lv_font_t *f = fontOf(l);
  return P(designY) - (f->line_height - f->base_line);
}

// Horizontally centred, baseline at design y. Stays centred when the text changes.
void placeCentered(lv_obj_t *l, float designY) {
  lv_obj_align(l, LV_ALIGN_TOP_MID, 0, topForBaseline(l, designY));
}

int textWidth(lv_obj_t *l) {
  lv_point_t p;
  lv_text_get_size(&p, lv_label_get_text(l), fontOf(l), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  return p.x;
}

// Two labels in different fonts on one baseline, centred as a whole ("7.4" + "kW").
// Call again after changing either text. Returns the left edge.
// With `widest` (the widest value this line shows, e.g. "00.0" for kW), the place between value and
// unit stays fixed and the value grows to the left, so a change from "9.8" to "10.2" moves nothing
// else (issue #49); the line is centred for the widest value. Returns where the widest value would
// start (for an icon left of it).
int placeRun(lv_obj_t *a, lv_obj_t *b, float designY, const char *widest = nullptr) {
  int gap = P(4);
  int wa = textWidth(a), wb = textWidth(b);
  int slot = wa;
  if (widest && wb > 0) {
    lv_point_t p;
    lv_text_get_size(&p, widest, fontOf(a), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    slot = std::max(slot, (int)p.x);
  }
  int total = slot + (wb > 0 ? gap + wb : 0);
  int x = SZ() / 2 - total / 2;
  lv_obj_set_pos(a, x + slot - wa, topForBaseline(a, designY));
  lv_obj_set_pos(b, x + slot + gap, topForBaseline(b, designY));
  return x;
}

// The widest value for a unit, for placeRun: kW up to "99.9", percent up to "100", kWh up to "60".
const char *widestFor(const char *unit) {
  if (!strcmp(unit, "kW")) return "00.0";
  if (!strcmp(unit, "%")) return "100";
  if (!strcmp(unit, "kWh")) return "00";
  return nullptr;
}

lv_obj_t *dotObj(lv_obj_t *parent, int diameter, uint32_t color) {
  lv_obj_t *d = lv_obj_create(parent);
  lv_obj_remove_style_all(d);
  lv_obj_set_size(d, diameter, diameter);
  lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(d, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
  lv_obj_remove_flag(d, LV_OBJ_FLAG_CLICKABLE);
  return d;
}

// evcc's icons (src/icons, tools/mkicons.sh), in the set for this panel's width.
#define ICON(name, kind) (SZ() >= 480 ? &icon_##name##_##kind##_480 : &icon_##name##_##kind##_360)

lv_obj_t *iconObj(lv_obj_t *parent, const lv_image_dsc_t *src, uint32_t color) {
  lv_obj_t *i = lv_image_create(parent);
  lv_image_set_src(i, src);
  lv_obj_set_style_image_recolor(i, lv_color_hex(color), 0);
  lv_obj_set_style_image_recolor_opa(i, LV_OPA_COVER, 0);
  lv_obj_remove_flag(i, LV_OBJ_FLAG_CLICKABLE);
  return i;
}

// An icon just left of text starting at x, centred on the text's capitals (about 0.36 of the
// font's ascent above the baseline at design y).
void placeIcon(lv_obj_t *icon, lv_obj_t *text, int x, float designY) {
  const lv_font_t *f = fontOf(text);
  const lv_image_dsc_t *src = (const lv_image_dsc_t *)lv_image_get_src(icon);
  int centreY = P(designY) - (int)lroundf((f->line_height - f->base_line) * 0.36f);
  lv_obj_set_pos(icon, x - P(5) - (int)src->header.w, centreY - (int)src->header.h / 2);
}

lv_obj_t *arcObj(lv_obj_t *parent) {
  lv_obj_t *a = lv_arc_create(parent);
  lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(a, SZ() - 2 * ringMargin(), SZ() - 2 * ringMargin());
  lv_obj_center(a);
  lv_arc_set_rotation(a, 270);  // 0 deg = 12 o'clock, clockwise
  for (lv_part_t part : {LV_PART_MAIN, LV_PART_INDICATOR}) {
    lv_obj_set_style_pad_all(a, 0, part);
    lv_obj_set_style_arc_width(a, ringWidth(), part);
    lv_obj_set_style_arc_rounded(a, true, part);
  }
  lv_obj_set_style_bg_opa(a, LV_OPA_TRANSP, LV_PART_KNOB);
  lv_obj_set_style_pad_all(a, 0, LV_PART_KNOB);
  return a;
}

// A ring of `count` segments with gaps, recoloured in place (no objects created on refresh).
struct SegRing {
  lv_obj_t *seg[PLAN_HOURS] = {};
  int count = 0;

  // Rounded ends need gaps wider than the ring is thick, or segments run together.
  void build(lv_obj_t *parent, int n, float gapDeg, bool rounded = true) {
    count = n;
    float step = 360.0f / n;
    for (int i = 0; i < n; i++) {
      seg[i] = arcObj(parent);
      lv_obj_set_style_arc_opa(seg[i], LV_OPA_TRANSP, LV_PART_INDICATOR);
      lv_obj_set_style_arc_rounded(seg[i], rounded, LV_PART_MAIN);
      lv_arc_set_bg_angles(seg[i], (int)lroundf(i * step + gapDeg / 2),
                           (int)lroundf((i + 1) * step - gapDeg / 2));
    }
  }
  void color(int i, uint32_t c, lv_opa_t opa = LV_OPA_COVER) {
    lv_obj_set_style_arc_color(seg[i], lv_color_hex(c), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(seg[i], opa, LV_PART_MAIN);
  }
  // Segments fully inside [0, frac] lit, the rest dim.
  void fill(float frac, uint32_t lit, uint32_t dim) {
    for (int i = 0; i < count; i++) color(i, (i + 1) / (float)count <= frac + 0.001f ? lit : dim);
  }
};

// Dot on the ring's centre line at a screen angle (0 deg = 3 o'clock, clockwise), as andig's dot().
lv_obj_t *ringDot(lv_obj_t *parent, int diameter, uint32_t fill, uint32_t border, int borderW) {
  lv_obj_t *d = lv_obj_create(parent);
  lv_obj_remove_style_all(d);
  lv_obj_set_size(d, diameter, diameter);
  lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(d, lv_color_hex(fill), 0);
  lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(d, lv_color_hex(border), 0);
  lv_obj_set_style_border_width(d, borderW, 0);
  lv_obj_remove_flag(d, LV_OBJ_FLAG_CLICKABLE);
  return d;
}

void moveDot(lv_obj_t *d, float deg) {
  float rad = deg * (float)M_PI / 180.0f;
  int r = ringRadius();
  lv_obj_align(d, LV_ALIGN_CENTER, (int)lroundf(r * cosf(rad)), (int)lroundf(r * sinf(rad)));
}

// 270-degree gauge open at the bottom, as andig's gauge(): empty at 135 deg, full at 405 deg.
float gaugeDeg(float frac) { return 135.0f + std::min(std::max(frac, 0.0f), 1.0f) * 270.0f; }

lv_obj_t *gaugeArc(lv_obj_t *parent, uint32_t fill) {
  lv_obj_t *a = arcObj(parent);
  lv_arc_set_rotation(a, 135);
  lv_arc_set_bg_angles(a, 0, 270);
  lv_arc_set_range(a, 0, 1000);
  lv_obj_set_style_arc_color(a, lv_color_hex(C_TRACK), LV_PART_MAIN);
  lv_obj_set_style_arc_color(a, lv_color_hex(fill), LV_PART_INDICATOR);
  return a;
}

// Fill to frac (0..1); an empty gauge shows no rounded stub.
void setGauge(lv_obj_t *a, float frac) {
  int v = (int)lroundf(std::min(std::max(frac, 0.0f), 1.0f) * 1000.0f);
  lv_arc_set_value(a, v);
  lv_obj_set_style_arc_opa(a, v > 0 ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_INDICATOR);
}

// Filled triangle hint above/below a picker list, as andig's listArrows() (16 x 10 design px).
void arrowDrawCb(lv_event_t *e) {
  lv_obj_t *o = lv_event_get_current_target_obj(e);
  bool up = lv_event_get_user_data(e) != nullptr;
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  lv_draw_triangle_dsc_t d;
  lv_draw_triangle_dsc_init(&d);
  d.color = lv_color_hex(C_DIM);
  d.opa = LV_OPA_COVER;
  int32_t tip = up ? a.y1 : a.y2, base = up ? a.y2 : a.y1;
  d.p[0].x = (a.x1 + a.x2) / 2;
  d.p[0].y = tip;
  d.p[1].x = a.x1;
  d.p[1].y = base;
  d.p[2].x = a.x2;
  d.p[2].y = base;
  lv_draw_triangle(lv_event_get_layer(e), &d);
}

lv_obj_t *arrow(lv_obj_t *parent, bool up, float designTop) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, P(16), P(10));
  lv_obj_align(o, LV_ALIGN_TOP_MID, 0, P(designTop));
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(o, arrowDrawCb, LV_EVENT_DRAW_MAIN, up ? (void *)1 : nullptr);
  return o;
}

void showIf(lv_obj_t *o, bool shown) {
  if (shown)
    lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

// A picker as in andig/evcc-knob: entries 38 design px apart, the chosen one large and green
// in the centre, its neighbours small and grey; the 270-degree ring has one segment per entry,
// the chosen one green. Turning slides the list one row: the incoming entry grows and turns
// green, the outgoing one shrinks. Arrows hint that there are entries above/below.
constexpr int PICK_MAX = 8;
constexpr float PICK_ROW = 38, PICK_TOP = 62, PICK_HEIGHT = 116;

struct Picker {
  lv_obj_t *scr = nullptr, *hotspot = nullptr, *list = nullptr, *up = nullptr, *down = nullptr;
  lv_obj_t *seg[PICK_MAX] = {}, *lbl[PICK_MAX] = {};
  int count = 0, edit = 0;
  float pos = 0, animFrom = 0;
  bool locked = false;  // only the chosen entry is shown (a change is in flight)

  void build(lv_event_cb_t tapCb) {
    scr = roundScreen();
    hotspot = fullHotspot(scr);
    lv_obj_add_event_cb(hotspot, tapCb, LV_EVENT_CLICKED, nullptr);
    // Entries are drawn only between the arrows.
    list = lv_obj_create(scr);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, SZ(), P(PICK_HEIGHT));
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, P(PICK_TOP));
    lv_obj_remove_flag(list, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    up = arrow(scr, true, 46);
    down = arrow(scr, false, 184);
  }

  void setItems(const std::vector<std::string> &items, int selected) {
    for (int i = 0; i < count; i++) {
      lv_obj_delete(seg[i]);
      lv_obj_delete(lbl[i]);
    }
    count = std::min((int)items.size(), PICK_MAX);
    float step = 270.0f / (count > 0 ? count : 1);
    for (int i = 0; i < count; i++) {
      seg[i] = arcObj(scr);
      lv_arc_set_rotation(seg[i], 135);
      lv_obj_set_style_arc_opa(seg[i], LV_OPA_TRANSP, LV_PART_INDICATOR);
      lv_arc_set_bg_angles(seg[i], (int)lroundf(i * step + 5), (int)lroundf((i + 1) * step - 5));
      lbl[i] = label(list, F().large, C_GREY);
      lv_label_set_text(lbl[i], items[i].c_str());
    }
    edit = std::min(std::max(selected, 0), std::max(count - 1, 0));
    locked = false;
    lv_anim_delete(this, nullptr);
    layout(edit);
  }

  // Places every entry for the list scrolled to position p (an entry index, fractional while
  // sliding).
  void layout(float p) {
    pos = p;
    int h = F().large->line_height;
    float small = (float)F().unit->line_height / h;
    for (int i = 0; i < count; i++) {
      float d = fabsf(i - p);
      bool shown = d < 2.5f && !(locked && i != edit);
      showIf(lbl[i], shown);
      if (!shown) continue;
      float t = std::min(d, 1.0f);  // 0 = chosen, 1 = neighbour
      int w = textWidth(lbl[i]);
      // Long titles stay small even when chosen, as andig's do, so they fit inside the ring.
      float chosen = w < P(190) ? 1.0f : small;
      float scale = chosen + (small - chosen) * t;
      lv_obj_set_style_transform_pivot_x(lbl[i], w / 2, 0);
      lv_obj_set_style_transform_pivot_y(lbl[i], h / 2, 0);
      lv_obj_set_style_transform_scale(lbl[i], (int)lroundf(scale * 256), 0);
      lv_obj_set_style_text_color(lbl[i], lv_color_mix(lv_color_hex(C_GREY), lv_color_hex(C_GREEN), (uint8_t)lroundf(255 * t)), 0);
      int centre = P(120 + (i - p) * PICK_ROW) - P(PICK_TOP);
      lv_obj_set_pos(lbl[i], SZ() / 2 - w / 2, centre - h / 2);
    }
    for (int i = 0; i < count; i++) {
      lv_obj_set_style_arc_color(seg[i], lv_color_hex(i == edit ? C_GREEN : C_SEG), LV_PART_MAIN);
    }
    showIf(up, !locked && edit > 0);
    showIf(down, !locked && edit < count - 1);
  }

  static void animCb(lv_anim_t *a, int32_t v) {
    Picker *pk = (Picker *)lv_anim_get_user_data(a);
    pk->layout(pk->animFrom + (pk->edit - pk->animFrom) * v / 1024.0f);
  }

  // One entry up (-1) or down (+1); stops at the ends, as andig's list does.
  void step(int dir) {
    int next = std::min(std::max(edit + dir, 0), count - 1);
    if (locked) return;
    if (next == edit) {
      hapticPlay(HAPTIC_BUMP);  // first or last entry
      return;
    }
    hapticPlay(HAPTIC_TICK);
    edit = next;
    animFrom = pos;
    lv_anim_delete(this, nullptr);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, this);
    lv_anim_set_user_data(&a, this);
    lv_anim_set_values(&a, 0, 1024);
    lv_anim_set_duration(&a, PICK_ANIM_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_custom_exec_cb(&a, animCb);
    lv_anim_start(&a);
  }

  void lock() {
    locked = true;
    lv_anim_delete(this, nullptr);
    layout(edit);
  }
};

// Picker taps mirror the knob (D-006): above the centre row steps up, below steps down, the
// centre row confirms.
int pickerTapDir(Picker &pk) {
  lv_point_t pt;
  lv_indev_get_point(lv_indev_active(), &pt);
  lv_area_t a;
  lv_obj_get_coords(pk.scr, &a);
  int dy = pt.y - (a.y1 + SZ() / 2);
  return dy < -P(PICK_ROW / 2) ? -1 : dy > P(PICK_ROW / 2) ? 1 : 0;
}

// -- Shared module state ----------------------------------------------------

lv_group_t *gGroup;
lv_obj_t *gCurFocus;
void focusOnly(lv_obj_t *obj) {
  if (gCurFocus == obj) {
    lv_group_focus_obj(obj);
    return;
  }
  if (gCurFocus) lv_group_remove_obj(gCurFocus);
  lv_group_add_obj(gGroup, obj);
  lv_group_focus_obj(obj);
  gCurFocus = obj;
}

Screen gScreen = SCREEN_ENERGY;
EvccState gState;
Config gConfig;
lv_obj_t *gScrHome, *gScrLimit, *gScrEnergy, *gScrPlan;
Picker gModePick, gLpPick;

int gLimitPreview = 0;
uint32_t gLastActivity = 0;
int gLpSwitchTo = 0;        // loadpoint picked, waiting for its first data
bool gLpChanged = false;    // tells main to save and switch to gLpSwitchTo

void enterHome();
void enterMode(int dir);
void enterLimit();
void enterLoadpoints();
void enterEnergy();
void enterPlan();
void enterScreen(Screen screen);

// Set by a swipe for the next screen load: the new page slides in following the finger.
lv_screen_load_anim_t gSlide = LV_SCREEN_LOAD_ANIM_NONE;
constexpr uint32_t SLIDE_MS = 400;  // slow enough to read as motion at the panel's ~6 frames/s

// Page dots: one fixed set on the top layer for Home, Energy flow and Plan. They stay in place;
// during a slide the highlight moves from the old dot to the new one (white <-> grey).
lv_obj_t *gDots[3];
int gDotFrom = -1, gDotTo = -1;  // highlighted dot before / after the current load, -1 = none

void dotFadeCb(void *, int32_t v) {
  for (int i = 0; i < 3; i++) {
    lv_color_t c = lv_color_hex(C_DIM);
    if (i == gDotTo) c = lv_color_mix(lv_color_hex(C_WHITE), lv_color_hex(C_DIM), (uint8_t)v);
    else if (i == gDotFrom) c = lv_color_mix(lv_color_hex(C_DIM), lv_color_hex(C_WHITE), (uint8_t)v);
    lv_obj_set_style_bg_color(gDots[i], c, 0);
  }
}

void buildPageDots() {
  for (int i = 0; i < 3; i++) {
    gDots[i] = dotObj(lv_layer_top(), P(5), C_DIM);
    lv_obj_align(gDots[i], LV_ALIGN_TOP_MID, P((i - 1) * 10), P(204) - P(5) / 2);
    lv_obj_add_flag(gDots[i], LV_OBJ_FLAG_HIDDEN);
  }
}

// Shows the dots on the three pages (hidden elsewhere) and moves the highlight to gScreen's.
void updatePageDots(bool slide) {
  bool page = gScreen == SCREEN_HOME || gScreen == SCREEN_ENERGY || gScreen == SCREEN_PLAN;
  for (lv_obj_t *d : gDots) {
    if (page)
      lv_obj_remove_flag(d, LV_OBJ_FLAG_HIDDEN);
    else
      lv_obj_add_flag(d, LV_OBJ_FLAG_HIDDEN);
  }
  int to = page ? (gScreen == SCREEN_ENERGY ? 1 : gScreen == SCREEN_PLAN ? 2 : 0) : -1;
  lv_anim_delete(gDots, dotFadeCb);
  gDotFrom = slide ? gDotTo : -1;
  gDotTo = to;
  if (!page) return;
  if (gDotFrom < 0 || gDotFrom == gDotTo) {
    dotFadeCb(nullptr, 255);
    return;
  }
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, gDots);
  lv_anim_set_exec_cb(&a, dotFadeCb);
  lv_anim_set_values(&a, 0, 255);
  lv_anim_set_duration(&a, SLIDE_MS);
  lv_anim_start(&a);
}

void loadScreen(lv_obj_t *scr) {
  updatePageDots(gSlide != LV_SCREEN_LOAD_ANIM_NONE);
  if (gSlide != LV_SCREEN_LOAD_ANIM_NONE)
    lv_screen_load_anim(scr, gSlide, SLIDE_MS, 0, false);
  else
    lv_screen_load(scr);
  gSlide = LV_SCREEN_LOAD_ANIM_NONE;
}

// Swipe left/right moves between the pages Home, Energy flow and Plan (andig/evcc-knob),
// stopping at the first and last page. Every other swipe (up/down anywhere, left/right outside
// those pages) does nothing; none of them counts as a tap on release.
lv_obj_t *gPageRing[3];
int pageIndex(Screen s) { return s == SCREEN_ENERGY ? 1 : s == SCREEN_PLAN ? 2 : 0; }

void swipeCb(lv_event_t *) {
  lv_indev_t *indev = lv_indev_active();
  lv_dir_t dir = lv_indev_get_gesture_dir(indev);
  lv_indev_wait_release(indev);  // no tap on release
  if (dir != LV_DIR_LEFT && dir != LV_DIR_RIGHT) return;
  Screen next = pageAfterSwipe(gScreen, dir == LV_DIR_LEFT ? 1 : -1);
  if (next == gScreen) {
    // Past the first or last page: a bump (other screens don't swipe at all).
    if (gScreen == SCREEN_HOME || gScreen == SCREEN_ENERGY || gScreen == SCREEN_PLAN)
      hapticPlay(HAPTIC_BUMP);
    return;
  }
  gSlide = dir == LV_DIR_LEFT ? LV_SCREEN_LOAD_ANIM_MOVE_LEFT : LV_SCREEN_LOAD_ANIM_MOVE_RIGHT;
  // Rings are the expensive part of a redraw: only text and dots slide, the new page's ring
  // appears once the slide is over (pageLoadedCb).
  lv_obj_add_flag(gPageRing[pageIndex(gScreen)], LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(gPageRing[pageIndex(next)], LV_OBJ_FLAG_HIDDEN);
  enterScreen(next);
}

void pageLoadedCb(lv_event_t *e) {
  lv_obj_remove_flag((lv_obj_t *)lv_event_get_user_data(e), LV_OBJ_FLAG_HIDDEN);
}

// Page dots at the bottom (inside the ring; in the gauge's gap on Home): which of the three
// swipeable pages this is. index 0 = Home, 1 = Energy flow, 2 = Plan, as pageAfterSwipe().
// Also creates the page's ring layer, gPageRing[index]: everything on the ring goes in there.
lv_obj_t *pageScreen(int index) {
  lv_obj_t *s = roundScreen();
  lv_obj_t *ring = lv_obj_create(s);
  lv_obj_remove_style_all(ring);
  lv_obj_set_size(ring, SZ(), SZ());
  lv_obj_center(ring);
  lv_obj_remove_flag(ring, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(ring, LV_OBJ_FLAG_SCROLLABLE);
  gPageRing[index] = ring;
  lv_obj_add_event_cb(s, pageLoadedCb, LV_EVENT_SCREEN_LOADED, ring);
  return s;
}

int currentMode() { return (gState.mode >= 0 && gState.mode < MODE_COUNT) ? gState.mode : MODE_OFF; }

// -- Home: SoC ring with a limit marker, mode chip, charge/connection state. --

lv_obj_t *homeGauge, *homeLimitDot;

// Charging: a light band sweeps along the green fill, the ring version of evcc's animated
// stripes on its charging SoC bar. Only the band's own arcs redraw per frame, not the ring.
// The band is a comet: SWEEP_SLICES thin arcs whose white rises from a faint tail to a fully
// white head (SWEEP_PEAK_OPA). It stays within the ring line.
constexpr float SWEEP_BAND_DEG = 45;
constexpr int SWEEP_SLICES = 12;
constexpr lv_opa_t SWEEP_PEAK_OPA = LV_OPA_COVER;
// How fast the white falls off towards the tail: 1 is linear, higher is a fainter tail.
constexpr float SWEEP_TAIL_CURVE = 0.8f;
constexpr uint32_t SWEEP_MS = 2000, SWEEP_PAUSE_MS = 200;
lv_obj_t *homeSweepArc = nullptr;  // the first slice; it also carries the animation
lv_obj_t *homeSweepSlices[SWEEP_SLICES] = {};
// Round ends of the band, like the ring's own: a dot of the ring's width at each visible end, in
// that end slice's white. Dots and not rounded slices, because the band is clipped at the start
// and end of the green fill, where the end slice changes from frame to frame.
lv_obj_t *homeSweepCap[2] = {};
lv_opa_t gSliceOpa[SWEEP_SLICES] = {};
float gSweepSpan = 0;  // degrees of the gauge (0..270) the band runs over
bool gSweepWanted = false, gAsleep = false;

void hideSweep() {
  for (lv_obj_t *slice : homeSweepSlices) lv_obj_add_flag(slice, LV_OBJ_FLAG_HIDDEN);
  for (lv_obj_t *cap : homeSweepCap) lv_obj_add_flag(cap, LV_OBJ_FLAG_HIDDEN);
}

void sweepCb(void *, int32_t v) {
  float head = v / 1000.0f * (gSweepSpan + SWEEP_BAND_DEG);
  float tail = head - SWEEP_BAND_DEG, slice = SWEEP_BAND_DEG / SWEEP_SLICES;
  int first = -1, last = -1, firstDeg = 0, lastDeg = 0;
  for (int i = 0; i < SWEEP_SLICES; i++) {
    float from = std::max(tail + i * slice, 0.0f), to = std::min(tail + (i + 1) * slice, gSweepSpan);
    int a = (int)lroundf(from), b = (int)lroundf(to);
    if (b <= a) {
      lv_obj_add_flag(homeSweepSlices[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(homeSweepSlices[i], LV_OBJ_FLAG_HIDDEN);
    lv_arc_set_bg_angles(homeSweepSlices[i], a, b);
    if (first < 0) first = i, firstDeg = a;
    last = i, lastDeg = b;
  }
  const int ends[2] = {first, last}, degs[2] = {firstDeg, lastDeg};
  for (int k = 0; k < 2; k++) {
    if (ends[k] < 0) {
      lv_obj_add_flag(homeSweepCap[k], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_set_style_bg_opa(homeSweepCap[k], gSliceOpa[ends[k]], 0);
    moveDot(homeSweepCap[k], 135.0f + degs[k]);
    lv_obj_remove_flag(homeSweepCap[k], LV_OBJ_FLAG_HIDDEN);
  }
}

// Runs the sweep while wanted and the display is on; re-targets a running one in place.
void updateSweep() {
  if (!homeSweepArc) return;  // screens not built yet (setup mode)
  bool run = gSweepWanted && !gAsleep;
  bool running = lv_anim_get(homeSweepArc, sweepCb) != nullptr;
  if (run && !running) {
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, homeSweepArc);
    lv_anim_set_exec_cb(&a, sweepCb);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_duration(&a, SWEEP_MS);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_repeat_delay(&a, SWEEP_PAUSE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_start(&a);
  } else if (!run) {
    if (running) lv_anim_delete(homeSweepArc, sweepCb);
    hideSweep();
  }
}

// span: the fill's angle (SoC known; at least 5 % so the band shows) or the whole track.
void setSweep(bool charging, float span) {
  gSweepWanted = charging;
  gSweepSpan = std::max(span, 270.0f * 0.05f);
  updateSweep();
}
lv_obj_t *homeTitleLbl, *homeValueLbl, *homeUnitLbl, *homeLine1Lbl, *homeLine2Lbl;
lv_obj_t *homeModeChip, *homeModeLbl, *homeHotspot;

void refreshHome() {
  const EvccState &s = gState;
  lv_label_set_text(homeTitleLbl, s.lpTitle.c_str());

  if (!s.valid) {
    // Unreachable: no SoC, limit or mode we don't know to be current.
    setGauge(homeGauge, 0.0f);
    setSweep(false, 0);
    lv_obj_add_flag(homeLimitDot, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(homeModeChip, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(homeValueLbl, "--");
    lv_obj_set_style_text_color(homeValueLbl, lv_color_hex(C_DIM), 0);
    lv_label_set_text(homeUnitLbl, "");
    lv_label_set_text(homeLine1Lbl, "evcc nicht erreichbar");
    lv_label_set_text(homeLine2Lbl, "");
    placeRun(homeValueLbl, homeUnitLbl, 141);
    return;
  }

  lv_obj_remove_flag(homeModeChip, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(homeModeLbl, gConfig.label[currentMode()].c_str());

  bool socShown = s.socKnown && s.connected && !std::isnan(s.carSoc);
  setGauge(homeGauge, socShown ? s.carSoc / 100.0f : 0.0f);
  setSweep(s.connected && s.charging,
           socShown ? gaugeDeg(s.carSoc / 100.0f) - gaugeDeg(0.0f) : 270.0f);
  if (socShown && s.limitPct >= 0) {
    lv_obj_remove_flag(homeLimitDot, LV_OBJ_FLAG_HIDDEN);
    moveDot(homeLimitDot, gaugeDeg(s.limitPct / 100.0f));
  } else {
    lv_obj_add_flag(homeLimitDot, LV_OBJ_FLAG_HIDDEN);
  }

  const char *vehicle = s.vehicleName.empty() ? "Auto" : s.vehicleName.c_str();
  bool dimValue = false;
  if (!s.connected) {
    lv_label_set_text(homeValueLbl, "--");
    lv_label_set_text(homeUnitLbl, "");
    lv_label_set_text(homeLine1Lbl, "Nicht verbunden");
    lv_label_set_text(homeLine2Lbl, "");
    dimValue = true;
  } else {
    if (s.charging) {
      char kw[16];
      fmtKw(kw, sizeof kw, s.chargeW, false);
      lv_label_set_text(homeValueLbl, kw);
      lv_label_set_text(homeUnitLbl, "kW");
      if (socShown)
        lv_label_set_text_fmt(homeLine1Lbl, "%s%s%d %%", vehicle, DOT, (int)s.carSoc);
      else
        lv_label_set_text(homeLine1Lbl, vehicle);
    } else if (socShown) {
      lv_label_set_text_fmt(homeValueLbl, "%d", (int)s.carSoc);
      lv_label_set_text(homeUnitLbl, "%");
      lv_label_set_text(homeLine1Lbl, vehicle);
    } else {
      lv_label_set_text(homeValueLbl, "--");
      lv_label_set_text(homeUnitLbl, "");
      lv_label_set_text(homeLine1Lbl, vehicle);
      dimValue = true;
    }
    if (s.socKnown && s.limitPct >= 0)
      lv_label_set_text_fmt(homeLine2Lbl, "Limit %d %%", s.limitPct);
    else if (!s.socKnown && s.limitKwh > 0)
      lv_label_set_text_fmt(homeLine2Lbl, "Limit %d kWh", s.limitKwh);
    else
      lv_label_set_text(homeLine2Lbl, "");
  }
  lv_obj_set_style_text_color(homeValueLbl, lv_color_hex(dimValue ? C_DIM : C_WHITE), 0);
  placeRun(homeValueLbl, homeUnitLbl, 141);  // centred: reads better than a fixed unit here
}

void homeRingTapCb(lv_event_t *) { enterLimit(); }
void homeRingHoldCb(lv_event_t *) { enterLoadpoints(); }
void homeModeChipCb(lv_event_t *) { enterMode(0); }

lv_obj_t *buildHome() {
  lv_obj_t *s = pageScreen(0);

  homeGauge = gaugeArc(gPageRing[0], C_GREEN);
  // Slice i = 0 is the tail, the last one the head.
  for (int i = 0; i < SWEEP_SLICES; i++) {
    lv_obj_t *slice = arcObj(gPageRing[0]);
    lv_arc_set_rotation(slice, 135);
    // Square ends, so neighbouring slices meet without overlapping; the band's ends get round
    // caps (homeSweepCap).
    lv_obj_set_style_arc_rounded(slice, false, LV_PART_MAIN);
    lv_obj_set_style_arc_color(slice, lv_color_hex(C_WHITE), LV_PART_MAIN);
    float shape = powf((i + 1.0f) / SWEEP_SLICES, SWEEP_TAIL_CURVE);  // faint tail, full head
    gSliceOpa[i] = (lv_opa_t)lroundf(SWEEP_PEAK_OPA * shape);
    lv_obj_set_style_arc_opa(slice, gSliceOpa[i], LV_PART_MAIN);
    lv_obj_set_style_arc_opa(slice, LV_OPA_TRANSP, LV_PART_INDICATOR);
    lv_obj_add_flag(slice, LV_OBJ_FLAG_HIDDEN);
    homeSweepSlices[i] = slice;
  }
  for (lv_obj_t *&cap : homeSweepCap) {
    cap = ringDot(gPageRing[0], ringWidth(), C_WHITE, C_WHITE, 0);
    lv_obj_add_flag(cap, LV_OBJ_FLAG_HIDDEN);
  }
  homeSweepArc = homeSweepSlices[0];
  homeLimitDot = ringDot(gPageRing[0], P(10), C_BG, C_WHITE, P(2));

  homeTitleLbl = label(s, F().small, C_GREY);
  placeCentered(homeTitleLbl, 58);  // 8 px above the design, room for the larger value (#49)
  homeValueLbl = label(s, F().home, C_WHITE);
  homeUnitLbl = label(s, F().unit, C_GREY);
  homeLine1Lbl = label(s, F().med, C_WHITE);
  placeCentered(homeLine1Lbl, 164);
  homeLine2Lbl = label(s, F().small, C_GREY);
  placeCentered(homeLine2Lbl, 181);

  // Touch mirrors the knob (D-006): a tap opens the SoC limit editor, a long press the
  // loadpoint picker. Created before the mode chip so the chip receives its own taps.
  homeHotspot = fullHotspot(s);
  lv_obj_set_style_radius(homeHotspot, LV_RADIUS_CIRCLE, 0);
  lv_obj_add_event_cb(homeHotspot, homeRingTapCb, LV_EVENT_SHORT_CLICKED, nullptr);
  lv_obj_add_event_cb(homeHotspot, homeRingHoldCb, LV_EVENT_LONG_PRESSED, nullptr);

  homeModeChip = lv_obj_create(s);
  lv_obj_remove_style_all(homeModeChip);
  lv_obj_set_size(homeModeChip, LV_SIZE_CONTENT, P(18));
  lv_obj_set_style_pad_hor(homeModeChip, P(10), 0);
  lv_obj_set_style_radius(homeModeChip, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(homeModeChip, lv_color_hex(C_PILL), 0);
  lv_obj_set_style_bg_opa(homeModeChip, LV_OPA_COVER, 0);
  lv_obj_set_ext_click_area(homeModeChip, P(8));
  lv_obj_align(homeModeChip, LV_ALIGN_TOP_MID, 0, P(74 - 9));
  lv_obj_add_flag(homeModeChip, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(homeModeChip, homeModeChipCb, LV_EVENT_CLICKED, nullptr);
  homeModeLbl = label(homeModeChip, F().med, C_GREEN);
  lv_obj_center(homeModeLbl);

  return s;
}

void enterHome() {
  gScreen = SCREEN_HOME;
  refreshHome();
  loadScreen(gScrHome);
  focusOnly(homeHotspot);
}

// -- Mode picker: rotate previews Aus/Smart/Schnell, press confirms. --------

void confirmMode() {
  hapticPlay(HAPTIC_CLICK);
  // Shown at once; the next poll from evcc confirms it. An unchanged mode sends nothing.
  if (gModePick.edit != gState.mode) {
    evccClientSetMode(gModePick.edit);
    gState.mode = gModePick.edit;
  }
  enterHome();
}

void modeTapCb(lv_event_t *) {
  int dir = pickerTapDir(gModePick);
  if (dir == 0) {
    confirmMode();
    return;
  }
  gLastActivity = lv_tick_get();
  gModePick.step(dir);
}

// Opens at the current mode, then moves dir entries (a turn on Home opens it and steps).
void enterMode(int dir) {
  std::vector<std::string> labels(gConfig.label, gConfig.label + MODE_COUNT);
  gModePick.setItems(labels, currentMode());
  gScreen = SCREEN_MODE;
  gLastActivity = lv_tick_get();
  loadScreen(gModePick.scr);
  focusOnly(gModePick.hotspot);
  if (dir != 0) gModePick.step(dir);
}

// -- Loadpoint picker: long press on Home, rotate, press switches (saved). ---

void confirmLoadpoint() {
  hapticPlay(HAPTIC_CLICK);
  int lp = gLpPick.edit + 1;
  if (lp == gConfig.loadpoint) {
    enterHome();
    return;
  }
  // The picker shows only the new loadpoint until its first data is in.
  gLpSwitchTo = lp;
  gLpChanged = true;
  gLastActivity = lv_tick_get();
  gLpPick.lock();
}

void lpTapCb(lv_event_t *) {
  if (gLpSwitchTo) return;
  int dir = pickerTapDir(gLpPick);
  if (dir == 0) {
    confirmLoadpoint();
    return;
  }
  gLastActivity = lv_tick_get();
  gLpPick.step(dir);
}

void enterLoadpoints() {
  if (!gState.valid || gState.lpTitles.empty()) return;
  hapticPlay(HAPTIC_CLICK);  // the long press was recognised
  gLpPick.setItems(gState.lpTitles, gConfig.loadpoint - 1);
  gLpSwitchTo = 0;
  gScreen = SCREEN_LOADPOINT;
  gLastActivity = lv_tick_get();
  loadScreen(gLpPick.scr);
  focusOnly(gLpPick.hotspot);
}

// -- SoC limit editor: rotate +-5, clamped 0-100% / 0-60kWh, press confirms. --

lv_obj_t *limitHotspot, *limitArc, *limitSocArc, *limitDot;
lv_obj_t *limitCaptionLbl, *limitValueLbl, *limitUnitLbl, *limitNowLbl, *limitHintLbl;

void renderLimitPreview() {
  const EvccState &s = gState;
  int maxValue = s.socKnown ? 100 : 60;
  setGauge(limitArc, gLimitPreview / (float)maxValue);
  moveDot(limitDot, gaugeDeg(gLimitPreview / (float)maxValue));

  bool socShown = s.socKnown && s.connected && !std::isnan(s.carSoc);
  // Bright green: charged so far, up to the previewed limit; dark green: still to charge.
  setGauge(limitSocArc, socShown ? fminf(s.carSoc, (float)gLimitPreview) / 100.0f : 0.0f);

  lv_label_set_text(limitCaptionLbl, s.socKnown ? "Ladelimit" : "Ladeziel");
  lv_label_set_text_fmt(limitValueLbl, "%d", gLimitPreview);
  lv_label_set_text(limitUnitLbl, s.socKnown ? "%" : "kWh");
  placeRun(limitValueLbl, limitUnitLbl, 132, widestFor(lv_label_get_text(limitUnitLbl)));
  if (socShown)
    lv_label_set_text_fmt(limitNowLbl, "aktuell %d %%", (int)s.carSoc);
  else
    lv_label_set_text(limitNowLbl, "");
}

void confirmLimit() {
  hapticPlay(HAPTIC_CLICK);
  const EvccState &s = gState;
  int current = s.socKnown ? s.limitPct : s.limitKwh;
  if (gLimitPreview != current) {
    evccClientSetLimit(gLimitPreview, s.socKnown);
    (s.socKnown ? gState.limitPct : gState.limitKwh) = gLimitPreview;
  }
  enterHome();
}

void limitTapCb(lv_event_t *) { confirmLimit(); }

lv_obj_t *buildLimit() {
  lv_obj_t *s = roundScreen();

  limitHotspot = fullHotspot(s);
  lv_obj_add_event_cb(limitHotspot, limitTapCb, LV_EVENT_CLICKED, nullptr);  // tap = press

  // 270-degree gauge tracking the live-edited value, plus the charged share on top.
  limitArc = gaugeArc(s, C_DARKGREEN);
  limitSocArc = gaugeArc(s, C_GREEN);
  lv_obj_set_style_arc_opa(limitSocArc, LV_OPA_TRANSP, LV_PART_MAIN);
  limitDot = ringDot(s, P(16), C_WHITE, C_WHITE, 0);

  limitCaptionLbl = label(s, F().small, C_GREY);
  placeCentered(limitCaptionLbl, 72);
  limitValueLbl = label(s, F().num60, C_WHITE);
  limitUnitLbl = label(s, F().unit, C_GREY);
  limitNowLbl = label(s, F().med, C_WHITE);
  placeCentered(limitNowLbl, 155);
  limitHintLbl = label(s, F().small, C_GREY);
  lv_label_set_text(limitHintLbl, "Dr\xC3\xBC" "cken zum Setzen");
  placeCentered(limitHintLbl, 175);

  return s;
}

void enterLimit() {
  gScreen = SCREEN_LIMIT;
  gLimitPreview = gState.socKnown ? (gState.limitPct >= 0 ? gState.limitPct : 0)
                                   : (gState.limitKwh >= 0 ? gState.limitKwh : 0);
  gLastActivity = lv_tick_get();
  renderLimitPreview();
  loadScreen(gScrLimit);
  focusOnly(limitHotspot);
}

// -- Energy flow: self-sufficiency ring plus grid/home/car/battery rows. ----

lv_obj_t *energyArcs[3], *energyIdleArc;
lv_obj_t *energyHotspot, *energyPvLbl, *energyPvUnitLbl, *energyCaptionLbl;
lv_obj_t *energyNames[4], *energyValues[4];
lv_obj_t *energyPvIcon, *energyIcons[4];
constexpr float ENERGY_ROW_Y[4] = {106, 126, 145, 165};
// Row labels start here (design px); their icons sit left of it, clear of the ring.
constexpr float ENERGY_LABEL_X = 52;

void refreshEnergy() {
  const EvccState &s = gState;
  // evcc's "In" bar as a ring: where the power comes from right now. Solar, battery discharge
  // and grid import, each its share of the ring from 12 o'clock, with 2-degree gaps. Export,
  // battery charging, house and car are "Out" flows and only in the rows.
  // evcc signs: grid > 0 is import, battery > 0 is discharge.
  auto w = [](float v) { return std::isnan(v) ? 0.0f : v; };
  float pv = w(s.pvW), grid = w(s.gridW), batt = w(s.battW);
  float parts[3] = {std::max(pv, 0.0f), std::max(batt, 0.0f), std::max(grid, 0.0f)};
  float total = parts[0] + parts[1] + parts[2];
  showIf(energyIdleArc, total <= 0);  // nothing comes in: one grey ring
  float from = 0;
  for (int i = 0; i < 3; i++) {
    float span = total > 0 ? parts[i] / total * 360.0f : 0;
    showIf(energyArcs[i], span > 4);
    if (span > 4) lv_arc_set_bg_angles(energyArcs[i], (int)lroundf(from + 2), (int)lroundf(from + span - 2));
    from += span;
  }

  char kw[16];
  fmtKw(kw, sizeof kw, s.pvW, false);
  lv_label_set_text(energyPvLbl, kw);
  // Sun, value and unit as one line, centred for the widest value; only the digits change.
  int x = placeRun(energyPvLbl, energyPvUnitLbl, 85, widestFor("kW"));
  int shift = ((int)((const lv_image_dsc_t *)lv_image_get_src(energyPvIcon))->header.w + P(5)) / 2;
  lv_obj_set_x(energyPvLbl, lv_obj_get_style_x(energyPvLbl, LV_PART_MAIN) + shift);
  lv_obj_set_x(energyPvUnitLbl, lv_obj_get_style_x(energyPvUnitLbl, LV_PART_MAIN) + shift);
  placeIcon(energyPvIcon, energyPvLbl, x + shift, 85);

  float watts[4] = {s.gridW, s.homeW, s.connected ? s.chargeW : NAN, s.battW};
  lv_label_set_text(energyNames[2], s.connected && !s.vehicleName.empty() ? s.vehicleName.c_str() : "Auto");
  for (int i = 0; i < 4; i++) {
    // Battery from its own side, as andig/evcc-knob: "+" = charging (evcc's sign is the reverse).
    fmtKw(kw, sizeof kw, i == 3 ? -watts[i] : watts[i], i == 3);
    if (std::isnan(watts[i]))
      lv_label_set_text(energyValues[i], "--");
    else
      lv_label_set_text_fmt(energyValues[i], "%s kW", kw);
  }

  bool battery = gConfig.showHomeBatt && !std::isnan(s.battSoc);
  for (lv_obj_t *o : {energyNames[3], energyValues[3], energyCaptionLbl, energyIcons[3]}) {
    if (battery)
      lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else
      lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  }
  if (battery) {
    lv_label_set_text_fmt(energyCaptionLbl, "Batterie %d %%", (int)s.battSoc);
    // evcc's battery icon shows the SoC as its fill; nearest of five levels.
    const lv_image_dsc_t *levels[5] = {ICON(battery0, row), ICON(battery25, row), ICON(battery50, row),
                                       ICON(battery75, row), ICON(battery100, row)};
    int level = (int)lroundf(std::min(std::max(s.battSoc, 0.0f), 100.0f) / 25.0f);
    lv_image_set_src(energyIcons[3], levels[level]);
  }
}

void energyTapCb(lv_event_t *) { enterHome(); }

lv_obj_t *buildEnergy() {
  lv_obj_t *s = pageScreen(1);

  const uint32_t colors[3] = {C_GREEN, C_BATTERY, C_GREY};
  for (int i = 0; i < 4; i++) {
    lv_obj_t *a = arcObj(gPageRing[1]);
    lv_obj_set_style_arc_rounded(a, false, LV_PART_MAIN);  // square ends, as in the design
    lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(i < 3 ? colors[i] : C_GREY), LV_PART_MAIN);
    if (i < 3)
      energyArcs[i] = a;
    else
      energyIdleArc = a;
  }
  lv_arc_set_bg_angles(energyIdleArc, 2, 358);
  energyHotspot = fullHotspot(s);
  lv_obj_add_event_cb(energyHotspot, energyTapCb, LV_EVENT_CLICKED, nullptr);

  energyPvLbl = label(s, F().num48, C_GREEN);
  energyPvUnitLbl = label(s, F().med, C_GREY);
  lv_label_set_text(energyPvUnitLbl, "kW");  // the green sun icon says it is solar

  const char *names[4] = {"Netz", "Zuhause", "Auto", "Batterie"};
  for (int i = 0; i < 4; i++) {
    energyNames[i] = label(s, F().med, C_GREY);
    lv_label_set_text(energyNames[i], names[i]);
    lv_obj_set_style_text_align(energyNames[i], LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(energyNames[i], LV_ALIGN_TOP_LEFT, P(ENERGY_LABEL_X), topForBaseline(energyNames[i], ENERGY_ROW_Y[i]));
    energyValues[i] = label(s, F().med, C_WHITE);
    lv_obj_set_style_text_align(energyValues[i], LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(energyValues[i], LV_ALIGN_TOP_RIGHT, -(SZ() - P(195)),
                 topForBaseline(energyValues[i], ENERGY_ROW_Y[i]));
  }

  energyCaptionLbl = label(s, F().small, C_GREY);
  placeCentered(energyCaptionLbl, 185);

  // evcc's icons: sources in their ring colour (sun, pylon, battery), consumers grey.
  energyPvIcon = iconObj(s, ICON(sun, big), C_GREEN);
  const lv_image_dsc_t *rowIcons[4] = {ICON(powersupply, row), ICON(home, row), ICON(car3, row),
                                       ICON(battery50, row)};
  const uint32_t rowColors[4] = {C_GREY, C_GREY, C_GREY, C_BATTERY};
  for (int i = 0; i < 4; i++) {
    energyIcons[i] = iconObj(s, rowIcons[i], rowColors[i]);
    placeIcon(energyIcons[i], energyNames[i], P(ENERGY_LABEL_X), ENERGY_ROW_Y[i]);
  }

  return s;
}

void enterEnergy() {
  gScreen = SCREEN_ENERGY;
  refreshEnergy();
  loadScreen(gScrEnergy);
  focusOnly(energyHotspot);
}

// -- Plan: 24h hourly ring, departure time, target, charge window. ----------

SegRing planRing;
lv_obj_t *planNowDot;
lv_obj_t *planHotspot, *planCaptionLbl, *planTimeLbl, *planTargetLbl, *planNoPlanLbl, *planHintLbl;

void refreshPlan() {
  const EvccState &s = gState;
  lv_opa_t opa = s.valid ? LV_OPA_COVER : LV_OPA_50;
  // andig's 24 h clock, midnight on top (segment h = hour h): the hours evcc plans to charge in
  // bright green, the cheapest third of the price range dark green (all hours with a flat
  // price), other hours grey; hours without a price forecast are not drawn.
  PlanColor colors[24];
  planRingColors(s.planHours, s.planHourCount, s.planFrom, s.planTo, colors);
  for (int h = 0; h < PLAN_HOURS; h++) {
    showIf(planRing.seg[h], colors[h] != PLAN_NONE);
    planRing.color(h, colors[h] == PLAN_PLANNED ? C_GREEN : colors[h] == PLAN_CHEAP ? C_DARKGREEN : C_SEG, opa);
  }
  // White dot at the current time, once the clock is set.
  time_t now = time(nullptr);
  struct tm local;
  bool clock = now > 1700000000 && localtime_r(&now, &local);
  showIf(planNowDot, clock);
  if (clock) moveDot(planNowDot, (local.tm_hour * 60 + local.tm_min) / 4.0f - 90);

  bool plan = s.connected && s.hasPlan;
  for (lv_obj_t *o : {planCaptionLbl, planTimeLbl, planTargetLbl}) {
    if (plan)
      lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else
      lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_text_opa(o, opa, 0);
  }
  if (plan)
    lv_obj_add_flag(planNoPlanLbl, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_remove_flag(planNoPlanLbl, LV_OBJ_FLAG_HIDDEN);

  // "Kein Plan" is centred on the panel; with the hint below, the two lines are centred together.
  if (!s.connected) {
    lv_label_set_text(planHintLbl, "Auto zum Planen anschlie\xC3\x9F" "en");
    placeCentered(planNoPlanLbl, 116);
    placeCentered(planHintLbl, 146);
  } else {
    lv_label_set_text(planHintLbl, "");
    placeCentered(planNoPlanLbl, 130);
  }
  if (!plan) return;

  lv_label_set_text(planTimeLbl, s.departure.c_str());
  char target[24] = "";
  if (s.socKnown && s.targetPct > 0)
    snprintf(target, sizeof target, "Ziel %d %%", s.targetPct);
  else if (!s.socKnown && s.targetKwh > 0)
    snprintf(target, sizeof target, "Ziel %d kWh", s.targetKwh);
  if (!s.planWindow.empty())
    lv_label_set_text_fmt(planTargetLbl, "%s%s%s", target, target[0] ? DOT : "", s.planWindow.c_str());
  else
    lv_label_set_text(planTargetLbl, target);
}

void planTapCb(lv_event_t *) { enterHome(); }

lv_obj_t *buildPlan() {
  lv_obj_t *s = pageScreen(2);

  planRing.build(gPageRing[2], PLAN_HOURS, 2.0f, false);  // square ends, as in the design
  planNowDot = ringDot(gPageRing[2], P(6), C_WHITE, C_WHITE, 0);
  planHotspot = fullHotspot(s);
  lv_obj_add_event_cb(planHotspot, planTapCb, LV_EVENT_CLICKED, nullptr);

  planCaptionLbl = label(s, F().small, C_GREY);
  lv_label_set_text(planCaptionLbl, "Abfahrt");
  placeCentered(planCaptionLbl, 79);
  planTimeLbl = label(s, F().num48, C_WHITE);
  placeCentered(planTimeLbl, 125);
  planTargetLbl = label(s, F().med, C_WHITE);
  placeCentered(planTargetLbl, 150);

  planNoPlanLbl = label(s, F().large, C_DIM);
  lv_label_set_text(planNoPlanLbl, "Kein Plan");
  placeCentered(planNoPlanLbl, 130);
  planHintLbl = label(s, F().small, C_GREY);
  placeCentered(planHintLbl, 160);

  return s;
}

void enterPlan() {
  gScreen = SCREEN_PLAN;
  refreshPlan();
  loadScreen(gScrPlan);
  focusOnly(planHotspot);
}

void enterScreen(Screen screen) {
  switch (screen) {
    case SCREEN_HOME:
      enterHome();
      break;
    case SCREEN_MODE:
      enterMode(0);
      break;
    case SCREEN_LIMIT:
      enterLimit();
      break;
    case SCREEN_LOADPOINT:
      enterLoadpoints();
      break;
    case SCREEN_ENERGY:
      enterEnergy();
      break;
    case SCREEN_PLAN:
      enterPlan();
      break;
  }
}

// The notice: a dark pill with one line of small text, above the page dots, on the top layer (so
// it stays put while screens slide) and under the sleep layer. It takes no input.
lv_obj_t *gNotice = nullptr;
lv_timer_t *gNoticeTimer = nullptr;

void buildNotice() {
  gNotice = label(lv_layer_top(), F().small, C_WHITE);
  lv_obj_set_style_bg_color(gNotice, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(gNotice, LV_OPA_80, 0);
  lv_obj_set_style_radius(gNotice, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_pad_hor(gNotice, P(10), 0);
  lv_obj_set_style_pad_ver(gNotice, P(3), 0);
  lv_obj_remove_flag(gNotice, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(gNotice, LV_ALIGN_TOP_MID, 0, P(176));
  lv_obj_add_flag(gNotice, LV_OBJ_FLAG_HIDDEN);
}

void noticeTimeoutCb(lv_timer_t *) {
  lv_obj_add_flag(gNotice, LV_OBJ_FLAG_HIDDEN);
  gNoticeTimer = nullptr;
}

}  // namespace

void uiScreensShowNotice(const char *text, uint32_t forMs) {
  if (!gNotice) return;
  if (gNoticeTimer) {
    lv_timer_delete(gNoticeTimer);
    gNoticeTimer = nullptr;
  }
  if (!text || !*text) {
    lv_obj_add_flag(gNotice, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_label_set_text(gNotice, text);
  lv_obj_remove_flag(gNotice, LV_OBJ_FLAG_HIDDEN);
  if (forMs) {
    gNoticeTimer = lv_timer_create(noticeTimeoutCb, forMs, nullptr);
    lv_timer_set_repeat_count(gNoticeTimer, 1);
  }
}

void uiScreensBegin(const Config &cfg) {
  gConfig = cfg;
  gGroup = lv_group_create();

  gScrHome = buildHome();
  gModePick.build(modeTapCb);
  gLpPick.build(lpTapCb);
  gScrLimit = buildLimit();
  gScrEnergy = buildEnergy();
  gScrPlan = buildPlan();
  buildPageDots();  // before the sleep layer (gBlank), which must cover them
  buildNotice();

  enterEnergy();
}

// Whether the shown loadpoint has a car plugged in, from the last valid state (issue #43). A new
// loadpoint only sets it, so switching loadpoints never counts as plugging in or out.
bool gCarConnected = false;
int gCarLoadpoint = 0;

void enterPage(Screen page) {
  if (page == SCREEN_HOME) enterHome();
  else if (page == SCREEN_ENERGY) enterEnergy();
}

// While the display is off, an all-black layer covers everything, so no still image sits on the
// panel (and nothing behind it needs drawing). It also takes the touch that wakes the display.
lv_obj_t *gBlank = nullptr;

void uiScreensSetAsleep(bool asleep) {
  gAsleep = asleep;
  if (!homeSweepArc) return;  // screens not built yet (setup mode)
  updateSweep();
  if (!gBlank) {
    gBlank = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(gBlank);
    lv_obj_set_size(gBlank, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(gBlank, lv_color_black(), 0);
    lv_obj_add_flag(gBlank, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(gBlank, LV_OBJ_FLAG_HIDDEN);
  }
  if (asleep) {
    lv_obj_set_style_bg_opa(gBlank, LV_OPA_TRANSP, 0);  // picture stays visible while it fades
    lv_obj_remove_flag(gBlank, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(gBlank, LV_OBJ_FLAG_HIDDEN);
    // Wake on the page for the car state (issue #43), if one of the pages was showing.
    if (gCarLoadpoint && (gScreen == SCREEN_HOME || gScreen == SCREEN_ENERGY || gScreen == SCREEN_PLAN)) {
      Screen page = pageForCar(gCarConnected);
      if (page != gScreen) enterPage(page);
    }
    lv_refr_now(nullptr);  // draw the picture before the backlight comes on
  }
}

void uiScreensCoverBlack() {
  if (gBlank && gAsleep) lv_obj_set_style_bg_opa(gBlank, LV_OPA_COVER, 0);
}

void uiScreensSetState(const EvccState &state, const Config &cfg) {
  gState = state;
  gConfig = cfg;
  if (gScreen == SCREEN_LOADPOINT && gLpSwitchTo && state.valid && state.loadpoint == gLpSwitchTo) {
    gLpSwitchTo = 0;
    gCarLoadpoint = state.loadpoint;
    gCarConnected = state.connected;
    enterHome();
    return;
  }
  if (state.valid) {
    bool was = gCarLoadpoint == state.loadpoint ? gCarConnected : state.connected;
    // Right after boot nothing is known yet: a car already plugged in counts as connecting, so
    // the first data turns the start page (Energy flow) into Home.
    if (gCarLoadpoint == 0) was = false;
    gCarLoadpoint = state.loadpoint;
    gCarConnected = state.connected;
    Screen next = pageAfterCarChange(gScreen, was, state.connected);
    if (next != gScreen && !gAsleep) {
      enterPage(next);
      return;
    }
  }
  switch (gScreen) {
    case SCREEN_HOME:
      refreshHome();
      break;
    case SCREEN_ENERGY:
      refreshEnergy();
      break;
    case SCREEN_PLAN:
      refreshPlan();
      break;
    default:
      break;  // Pickers and the limit editor only show the local preview while editing.
  }
}

Screen uiScreensCurrent() { return gScreen; }

void uiScreensHandleRotate(int dir) {
  if (dir == 0) return;
  switch (gScreen) {
    case SCREEN_HOME:
      if (gState.valid) enterMode(dir);
      break;
    case SCREEN_MODE:
      gLastActivity = lv_tick_get();
      gModePick.step(dir);
      break;
    case SCREEN_LOADPOINT:
      if (gLpSwitchTo) break;
      gLastActivity = lv_tick_get();
      gLpPick.step(dir);
      break;
    case SCREEN_LIMIT: {
      int next = nextLimitValue(gLimitPreview, dir, gState.socKnown);
      hapticPlay(next == gLimitPreview ? HAPTIC_BUMP : HAPTIC_TICK);  // bump at 0 / 100 %
      gLimitPreview = next;
      gLastActivity = lv_tick_get();
      renderLimitPreview();
      break;
    }
    default:
      break;  // Energy flow / Plan don't respond to rotation.
  }
}

void uiScreensHandlePress(bool pressed, uint32_t pressDurationMs) {
  if (!pressed) return;
  switch (gScreen) {
    case SCREEN_HOME:
      enterScreen(homeScreenFor(true, pressDurationMs));
      break;
    case SCREEN_MODE:
      confirmMode();
      break;
    case SCREEN_LIMIT:
      confirmLimit();
      break;
    case SCREEN_LOADPOINT:
      if (!gLpSwitchTo) confirmLoadpoint();
      break;
    case SCREEN_ENERGY:
    case SCREEN_PLAN:
      enterHome();
      break;
  }
}

void uiScreensTick() {
  // Read the clock here: a timestamp taken before the input was handled would be older
  // than gLastActivity, wrap around, and confirm the preview immediately.
  uint32_t idle = lv_tick_elaps(gLastActivity);
  // A picker or the limit editor left alone closes without changing anything; only a press
  // (or a tap on the centre row) takes the choice.
  if (gScreen == SCREEN_MODE && idle > PICKER_IDLE_MS) {
    // Without a press (1.8"), turning is enough: the chosen mode is taken when the picker closes.
    if (KNOB_HAS_PRESS)
      enterHome();
    else
      confirmMode();
  } else if (gScreen == SCREEN_LOADPOINT && gLpSwitchTo && idle > SWITCH_TIMEOUT_MS) {
    gLpSwitchTo = 0;  // its data never came: show Home anyway
    enterHome();
  } else if (gScreen == SCREEN_LOADPOINT && !gLpSwitchTo && idle > PICKER_IDLE_MS) {
    enterHome();
  } else if (gScreen == SCREEN_LIMIT && idle > LIMIT_IDLE_MS) {
    enterHome();  // left alone: closes without writing, as in andig/evcc-knob
  }
}

bool uiScreensTakeLoadpointChange(int &loadpoint) {
  if (!gLpChanged) return false;
  gLpChanged = false;
  loadpoint = gLpSwitchTo;
  return true;
}
