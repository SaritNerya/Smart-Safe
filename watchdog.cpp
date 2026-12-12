#include "watchdog.h"
#include "config.h"
#include <avr/wdt.h>

// ---------- How we know why the board started ----------
// 1. MCUSR (MCU Status Register): the hardware sets one bit for the reset cause.
//      bit 0 PORF  power-on        bit 2 BORF  brown-out (low voltage)
//      bit 1 EXTRF RESET pin       bit 3 WDRF  watchdog
//    The bits stay set until software clears them, so we read and clear it
//    on every start. While WDRF is set the watchdog cannot be switched off,
//    so clearing MCUSR also prevents an endless chain of watchdog resets.
// 2. A note in RAM that survives a reset (.noinit): on a real UNO the
//    bootloader (optiboot) runs first, clears MCUSR and leaves us 0x00. So
//    before a watchdog reset we write the reason into RAM ourselves.
//    RAM is kept through a reset, but is random after the power was off.

#define WARM_MAGIC   0xB007u   // "RAM was kept": this is not a power-on
#define MARK_NONE    0
#define MARK_REBOOT  1         // REBOOT command
#define MARK_STUCK   2         // watchdog interrupt: loop() did not feed in time

// .noinit = not cleared at startup (normal globals are set to 0)
static uint8_t  bootMcusr  __attribute__((section(".noinit")));
static uint16_t warmMagic  __attribute__((section(".noinit")));
static volatile uint8_t wdtMark __attribute__((section(".noinit")));

static ResetCause cause = RST_POWER;
static uint8_t causeMark = MARK_NONE;
static bool causeGuessed = false;

// Runs before main(), before the Arduino init() and before any constructor
// (.init3 section, as in the avr-libc wdt.h documentation). A watchdog reset
// leaves the watchdog running with ~16ms timeout, so it must be stopped
// before the slow setup() (the LCD init alone takes ~1.1s).
void watchdogEarly() __attribute__((naked, used, section(".init3")));
void watchdogEarly() {
  bootMcusr = MCUSR;
  MCUSR = 0;          // clears WDRF, only then does wdt_disable() work
  wdt_disable();
}

// Watchdog interrupt: comes after 2s without wdt_reset(). The program is stuck,
// so we only leave a note in RAM and restart at once (no Serial in an ISR).
// If interrupts are off while stuck, this ISR cannot run: then the hardware
// resets on the next timeout anyway (2s later). The note is just missing.
ISR(WDT_vect) {
  wdtMark = MARK_STUCK;
  wdt_enable(WDTO_15MS);   // WDIE is now 0 -> plain reset mode, reset in ~16ms
  while (true) {
  }
}

void watchdogInit() {
  bool warm = (warmMagic == WARM_MAGIC);       // RAM survived -> not power-on
  uint8_t mark = warm ? wdtMark : MARK_NONE;   // after power-on the note is random

  if (bootMcusr & (1 << PORF)) {
    cause = RST_POWER;
  } else if ((bootMcusr & (1 << WDRF)) || mark != MARK_NONE) {
    cause = RST_WATCHDOG;
  } else if (bootMcusr & (1 << BORF)) {
    cause = RST_BROWNOUT;
  } else if (bootMcusr & (1 << EXTRF)) {
    cause = RST_EXTERNAL;
  } else {
    // MCUSR = 0: the bootloader cleared it (real UNO). Guess from the RAM.
    cause = warm ? RST_EXTERNAL : RST_POWER;
    causeGuessed = true;
  }
  causeMark = (cause == RST_WATCHDOG) ? mark : MARK_NONE;

  warmMagic = WARM_MAGIC;   // from now on RAM is "warm"
  wdtMark = MARK_NONE;      // no note until the next watchdog reset

  Serial.print(F("Reset by: "));
  Serial.print(watchdogCauseName());
  if (causeMark == MARK_REBOOT) {
    Serial.print(F(" (REBOOT command)"));
  } else if (causeMark == MARK_STUCK) {
    Serial.print(F(" (loop stuck)"));
  }
  if (causeGuessed) {
    Serial.print(F(" (guess)"));
  }
  Serial.print(F(" MCUSR=0x"));
  if (bootMcusr < 0x10) {
    Serial.print('0');
  }
  Serial.println(bootMcusr, HEX);
}

void watchdogStart() {
  wdt_enable(WDTO_2S);       // reset mode, 2s timeout (longest loop is ~17ms)
  WDTCSR |= (1 << WDIE);     // + interrupt first: leaves the "stuck" note, then reset
}

ResetCause watchdogResetCause() {
  return cause;
}

const __FlashStringHelper *watchdogCauseName() {
  switch (cause) {
    case RST_EXTERNAL: return F("EXTERNAL");
    case RST_BROWNOUT: return F("BROWNOUT");
    case RST_WATCHDOG: return F("WATCHDOG");
    default:           return F("POWER");
  }
}

void watchdogReboot() {
  wdtMark = MARK_REBOOT;
  wdt_enable(WDTO_15MS);     // plain reset mode (WDIE = 0), no wdt_reset() -> reset
  while (true) {
  }
}

void watchdogSimulateHang() {
  while (true) {             // the course's "while (true) {}": loop() never comes
  }                          // back, wdt_reset() is not called -> WDT interrupt at 2s
}
