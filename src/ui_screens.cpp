#include "ui_screens.h"

#include <lvgl.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "evcc_client.h"

namespace {

// Both target boards are square panels (480x480 / 360x360).
int SZ() { return lv_display_get_horizontal_resolution(lv_display_get_default()); }

constexpr int RING_TICKS = 16;
constexpr uint32_t MODE_IDLE_MS = 3000;
constexpr uint32_t LIMIT_IDLE_MS = 3000;

// Home screen vertical stack: name -> center value -> sub label -> mode chip.
constexpr int HOME_NAME_H = 17;
constexpr int HOME_GAP1 = 4;
constexpr int HOME_CENTER_H = 56;
constexpr int HOME_GAP2 = 4;
constexpr int HOME_SUB_H = 34;
constexpr int HOME_GAP3 = 8;
constexpr int HOME_CHIP_H = 26;

// Energy flow vertical stack: headline -> "Sonne" word -> flow rows -> caption.
constexpr int ENERGY_HEAD_H = 33;
constexpr int ENERGY_ROW_H = 24;
constexpr int ENERGY_ROW_GAP = 3;
constexpr int ENERGY_ROW_COUNT = 4;

// Plan screen vertical stack: departure title -> target -> time window.
constexpr int PLAN_TITLE_H = 24;
constexpr int PLAN_GAP1 = 6;
constexpr int PLAN_TARGET_H = 34;
constexpr int PLAN_GAP2 = 4;

// Aus=grey, Smart=green, Schnell=orange (Min+Solar/Smart max dropped: current evcc
// only exposes off/smart/now -- see plan Phase 1).
const uint32_t MODE_COLORS[MODE_COUNT] = {0x6b7280, 0x35c46a, 0xff8a3a};

int ringMargin() { return SZ() / 15; }
int ringWidth() { return SZ() / 13; }
int ringRadius() { return SZ() / 2 - ringMargin() - ringWidth() / 2; }

// LVGL's builtin sprintf has no %f support; format one-decimal kW by hand. NAN -> "--".
void fmtKw(char *buf, size_t n, float watts, bool forceSign) {
  if (std::isnan(watts)) {
    snprintf(buf, n, "--");
    return;
  }
  float kw = watts / 1000.0f;
  bool neg = kw < 0.0f;
  float av = neg ? -kw : kw;
  int tenths = (int)(av * 10.0f + 0.5f);
  const char *sign = neg ? "-" : (forceSign ? "+" : "");
  snprintf(buf, n, "%s%d.%d", sign, tenths / 10, tenths % 10);
}

lv_obj_t *roundScreen() {
  lv_obj_t *s = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(s, lv_color_hex(0x0a0d10), 0);
  lv_obj_set_style_text_color(s, lv_color_hex(0xf0f0f0), 0);
  lv_obj_set_style_border_width(s, 0, 0);
  lv_obj_set_style_radius(s, 0, 0);
  lv_obj_set_style_pad_all(s, 0, 0);
  return s;
}

lv_obj_t *fullHotspot(lv_obj_t *parent) {
  lv_obj_t *h = lv_obj_create(parent);
  lv_obj_remove_style_all(h);
  lv_obj_set_size(h, SZ(), SZ());
  lv_obj_center(h);
  lv_obj_set_clickable(h, true);
  lv_obj_set_style_bg_opa(h, LV_OPA_TRANSP, 0);
  return h;
}

lv_obj_t *ringSegment(lv_obj_t *parent, float fromFrac, float toFrac, int width, uint32_t color,
                      lv_opa_t opa) {
  lv_obj_t *a = lv_arc_create(parent);
  lv_obj_set_clickable(a, false);
  lv_obj_set_size(a, SZ() - 2 * ringMargin(), SZ() - 2 * ringMargin());
  lv_obj_center(a);
  lv_arc_set_rotation(a, 270);  // 0 deg = 12 o'clock, clockwise
  lv_arc_set_bg_angles(a, (int16_t)(fromFrac * 360.0f), (int16_t)(toFrac * 360.0f));
  lv_obj_set_style_arc_width(a, width, LV_PART_MAIN);
  lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_MAIN);
  lv_obj_set_style_arc_opa(a, opa, LV_PART_MAIN);
  lv_obj_set_style_arc_rounded(a, false, LV_PART_MAIN);
  lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(a, LV_OPA_TRANSP, LV_PART_KNOB);
  lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_KNOB);
  return a;
}

// Segmented/dashed ring: RING_TICKS short ticks with gaps, lit up to fillFrac in
// litColor and dim beyond it in dimColor.
void drawDashRing(lv_obj_t *parent, float fillFrac, uint32_t litColor, uint32_t dimColor, int width,
                   lv_opa_t opa) {
  float tick = 1.0f / RING_TICKS;
  float gap = tick * 0.12f;
  for (int i = 0; i < RING_TICKS; i++) {
    float from = i * tick + gap * 0.5f;
    float to = (i + 1) * tick - gap * 0.5f;
    bool lit = to <= fillFrac + 0.001f;
    ringSegment(parent, from, to, width, lit ? litColor : dimColor, opa);
  }
}

// Small hollow dot marking a fixed ring position (e.g. the charge limit).
lv_obj_t *ringDotMarker(lv_obj_t *parent, float frac, uint32_t color) {
  lv_obj_t *d = lv_obj_create(parent);
  lv_obj_remove_style_all(d);
  int sz = ringWidth() - 4;
  lv_obj_set_size(d, sz, sz);
  lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(d, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(d, 2, 0);
  lv_obj_set_style_border_color(d, lv_color_hex(color), 0);
  lv_obj_set_clickable(d, false);
  float ang = frac * 2.0f * (float)M_PI;
  int r = ringRadius();
  int dx = (int)(r * sinf(ang));
  int dy = (int)(-r * cosf(ang));
  lv_obj_align(d, LV_ALIGN_CENTER, dx, dy);
  return d;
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
lv_obj_t *gScrHome, *gScrMode, *gScrLimit, *gScrEnergy, *gScrPlan;

int gModePreview = 0;
int gLimitPreview = 0;
uint32_t gLastActivity = 0;

void enterHome();
void enterMode(int preview);
void enterLimit();
void enterEnergy();
void enterPlan();
void refreshHome();
void refreshEnergy();
void refreshPlan();

// -- Home: SoC ring with a limit marker, mode chip, charge/connection state. --

lv_obj_t *homeHotspot, *homeRingLayer, *homeRingTap;
lv_obj_t *homeNameLbl, *homeCenterLbl, *homeSubLbl;
lv_obj_t *homeModeChip, *homeModeLbl;
lv_obj_t *homeErrBanner;

void refreshHome() {
  lv_obj_clean(homeRingLayer);
  const EvccState &s = gState;
  bool error = !s.valid;

  if (error) {
    // Unreachable: don't show a ring fill, SoC, limit or mode we don't actually
    // know to be current -- just a dim ring and the error banner.
    drawDashRing(homeRingLayer, 0.0f, 0x35c46a, 0x232a30, ringWidth(), LV_OPA_COVER);
    lv_label_set_text(homeCenterLbl, "--");
    lv_label_set_text(homeSubLbl, "");
    lv_obj_add_flag(homeModeChip, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(homeErrBanner, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_add_flag(homeErrBanner, LV_OBJ_FLAG_HIDDEN);
  lv_obj_remove_flag(homeModeChip, LV_OBJ_FLAG_HIDDEN);

  uint32_t litColor = s.charging ? 0x35c46a : 0x2a9c54;
  if (s.socKnown && s.connected) {
    drawDashRing(homeRingLayer, s.carSoc / 100.0f, litColor, 0x232a30, ringWidth(), LV_OPA_COVER);
    if (s.limitPct >= 0) ringDotMarker(homeRingLayer, s.limitPct / 100.0f, 0xffffff);
  } else {
    drawDashRing(homeRingLayer, 0.0f, litColor, 0x232a30, ringWidth(), LV_OPA_COVER);
  }

  static char vehicleBuf[48];
  snprintf(vehicleBuf, sizeof vehicleBuf, LV_SYMBOL_DRIVE " %s",
           s.vehicleName.empty() ? "Auto" : s.vehicleName.c_str());

  if (!s.connected) {
    lv_label_set_text(homeCenterLbl, "--");
    lv_label_set_text(homeSubLbl, "Nicht verbunden");
  } else if (s.charging) {
    char kw[16];
    fmtKw(kw, sizeof kw, s.chargeW, false);
    lv_label_set_text_fmt(homeCenterLbl, "%s kW", kw);
    if (s.socKnown)
      lv_label_set_text_fmt(homeSubLbl, "%s - %d %%\nLimit %d %%", vehicleBuf, (int)s.carSoc, s.limitPct);
    else
      lv_label_set_text_fmt(homeSubLbl, "%s\nLimit %d kWh", vehicleBuf, s.limitKwh);
  } else if (!s.socKnown) {
    lv_label_set_text(homeCenterLbl, "--");
    lv_label_set_text_fmt(homeSubLbl, "%s\nLimit %d kWh", vehicleBuf, s.limitKwh);
  } else {
    lv_label_set_text_fmt(homeCenterLbl, "%d %%", (int)s.carSoc);
    lv_label_set_text_fmt(homeSubLbl, "%s\nLimit %d %%", vehicleBuf, s.limitPct);
  }

  int mode = (s.mode >= 0 && s.mode < MODE_COUNT) ? s.mode : MODE_OFF;
  lv_label_set_text(homeModeLbl, gConfig.label[mode].c_str());
  lv_obj_set_style_bg_color(homeModeChip, lv_color_hex(MODE_COLORS[mode]), 0);
}

void navPressedCb(lv_event_t *) {}  // press-start timing is owned by the caller (knob/touch driver)

void ringTapCb(lv_event_t *) { enterLimit(); }
void modeChipClickedCb(lv_event_t *) {
  int mode = (gState.mode >= 0 && gState.mode < MODE_COUNT) ? gState.mode : MODE_OFF;
  enterMode(mode);
}

lv_obj_t *buildHome() {
  lv_obj_t *s = roundScreen();
  int sz = SZ();

  homeHotspot = fullHotspot(s);
  lv_obj_add_event_cb(homeHotspot, navPressedCb, LV_EVENT_PRESSED, nullptr);

  homeRingLayer = lv_obj_create(s);
  lv_obj_remove_style_all(homeRingLayer);
  lv_obj_set_size(homeRingLayer, sz, sz);
  lv_obj_center(homeRingLayer);

  homeNameLbl = lv_label_create(s);
  lv_obj_set_style_text_font(homeNameLbl, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(homeNameLbl, lv_color_hex(0x9aa5ae), 0);
  lv_obj_set_style_text_align(homeNameLbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(homeNameLbl, LV_ALIGN_TOP_MID, 0, sz * 2 / 10);

  homeCenterLbl = lv_label_create(s);
  lv_obj_set_style_text_font(homeCenterLbl, &lv_font_montserrat_48, 0);
  lv_obj_set_style_text_align(homeCenterLbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(homeCenterLbl, LV_ALIGN_TOP_MID, 0, sz * 2 / 10 + HOME_NAME_H + HOME_GAP1);

  homeSubLbl = lv_label_create(s);
  lv_obj_set_style_text_font(homeSubLbl, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(homeSubLbl, lv_color_hex(0xb7c0c8), 0);
  lv_obj_set_style_text_align(homeSubLbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(homeSubLbl, LV_ALIGN_TOP_MID, 0,
               sz * 2 / 10 + HOME_NAME_H + HOME_GAP1 + HOME_CENTER_H + HOME_GAP2);

  homeModeChip = lv_button_create(s);
  lv_obj_set_size(homeModeChip, sz * 2 / 5, HOME_CHIP_H);
  lv_obj_align(homeModeChip, LV_ALIGN_TOP_MID, 0,
               sz * 2 / 10 + HOME_NAME_H + HOME_GAP1 + HOME_CENTER_H + HOME_GAP2 + HOME_SUB_H +
                   HOME_GAP3);
  lv_obj_set_style_radius(homeModeChip, LV_RADIUS_CIRCLE, 0);
  homeModeLbl = lv_label_create(homeModeChip);
  lv_obj_set_style_text_font(homeModeLbl, &lv_font_montserrat_14, 0);
  lv_obj_center(homeModeLbl);
  lv_obj_add_event_cb(homeModeChip, modeChipClickedCb, LV_EVENT_CLICKED, nullptr);

  homeErrBanner = lv_label_create(s);
  lv_label_set_text(homeErrBanner, "evcc unreachable");
  lv_obj_set_style_text_font(homeErrBanner, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(homeErrBanner, lv_color_hex(0xff5a5a), 0);
  lv_obj_align(homeErrBanner, LV_ALIGN_CENTER, 0, sz / 5);

  // Touch mirrors the knob on both target boards (D-006): tapping the ring
  // directly opens the SoC limit editor, same as a long knob press.
  homeRingTap = lv_obj_create(s);
  lv_obj_remove_style_all(homeRingTap);
  lv_obj_set_size(homeRingTap, sz - 2 * ringMargin(), sz - 2 * ringMargin());
  lv_obj_set_style_radius(homeRingTap, LV_RADIUS_CIRCLE, 0);
  lv_obj_center(homeRingTap);
  lv_obj_set_clickable(homeRingTap, true);
  lv_obj_add_event_cb(homeRingTap, ringTapCb, LV_EVENT_CLICKED, nullptr);

  return s;
}

void enterHome() {
  gScreen = SCREEN_HOME;
  refreshHome();
  lv_screen_load(gScrHome);
  focusOnly(homeHotspot);
}

// -- Mode picker: rotate previews Aus/Smart/Schnell, press confirms. --------

lv_obj_t *modeHotspot;
lv_obj_t *modePrevLbl, *modeCurLbl, *modeNextLbl;

void renderModePreview() {
  int prev = (gModePreview + MODE_COUNT - 1) % MODE_COUNT;
  int next = (gModePreview + 1) % MODE_COUNT;
  static char curBuf[32];
  lv_label_set_text(modePrevLbl, gConfig.label[prev].c_str());
  snprintf(curBuf, sizeof curBuf, LV_SYMBOL_CHARGE " %s", gConfig.label[gModePreview].c_str());
  lv_label_set_text(modeCurLbl, curBuf);
  lv_label_set_text(modeNextLbl, gConfig.label[next].c_str());
  lv_obj_set_style_text_color(modeCurLbl, lv_color_hex(MODE_COLORS[gModePreview]), 0);
  const lv_font_t *curFont =
      strlen(gConfig.label[gModePreview].c_str()) > 6 ? &lv_font_montserrat_28 : &lv_font_montserrat_48;
  lv_obj_set_style_text_font(modeCurLbl, curFont, 0);
}

void confirmMode() {
  evccClientSetMode(gModePreview);
  enterHome();
}

void modePrevTapCb(lv_event_t *) {
  gModePreview = (gModePreview + MODE_COUNT - 1) % MODE_COUNT;
  gLastActivity = lv_tick_get();
  renderModePreview();
}
void modeNextTapCb(lv_event_t *) {
  gModePreview = (gModePreview + 1) % MODE_COUNT;
  gLastActivity = lv_tick_get();
  renderModePreview();
}
void modeCurTapCb(lv_event_t *) { confirmMode(); }

lv_obj_t *buildMode() {
  lv_obj_t *s = roundScreen();
  int sz = SZ();

  modeHotspot = fullHotspot(s);

  lv_obj_t *title = lv_label_create(s);
  lv_label_set_text(title, "Modus");
  lv_obj_set_style_text_font(title, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(title, lv_color_hex(0x9aa5ae), 0);
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, sz * 2 / 10);

  modePrevLbl = lv_label_create(s);
  lv_obj_set_style_text_font(modePrevLbl, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(modePrevLbl, lv_color_hex(0x6b7280), 0);
  lv_obj_align(modePrevLbl, LV_ALIGN_CENTER, 0, -40);
  lv_obj_add_flag(modePrevLbl, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modePrevLbl, modePrevTapCb, LV_EVENT_CLICKED, nullptr);

  modeCurLbl = lv_label_create(s);
  lv_obj_set_style_text_align(modeCurLbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_width(modeCurLbl, sz - 2 * ringMargin());
  lv_obj_align(modeCurLbl, LV_ALIGN_CENTER, 0, 0);
  lv_obj_add_flag(modeCurLbl, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modeCurLbl, modeCurTapCb, LV_EVENT_CLICKED, nullptr);

  modeNextLbl = lv_label_create(s);
  lv_obj_set_style_text_font(modeNextLbl, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(modeNextLbl, lv_color_hex(0x6b7280), 0);
  lv_obj_align(modeNextLbl, LV_ALIGN_CENTER, 0, 40);
  lv_obj_add_flag(modeNextLbl, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(modeNextLbl, modeNextTapCb, LV_EVENT_CLICKED, nullptr);

  return s;
}

void enterMode(int preview) {
  gScreen = SCREEN_MODE;
  gModePreview = preview;
  gLastActivity = lv_tick_get();
  renderModePreview();
  lv_screen_load(gScrMode);
  focusOnly(modeHotspot);
}

// -- SoC limit editor: rotate +-5, clamped 0-100% / 0-60kWh, press confirms. --

lv_obj_t *limitHotspot;
lv_obj_t *limitArc, *limitValueLbl, *limitCaptionLbl;

void renderLimitPreview() {
  if (gState.socKnown) {
    lv_arc_set_range(limitArc, 0, 100);
    lv_arc_set_value(limitArc, gLimitPreview);
    lv_label_set_text_fmt(limitValueLbl, "%d %%", gLimitPreview);
    lv_label_set_text(limitCaptionLbl, LV_SYMBOL_CHARGE " Ladelimit");
  } else {
    lv_arc_set_range(limitArc, 0, 60);
    lv_arc_set_value(limitArc, gLimitPreview);
    lv_label_set_text_fmt(limitValueLbl, "%d kWh", gLimitPreview);
    lv_label_set_text(limitCaptionLbl, LV_SYMBOL_CHARGE " Ladeziel");
  }
}

void confirmLimit() {
  evccClientSetLimit(gLimitPreview, gState.socKnown);
  enterHome();
}

lv_obj_t *buildLimit() {
  lv_obj_t *s = roundScreen();
  int sz = SZ();

  limitHotspot = fullHotspot(s);

  limitArc = lv_arc_create(s);
  lv_obj_set_clickable(limitArc, false);
  lv_obj_set_size(limitArc, sz - 2 * ringMargin(), sz - 2 * ringMargin());
  lv_obj_center(limitArc);
  lv_arc_set_rotation(limitArc, 270);
  lv_arc_set_bg_angles(limitArc, 0, 360);
  lv_obj_set_style_arc_width(limitArc, ringWidth(), LV_PART_MAIN);
  lv_obj_set_style_arc_color(limitArc, lv_color_hex(0x24303a), LV_PART_MAIN);
  lv_obj_set_style_arc_width(limitArc, ringWidth(), LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(limitArc, lv_color_hex(0x35c46a), LV_PART_INDICATOR);
  lv_obj_set_style_arc_opa(limitArc, LV_OPA_TRANSP, LV_PART_KNOB);
  lv_obj_set_style_bg_opa(limitArc, LV_OPA_TRANSP, LV_PART_KNOB);

  limitValueLbl = lv_label_create(s);
  lv_obj_set_style_text_font(limitValueLbl, &lv_font_montserrat_48, 0);
  lv_obj_align(limitValueLbl, LV_ALIGN_CENTER, 0, -10);

  limitCaptionLbl = lv_label_create(s);
  lv_obj_set_style_text_font(limitCaptionLbl, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(limitCaptionLbl, lv_color_hex(0xb7c0c8), 0);
  lv_obj_align(limitCaptionLbl, LV_ALIGN_CENTER, 0, 30);

  return s;
}

void enterLimit() {
  gScreen = SCREEN_LIMIT;
  gLimitPreview = gState.socKnown ? (gState.limitPct >= 0 ? gState.limitPct : 0)
                                   : (gState.limitKwh >= 0 ? gState.limitKwh : 0);
  gLastActivity = lv_tick_get();
  renderLimitPreview();
  lv_screen_load(gScrLimit);
  focusOnly(limitHotspot);
}

// -- Energy flow: self-sufficiency ring plus grid/home/car/battery rows. ----

lv_obj_t *energyHotspot, *energyRingLayer;
lv_obj_t *energyHeadlineLbl, *energyCaptionLbl;
lv_obj_t *energyRows[4];
lv_obj_t *energyRowNames[4];

lv_obj_t *buildFlowRow(lv_obj_t *parent, const char *name, lv_obj_t **nameLblOut) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, SZ() / 2, 24);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t *lbl = lv_label_create(row);
  lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(lbl, lv_color_hex(0x9aa5ae), 0);
  lv_label_set_text(lbl, name);
  if (nameLblOut) *nameLblOut = lbl;
  lv_obj_t *val = lv_label_create(row);
  lv_obj_set_style_text_font(val, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(val, lv_color_hex(0xffffff), 0);
  return val;
}

void refreshEnergy() {
  lv_obj_clean(energyRingLayer);
  const EvccState &s = gState;
  float pvKw = std::isnan(s.pvW) ? 0.0f : s.pvW / 1000.0f;
  float homeKw = std::isnan(s.homeW) ? 0.0f : s.homeW / 1000.0f;
  float carKw = std::isnan(s.chargeW) ? 0.0f : s.chargeW / 1000.0f;
  float demand = homeKw + carKw;
  float selfSuff = demand > 0.01f ? pvKw / demand : 0.0f;
  if (selfSuff > 1.0f) selfSuff = 1.0f;
  drawDashRing(energyRingLayer, selfSuff, 0x35c46a, 0x24303a, ringWidth(), LV_OPA_COVER);

  char kw[16];
  fmtKw(kw, sizeof kw, s.pvW, false);
  lv_label_set_text_fmt(energyHeadlineLbl, "%s kW", kw);

  fmtKw(kw, sizeof kw, s.gridW, false);
  lv_label_set_text_fmt(energyRows[0], "%s kW", kw);
  fmtKw(kw, sizeof kw, s.homeW, false);
  lv_label_set_text_fmt(energyRows[1], "%s kW", kw);
  if (s.connected) {
    lv_label_set_text_fmt(energyRowNames[2], LV_SYMBOL_DRIVE " %s",
                           s.vehicleName.empty() ? "Auto" : s.vehicleName.c_str());
    fmtKw(kw, sizeof kw, s.chargeW, false);
    lv_label_set_text_fmt(energyRows[2], "%s kW", kw);
  } else {
    lv_label_set_text(energyRowNames[2], LV_SYMBOL_DRIVE " Auto");
    lv_label_set_text(energyRows[2], "--");
  }
  // evcc's battery power is already positive = discharging, matching the display convention.
  fmtKw(kw, sizeof kw, s.battW, true);
  lv_label_set_text_fmt(energyRows[3], "%s kW", kw);

  lv_label_set_text_fmt(energyCaptionLbl, "Batterie %d %%", std::isnan(s.battSoc) ? 0 : (int)s.battSoc);
}

lv_obj_t *buildEnergy() {
  lv_obj_t *s = roundScreen();
  int sz = SZ();

  energyHotspot = fullHotspot(s);

  energyRingLayer = lv_obj_create(s);
  lv_obj_remove_style_all(energyRingLayer);
  lv_obj_set_size(energyRingLayer, sz, sz);
  lv_obj_center(energyRingLayer);

  energyHeadlineLbl = lv_label_create(s);
  lv_obj_set_style_text_font(energyHeadlineLbl, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_color(energyHeadlineLbl, lv_color_hex(0x35c46a), 0);
  lv_obj_set_width(energyHeadlineLbl, sz / 2);
  lv_obj_set_style_text_align(energyHeadlineLbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(energyHeadlineLbl, LV_ALIGN_TOP_MID, 0, sz * 3 / 10);

  lv_obj_t *word = lv_label_create(s);
  lv_label_set_text(word, "Sonne");
  lv_obj_set_style_text_font(word, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(word, lv_color_hex(0x9aa5ae), 0);
  lv_obj_set_width(word, sz / 2);
  lv_obj_set_style_text_align(word, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(word, LV_ALIGN_TOP_MID, 0, sz * 3 / 10 + ENERGY_HEAD_H + ENERGY_ROW_GAP);

  lv_obj_t *col = lv_obj_create(s);
  lv_obj_remove_style_all(col);
  lv_obj_set_size(col, sz / 2,
                   ENERGY_ROW_COUNT * ENERGY_ROW_H + (ENERGY_ROW_COUNT - 1) * ENERGY_ROW_GAP);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_center(col);

  energyRows[0] = buildFlowRow(col, LV_SYMBOL_CHARGE " Netz", &energyRowNames[0]);
  energyRows[1] = buildFlowRow(col, LV_SYMBOL_HOME " Zuhause", &energyRowNames[1]);
  energyRows[2] = buildFlowRow(col, LV_SYMBOL_DRIVE " Auto", &energyRowNames[2]);
  energyRows[3] = buildFlowRow(col, LV_SYMBOL_BATTERY_FULL " Batterie", &energyRowNames[3]);

  energyCaptionLbl = lv_label_create(s);
  lv_obj_set_style_text_font(energyCaptionLbl, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(energyCaptionLbl, lv_color_hex(0x9aa5ae), 0);
  lv_obj_align(energyCaptionLbl, LV_ALIGN_BOTTOM_MID, 0, -(sz * 3 / 10));

  return s;
}

void enterEnergy() {
  gScreen = SCREEN_ENERGY;
  refreshEnergy();
  lv_screen_load(gScrEnergy);
  focusOnly(energyHotspot);
}

// -- Plan: 24h hourly ring, departure time, target, charge window. ----------

lv_obj_t *planHotspot, *planRingLayer;
lv_obj_t *planTitleLbl, *planTargetLbl, *planWindowLbl;

void refreshPlan() {
  lv_obj_clean(planRingLayer);
  const EvccState &s = gState;
  bool error = !s.valid;

  for (int h = 0; h < 24; h++) {
    uint32_t color = s.hasPlan ? 0x1f8a4c : 0x232a30;
    float from = h / 24.0f + 0.003f;
    float to = (h + 1) / 24.0f - 0.003f;
    ringSegment(planRingLayer, from, to, ringWidth(), color, error ? LV_OPA_50 : LV_OPA_COVER);
  }

  if (!s.connected) {
    lv_label_set_text(planTitleLbl, "Kein Plan");
    lv_label_set_text(planTargetLbl, "Auto zum Planen anschliessen");
    lv_label_set_text(planWindowLbl, "");
  } else if (!s.hasPlan) {
    lv_label_set_text(planTitleLbl, "Kein Plan");
    lv_label_set_text(planTargetLbl, "");
    lv_label_set_text(planWindowLbl, "");
  } else {
    lv_label_set_text_fmt(planTitleLbl, "Abfahrt %s", s.departure.c_str());
    if (s.socKnown)
      lv_label_set_text_fmt(planTargetLbl, LV_SYMBOL_CHARGE " Ziel %d %%", s.targetPct);
    else
      lv_label_set_text_fmt(planTargetLbl, LV_SYMBOL_CHARGE " Ziel %d kWh", s.targetKwh);
    if (!s.planWindow.empty())
      lv_label_set_text_fmt(planWindowLbl, "Zeitfenster %s", s.planWindow.c_str());
    else
      lv_label_set_text(planWindowLbl, "");
  }
  lv_obj_set_style_text_opa(planTitleLbl, error ? LV_OPA_50 : LV_OPA_COVER, 0);
  lv_obj_set_style_text_opa(planTargetLbl, error ? LV_OPA_50 : LV_OPA_COVER, 0);
}

lv_obj_t *buildPlan() {
  lv_obj_t *s = roundScreen();
  int sz = SZ();

  planHotspot = fullHotspot(s);

  planRingLayer = lv_obj_create(s);
  lv_obj_remove_style_all(planRingLayer);
  lv_obj_set_size(planRingLayer, sz, sz);
  lv_obj_center(planRingLayer);

  planTitleLbl = lv_label_create(s);
  lv_obj_set_style_text_font(planTitleLbl, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_align(planTitleLbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(planTitleLbl, LV_ALIGN_TOP_MID, 0, sz * 3 / 10);

  planTargetLbl = lv_label_create(s);
  lv_obj_set_style_text_font(planTargetLbl, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(planTargetLbl, lv_color_hex(0xb7c0c8), 0);
  lv_obj_set_width(planTargetLbl, sz / 2);
  lv_label_set_long_mode(planTargetLbl, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(planTargetLbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(planTargetLbl, LV_ALIGN_TOP_MID, 0, sz * 3 / 10 + PLAN_TITLE_H + PLAN_GAP1);

  planWindowLbl = lv_label_create(s);
  lv_obj_set_style_text_font(planWindowLbl, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(planWindowLbl, lv_color_hex(0x9aa5ae), 0);
  lv_obj_set_style_text_align(planWindowLbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(planWindowLbl, LV_ALIGN_TOP_MID, 0,
               sz * 3 / 10 + PLAN_TITLE_H + PLAN_GAP1 + PLAN_TARGET_H + PLAN_GAP2);

  return s;
}

void enterPlan() {
  gScreen = SCREEN_PLAN;
  refreshPlan();
  lv_screen_load(gScrPlan);
  focusOnly(planHotspot);
}

void enterScreen(Screen screen) {
  switch (screen) {
    case SCREEN_HOME:
      enterHome();
      break;
    case SCREEN_MODE:
      enterMode((gState.mode >= 0 && gState.mode < MODE_COUNT) ? gState.mode : MODE_OFF);
      break;
    case SCREEN_LIMIT:
      enterLimit();
      break;
    case SCREEN_ENERGY:
      enterEnergy();
      break;
    case SCREEN_PLAN:
      enterPlan();
      break;
  }
}

}  // namespace

void uiScreensBegin(const Config &cfg) {
  gConfig = cfg;
  gGroup = lv_group_create();

  gScrHome = buildHome();
  gScrMode = buildMode();
  gScrLimit = buildLimit();
  gScrEnergy = buildEnergy();
  gScrPlan = buildPlan();

  enterEnergy();
}

void uiScreensSetState(const EvccState &state, const Config &cfg) {
  gState = state;
  gConfig = cfg;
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
      break;  // Mode/Limit only show the local preview while editing.
  }
}

Screen uiScreensCurrent() { return gScreen; }

void uiScreensHandleRotate(int dir) {
  if (dir == 0) return;
  switch (gScreen) {
    case SCREEN_HOME:
      enterMode((((gState.mode >= 0 && gState.mode < MODE_COUNT) ? gState.mode : MODE_OFF) + dir +
                 MODE_COUNT) %
                MODE_COUNT);
      break;
    case SCREEN_MODE:
      gModePreview = (gModePreview + dir + MODE_COUNT) % MODE_COUNT;
      gLastActivity = lv_tick_get();
      renderModePreview();
      break;
    case SCREEN_LIMIT:
      gLimitPreview = nextLimitValue(gLimitPreview, dir, gState.socKnown);
      gLastActivity = lv_tick_get();
      renderLimitPreview();
      break;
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
    case SCREEN_ENERGY:
    case SCREEN_PLAN:
      enterScreen(cycleNext(gScreen));
      break;
  }
}

void uiScreensTick() {
  // Read the clock here: a timestamp taken before the input was handled would be older
  // than gLastActivity, wrap around, and confirm the preview immediately.
  if (gScreen == SCREEN_MODE && lv_tick_elaps(gLastActivity) > MODE_IDLE_MS) {
    confirmMode();
  } else if (gScreen == SCREEN_LIMIT && lv_tick_elaps(gLastActivity) > LIMIT_IDLE_MS) {
    confirmLimit();
  }
}
