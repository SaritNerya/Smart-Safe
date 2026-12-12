// watchdog.h - watchdog timer and "why did the board restart?" (bonus 3)
//
// The watchdog (WDT) is a separate timer inside the ATmega328P with its own
// 128kHz oscillator. loop() must call wdt_reset() at least every 2 seconds.
// If it does not (the program is stuck), the watchdog restarts the board.
//
// On every start we find out why it started (MCUSR register + a note in RAM)
// and print it on the UART, e.g. "Reset by: WATCHDOG (loop stuck)".
#ifndef WATCHDOG_H
#define WATCHDOG_H

#include <Arduino.h>

enum ResetCause : uint8_t {
  RST_POWER,       // power turned on (or USB plugged in)
  RST_EXTERNAL,    // RESET button, or the IDE uploading a new program
  RST_BROWNOUT,    // supply voltage dropped below ~2.7V
  RST_WATCHDOG     // the watchdog was not fed in time
};

void watchdogInit();             // in setup() after uartInit(): works out and prints the reset cause
void watchdogStart();            // last line of setup(): 2s timeout, interrupt + reset mode
ResetCause watchdogResetCause(); // cause of the last start (for STATUS)
const __FlashStringHelper *watchdogCauseName();

// UART test commands. Both never return: the watchdog restarts the board.
void watchdogReboot();           // REBOOT: planned restart in ~16ms
void watchdogSimulateHang();     // HANG: endless loop, the real 2s watchdog must catch it

#endif
