// safe_fsm.h - safe state machine (no direct hardware access, calls HAL only)
#ifndef SAFE_FSM_H
#define SAFE_FSM_H

#include <Arduino.h>

enum SafeState {
  STATE_LOCKED,
  STATE_UNLOCKED,
  STATE_ALERT
};

void fsmInit();
void fsmUpdate();          // call every loop: keypad, vibration, LCD

// Requests from UART (uart_cmd). Return false if not allowed in the current state.
bool fsmRequestLock();     // UNLOCKED -> LOCKED
bool fsmRequestReset();    // ALERT -> LOCKED (silence, stays locked)

// Bonus 1: UART SETCODE. Allowed only in UNLOCKED, code = exactly CODE_LEN digits.
enum SetCodeResult {
  SETCODE_OK,
  SETCODE_ERR_STATE,
  SETCODE_ERR_CODE
};
SetCodeResult fsmRequestSetCode(const char *code);

SafeState fsmGetState();
const __FlashStringHelper *fsmStateName(SafeState state);
uint8_t fsmGetWrongTries();     // wrong codes in a row (0..MAX_WRONG_TRIES)
uint8_t fsmGetAlertVibCount();  // vibration alarms counted while in ALERT (report only)

#endif
