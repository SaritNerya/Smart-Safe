// smart_safe.ino - Smart safe, main loop
// Calls modules only, no direct pin access here.
// In Wokwi this file must be named sketch.ino.

#include <avr/wdt.h>
#include "config.h"
#include "hal_keypad.h"
#include "hal_vibration.h"
#include "hal_lock.h"
#include "hal_buzzer.h"
#include "hal_display.h"
#include "safe_fsm.h"
#include "uart_cmd.h"
#include "code_store.h"
#include "watchdog.h"

// Run one module and record how long it took (TIMES command)
static void timed(uint8_t module, void (*update)()) {
  unsigned long startUs = micros();
  update();
  uartRecordModuleTime(module, micros() - startUs);
}

void setup() {
  // MCUSR was already read and cleared, and the watchdog stopped, before
  // setup() (watchdogEarly() in watchdog.cpp runs before main()).
  codeStoreInit();        // load the code from the EEPROM (or the default 1234)
  uartInit();             // prints CODE=EEPROM / CODE=DEFAULT
  watchdogInit();         // prints "Reset by: ..." (bonus 3)
  displayInit();
  displayShowMessage(F("Hello"), F("Smart Safe v0.7W"));
  displayFlush();         // setup() may block: show the boot screen at once

  keypadInit();
  vibrationInit();
  lockInit();
  buzzerInit();
  fsmInit();

  // Last line of setup(), after all slow init (LCD ~1.1s), as in the lesson:
  // from here on loop() must call wdt_reset() at least every 2 seconds.
  watchdogStart();
}

void loop() {
  unsigned long loopStartUs = micros();
  wdt_reset();            // "I'm alive": the only place that feeds the watchdog

  timed(MOD_VIBRATION, vibrationUpdate);   // ISR edges -> hits, before the FSM reads them
  timed(MOD_FSM, fsmUpdate);               // keypad, vibration, state logic, LCD content
  timed(MOD_DISPLAY, displayUpdate);       // a few changed LCD characters, LCD check
  timed(MOD_LOCK, lockUpdate);
  timed(MOD_BUZZER, buzzerUpdate);
  timed(MOD_UART, uartUpdate);
  timed(MOD_CODE, codeStoreUpdate);        // one EEPROM byte per loop while saving

  uartRecordLoopTime(micros() - loopStartUs);   // LOOPMAX in STATUS (target < 20ms)
}
