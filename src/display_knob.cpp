// GC9A01 round-display renderer for the CrowPanel 1.28" board, using LovyanGFX.
//
// Pins (SPI): SCLK=10, MOSI=11, MISO=-1, DC=3, CS=9, RST=14
// Backlight:  GPIO46 (PWM)
// LCD power rail enable: GPIO1 (must be HIGH or the panel stays black)
#include "display.h"

#define LGFX_USE_V1
#include <Arduino.h>
#include <LovyanGFX.hpp>

#include <cmath>

namespace {

constexpr int LCD_PWR_EN_PIN = 1;
constexpr int BACKLIGHT_PIN = 46;
constexpr int SCREEN_W = 240;
constexpr int SCREEN_H = 240;

constexpr uint32_t C_PV = 0xFFC107;
constexpr uint32_t C_CHARGE = 0x4CAF50;
constexpr uint32_t C_GREY = 0x9E9E9E;
constexpr uint32_t C_TRACK = 0x2A2A2A;
constexpr uint32_t C_OFF = 0x757575;
constexpr uint32_t C_SMART = 0x2196F3;
constexpr uint32_t C_NOW = 0xF44336;
constexpr uint32_t C_PENDING = 0xFF9800;
constexpr uint32_t C_PHASE = 0xFFD600;
constexpr uint32_t C_ERR = 0xF44336;
constexpr uint32_t C_BG = 0x000000;
constexpr uint32_t C_WHITE = 0xFFFFFF;

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_GC9A01 panel;
  lgfx::Bus_SPI bus;
  lgfx::Light_PWM light;

 public:
  LGFX() {
    {
      auto cfg = bus.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = 10;
      cfg.pin_mosi = 11;
      cfg.pin_miso = -1;
      cfg.pin_dc = 3;
      bus.config(cfg);
      panel.setBus(&bus);
    }
    {
      auto cfg = panel.config();
      cfg.pin_cs = 9;
      cfg.pin_rst = 14;
      cfg.pin_busy = -1;
      cfg.panel_width = SCREEN_W;
      cfg.panel_height = SCREEN_H;
      cfg.invert = true;
      cfg.readable = false;
      panel.config(cfg);
    }
    {
      auto cfg = light.config();
      cfg.pin_bl = BACKLIGHT_PIN;
      cfg.freq = 5000;
      cfg.pwm_channel = 0;
      light.config(cfg);
      panel.setLight(&light);
    }
    setPanel(&panel);
  }
};

LGFX lcd;
LGFX_Sprite canvas(&lcd);

uint32_t modeColor(int mode) {
  switch (mode) {
    case MODE_OFF:
      return C_OFF;
    case MODE_SMART:
      return C_SMART;
    case MODE_NOW:
      return C_NOW;
    default:
      return C_GREY;
  }
}

void drawChargeRing(const EvccState &s, const Config &cfg, int animStep) {
  float frac = std::isnan(s.chargeW) ? 0.0f : s.chargeW / 1000.0f / cfg.maxKw;
  if (frac < 0) frac = 0;
  if (frac > 1) frac = 1;

  int cx = SCREEN_W / 2, cy = SCREEN_H / 2, r = 115;
  canvas.fillArc(cx, cy, r, r - 10, 0, 360, C_TRACK);
  if (s.charging && frac > 0) {
    // Arc starts at the top (-90deg) and sweeps clockwise; pulse the leading edge a little
    // with animStep so a running charge reads as "alive" without full animation frames.
    float sweep = frac * 360.0f;
    canvas.fillArc(cx, cy, r, r - 10, -90, -90 + sweep, C_CHARGE);
    canvas.fillArc(cx, cy, r, r - 14, -90 + sweep - 4, -90 + sweep, C_WHITE);
  }
}

void drawBatteryIcon(int x, int y, float soc, float w, bool flip) {
  int bw = 28, bh = 14;
  canvas.drawRect(x, y, bw, bh, C_GREY);
  canvas.fillRect(x + bw, y + 4, 3, bh - 8, C_GREY);
  int fillW = std::isnan(soc) ? 0 : (int)((bw - 4) * (soc / 100.0f));
  uint32_t color = soc > 50 ? C_CHARGE : (soc > 20 ? C_PV : C_ERR);
  if (fillW > 0) canvas.fillRect(x + 2, y + 2, fillW, bh - 4, color);

  canvas.setTextDatum(flip ? top_right : top_left);
  canvas.setTextColor(C_WHITE, C_BG);
  char buf[16];
  if (!std::isnan(soc))
    snprintf(buf, sizeof(buf), "%d%%", (int)std::lround(soc));
  else
    snprintf(buf, sizeof(buf), "--");
  canvas.drawString(buf, flip ? x + bw + 3 : x, y + bh + 2);
}

void drawModeBox(const EvccState &s, const UiState &ui, const Config &cfg) {
  int mode = ui.pending >= 0 ? ui.pending : s.mode;
  bool pending = ui.pending >= 0;
  uint32_t color = pending ? C_PENDING : modeColor(mode);
  std::string label = (mode >= 0 && mode < MODE_COUNT) ? cfg.label[mode] : "?";

  int boxW = 110, boxH = 34;
  int x = (SCREEN_W - boxW) / 2, y = SCREEN_H - 56;
  canvas.fillRoundRect(x, y, boxW, boxH, 8, color);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(C_WHITE, color);
  canvas.setTextSize(1.2f);
  canvas.drawString(label.c_str(), x + boxW / 2, y + boxH / 2);
  canvas.setTextSize(1.0f);
}

void drawPhases(int phases) {
  int cx = SCREEN_W / 2 - 20;
  int y = 46;
  for (int i = 0; i < 3; i++) {
    uint32_t color = i < phases ? C_PHASE : C_TRACK;
    canvas.fillTriangle(cx + i * 20, y, cx + i * 20 + 10, y, cx + i * 20 + 4, y + 14, color);
  }
}

void drawOffline() {
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(C_ERR, C_BG);
  canvas.drawString("evcc offline", SCREEN_W / 2, SCREEN_H / 2);
}

void drawPvAndCharge(const EvccState &s) {
  canvas.setTextDatum(top_left);
  canvas.setTextColor(C_PV, C_BG);
  char buf[24];
  snprintf(buf, sizeof(buf), "PV %.0fW", std::isnan(s.pvW) ? 0.0f : s.pvW);
  canvas.drawString(buf, 20, 70);

  canvas.setTextColor(C_CHARGE, C_BG);
  snprintf(buf, sizeof(buf), "%.0fW", std::isnan(s.chargeW) ? 0.0f : s.chargeW);
  canvas.setTextDatum(top_center);
  canvas.drawString(buf, SCREEN_W / 2, 95);
}

}  // namespace

void displayBegin(const Config &cfg) {
  pinMode(LCD_PWR_EN_PIN, OUTPUT);
  digitalWrite(LCD_PWR_EN_PIN, HIGH);
  delay(10);

  lcd.init();
  lcd.setRotation(cfg.rotation);
  backlightSet(cfg.brightness);

  canvas.setColorDepth(16);
  canvas.setPsram(true);
  canvas.createSprite(SCREEN_W, SCREEN_H);
}

void displayRender(const EvccState &s, const UiState &ui, const Config &cfg) {
  canvas.fillSprite(C_BG);

  if (!s.valid) {
    drawOffline();
  } else {
    drawChargeRing(s, cfg, ui.animStep);
    drawPvAndCharge(s);
    drawPhases(s.phases);
    drawBatteryIcon(20, SCREEN_H - 100, cfg.showHomeBatt ? s.battSoc : NAN, s.battW, false);
    drawBatteryIcon(SCREEN_W - 48, SCREEN_H - 100, s.carSoc, 0, true);
  }
  drawModeBox(s, ui, cfg);

  canvas.pushSprite(0, 0);
}

void backlightSet(uint8_t percent) {
  if (percent > 100) percent = 100;
  lcd.setBrightness((uint8_t)(percent * 255 / 100));
}

void displayRenderSetupMode(const std::string &apSsid) {
  canvas.fillSprite(C_BG);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(C_WHITE, C_BG);
  canvas.drawString("Setup mode", SCREEN_W / 2, SCREEN_H / 2 - 36);
  canvas.setTextColor(C_GREY, C_BG);
  canvas.drawString("Join WiFi:", SCREEN_W / 2, SCREEN_H / 2 - 8);
  canvas.setTextColor(C_WHITE, C_BG);
  canvas.drawString(apSsid.c_str(), SCREEN_W / 2, SCREEN_H / 2 + 16);
  canvas.setTextColor(C_GREY, C_BG);
  canvas.drawString("http://192.168.4.1", SCREEN_W / 2, SCREEN_H / 2 + 44);
  canvas.pushSprite(0, 0);
}

void displayRenderWifiFailed() {
  canvas.fillSprite(C_BG);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(C_WHITE, C_BG);
  canvas.drawString("WiFi connect failed", SCREEN_W / 2, SCREEN_H / 2 - 12);
  canvas.setTextColor(C_GREY, C_BG);
  canvas.drawString("Reopening setup...", SCREEN_W / 2, SCREEN_H / 2 + 12);
  canvas.pushSprite(0, 0);
}
