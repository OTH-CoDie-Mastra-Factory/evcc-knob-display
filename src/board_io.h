// PCF8574 I2C I/O expander used by the ELECROW CrowPanel 2.1" board for housekeeping
// lines that don't have a direct GPIO: touch reset (P0), touch interrupt (P2), LCD power
// enable (P3), LCD reset (P4), and the knob's push-button (P5, INPUT_PULLUP). Address and
// pin assignment per Elecrow's own reference sketch for this panel.
// ELECROW-2.1"-ONLY: not used by the 1.8" board, which wires these directly to GPIOs.
#pragma once

#include <cstdint>

void boardIoBegin();

// Raw electrical state of the knob's push button (true = pressed). The button pulls its
// expander line low when pressed (PCF8574 input, external pull-up).
bool boardIoButtonIsDown();

// Pulses the touch controller's reset line low then high, per Elecrow's bring-up sketch.
void boardIoTouchReset();

// Drives the LCD power-enable and reset lines for panel bring-up.
void boardIoLcdPowerEnable(bool on);
void boardIoLcdReset(bool on);
