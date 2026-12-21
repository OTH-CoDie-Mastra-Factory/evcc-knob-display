#include "touch_cst8xx.h"

#include <Arduino.h>
#include <Wire.h>

namespace {
uint8_t g_addr = 0x15;
}  // namespace

void touchCst8xxBegin(uint8_t sda, uint8_t scl, uint8_t addr, int rst) {
  g_addr = addr;
  Wire.begin(sda, scl);
  if (rst >= 0) {
    pinMode(rst, OUTPUT);
    digitalWrite(rst, LOW);
    delay(60);
    digitalWrite(rst, HIGH);
    delay(60);
  }
}

TouchPoint touchCst8xxRead() {
  TouchPoint pt;

  // Registers 0x02..0x06: finger count, then XposH/XposL/YposH/YposL. XposH/YposH's low
  // nibble holds the high 4 bits of each 12-bit coordinate.
  Wire.beginTransmission(g_addr);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return pt;

  constexpr size_t kLen = 5;
  if (Wire.requestFrom((int)g_addr, (int)kLen) != (int)kLen) return pt;

  uint8_t buf[kLen];
  for (size_t i = 0; i < kLen; i++) buf[i] = Wire.read();

  uint8_t fingerNum = buf[0];
  if (fingerNum == 0) return pt;

  pt.pressed = true;
  pt.x = ((buf[1] & 0x0F) << 8) | buf[2];
  pt.y = ((buf[3] & 0x0F) << 8) | buf[4];
  return pt;
}
