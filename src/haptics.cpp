#include "haptics.h"

#include <Arduino.h>
#include <Wire.h>

#include "haptic_gate.h"

namespace {

constexpr uint8_t ADDR = 0x5A;
constexpr uint8_t REG_STATUS = 0x00, REG_MODE = 0x01, REG_RTP = 0x02, REG_LIBRARY = 0x03,
                  REG_SEQ1 = 0x04, REG_SEQ2 = 0x05, REG_GO = 0x0C, REG_FEEDBACK = 0x1A,
                  REG_CONTROL3 = 0x1D;
constexpr uint32_t TICK_GAP_MS = 30;

bool g_present = false;
HapticGate g_gate;

bool writeReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

int readReg(uint8_t reg) {
  Wire.beginTransmission(ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom((int)ADDR, 1) != 1) return -1;
  return Wire.read();
}

}  // namespace

void hapticsBegin() {
  Wire.beginTransmission(ADDR);
  if (Wire.endTransmission() != 0) {
    Serial.println("haptics: no DRV2605, off");
    return;
  }
  int status = readReg(REG_STATUS);
  int control3 = readReg(REG_CONTROL3);
  // Out of standby, internal trigger; LRA with TI's default feedback gains; open loop, so the
  // motor needs no auto-calibration; the LRA effect library.
  g_present = writeReg(REG_MODE, 0x00) && writeReg(REG_FEEDBACK, 0xB6) &&
              writeReg(REG_CONTROL3, (uint8_t)((control3 < 0 ? 0xA0 : control3) | 0x01)) &&
              writeReg(REG_LIBRARY, 0x06) && writeReg(REG_RTP, 0x00);
  Serial.printf("haptics: DRV2605 (id %d) %s\n", status < 0 ? -1 : status >> 5,
                g_present ? "ready" : "setup failed, off");
}

void hapticPlay(HapticEffect effect) {
  if (!g_present || !g_gate.allow(millis(), TICK_GAP_MS, effect != HAPTIC_TICK)) return;
  writeReg(REG_SEQ1, effect);
  writeReg(REG_SEQ2, 0x00);  // end of sequence
  writeReg(REG_GO, 0x01);
}
