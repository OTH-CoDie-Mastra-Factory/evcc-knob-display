#include "board_io.h"

#include <Arduino.h>
#include <Wire.h>

namespace {

constexpr uint8_t EXPANDER_ADDR = 0x21;
constexpr uint8_t PIN_I2C_SDA = 38;
constexpr uint8_t PIN_I2C_SCL = 39;

constexpr uint8_t BIT_TOUCH_RST = 1 << 0;
constexpr uint8_t BIT_TOUCH_INT = 1 << 2;
constexpr uint8_t BIT_LCD_POWER = 1 << 3;
constexpr uint8_t BIT_LCD_RESET = 1 << 4;
constexpr uint8_t BIT_BUTTON = 1 << 5;

// PCF8574 is quasi-bidirectional: writing 1 to a line lets an external device pull it
// low and read back as input; writing 0 drives it low. Lines not listed here (P1, P6,
// P7) are left high (unused/inputs) by this initial state.
uint8_t g_outputState = 0xFF;

void writeExpander(uint8_t value) {
  g_outputState = value;
  Wire.beginTransmission(EXPANDER_ADDR);
  Wire.write(value);
  Wire.endTransmission();
}

uint8_t readExpander() {
  if (Wire.requestFrom((int)EXPANDER_ADDR, 1) != 1) return 0xFF;
  return Wire.read();
}

}  // namespace

void boardIoBegin() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  // Button and touch-interrupt lines stay high (inputs); power/reset start deasserted
  // high as well until boardIoLcdPowerEnable/boardIoLcdReset/boardIoTouchReset drive them.
  writeExpander(0xFF);
}

bool boardIoButtonIsDown() { return (readExpander() & BIT_BUTTON) == 0; }

void boardIoTouchReset() {
  writeExpander(g_outputState & ~BIT_TOUCH_RST);
  delay(10);
  writeExpander(g_outputState | BIT_TOUCH_RST);
  delay(50);
}

void boardIoLcdPowerEnable(bool on) {
  writeExpander(on ? (g_outputState | BIT_LCD_POWER) : (g_outputState & ~BIT_LCD_POWER));
}

void boardIoLcdReset(bool on) {
  writeExpander(on ? (g_outputState | BIT_LCD_RESET) : (g_outputState & ~BIT_LCD_RESET));
}
