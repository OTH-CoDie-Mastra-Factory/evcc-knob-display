// Haptic feedback through a TI DRV2605 driver, on boards that have one (the Waveshare 1.8": DRV2605
// at I2C 0x5A on the touch bus, driving an LRA). On boards without it every call does nothing.
#pragma once

#include <cstdint>

// Effects from the DRV2605's LRA library (TI datasheet, waveform library effects list).
enum HapticEffect : uint8_t {
  HAPTIC_TICK = 26,   // Sharp Tick 3, 60 %: a knob step that changed something
  HAPTIC_CLICK = 1,   // Strong Click, 100 %: a choice taken, long press recognised
  HAPTIC_BUMP = 7,    // Soft Bump, 100 %: an end stop (0/100 %, first/last entry or page)
};

// Probes for the driver on the already started touch I2C bus (Wire) and sets it up for an LRA
// in open loop. Call after displayBegin(). Logs whether it was found.
void hapticsBegin();

// Starts an effect without waiting. Ticks closer than 30 ms to the last effect are dropped.
// Must be called from the main loop (the touch controller shares the bus).
void hapticPlay(HapticEffect effect);
