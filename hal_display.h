// hal_display.h - LCD1602 over I2C (non-blocking, with fault detection and recovery)
#ifndef HAL_DISPLAY_H
#define HAL_DISPLAY_H

#include <Arduino.h>

// The show functions only fill a RAM copy of the screen (no I2C).
// displayUpdate() writes at most LCD_CHARS_PER_LOOP changed characters per
// call, so one loop() never waits for a full LCD redraw (~30ms over I2C).
//
// Fault handling (stage 6): every LCD_CHECK_MS the LCD address is probed on
// I2C. No answer -> FLAG_LCD_OK goes down, no more writes, D13 blinks.
// Answer again -> non-blocking re-init, then the current screen is redrawn.

void displayInit();
void displayUpdate();        // call every loop
void displayFlush();         // write everything now (blocking, for setup() only)

// Both lines from flash (F("...")) - fixed texts
void displayShowMessage(const __FlashStringHelper *line1,
                        const __FlashStringHelper *line2);
// Line 1 from flash, line 2 from a RAM buffer (e.g. "Code: **__")
void displayShowLines(const __FlashStringHelper *line1, const char *line2);

bool displayIsOk();
void displayInjectFault();   // UART FAULT: LCD treated as missing for LCD_FAULT_SIM_MS

#endif
