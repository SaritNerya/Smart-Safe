#include "safe_fsm.h"
#include "config.h"
#include "hal_keypad.h"
#include "hal_vibration.h"
#include "hal_lock.h"
#include "hal_buzzer.h"
#include "hal_display.h"
#include "code_store.h"
#include <string.h>

// Stage 4: state machine LOCKED / UNLOCKED / ALERT.
// Keys: 0-9 = code digit, # = confirm, * = delete last digit, A = lock (in UNLOCKED).
// Bonus 1: in UNLOCKED, B starts a code change: new code + #, the same code
// again + #, then it is saved in the EEPROM (code_store). C cancels.
// The FSM never touches pins: it only calls HAL functions.
// The LCD is redrawn only when its content changed, and at most every
// LCD_MIN_UPDATE_MS (I2C is slow, see the timing table in the plan).

static SafeState currentState = STATE_LOCKED;

// ---------- Code entry (bounded buffer) ----------
static char codeBuf[CODE_LEN + 1];   // digits + '\0'
static uint8_t codeLen = 0;
static uint8_t wrongTries = 0;
static uint8_t alertVibCount = 0;

// ---------- Code change (bonus 1, only inside UNLOCKED) ----------
enum ChangeStep {
  CHG_NONE,        // normal UNLOCKED screen
  CHG_NEW,         // typing the new code
  CHG_CONFIRM      // typing the new code again
};
static ChangeStep changeStep = CHG_NONE;
static char newCode[CODE_LEN + 1];         // first entry, kept until the confirm
static unsigned long changeLastKeyMs = 0;  // for CODE_CHANGE_TIMEOUT_MS

// ---------- LCD ----------
enum LcdMessage {
  MSG_NONE,
  MSG_WRONG,      // "Wrong (n/3)" or "Wrong code" for MSG_SHOW_MS
  MSG_SAVED,      // code change: "Code saved"
  MSG_NO_MATCH,   // code change: the two entries differ
  MSG_SHORT,      // code change: # with less than CODE_LEN digits
  MSG_CANCELLED   // code change: C key or timeout
};

static LcdMessage lcdMessage = MSG_NONE;
static unsigned long messageStartMs = 0;
static bool lcdDirty = true;
static unsigned long lastLcdMs = 0;

// ---------- Helpers ----------
static void clearCode() {
  codeLen = 0;
  codeBuf[0] = '\0';
}

static bool codeIsCorrect() {
  return codeLen == CODE_LEN && codeStoreMatches(codeBuf);   // code from EEPROM / default
}

static void endCodeChange() {
  changeStep = CHG_NONE;
  memset(newCode, 0, sizeof(newCode));   // do not leave the code in RAM
  clearCode();
}

static void showMessage(LcdMessage msg) {
  lcdMessage = msg;
  messageStartMs = millis();
  lcdDirty = true;
}

// Entry actions of every state are in one place
static void enterState(SafeState newState) {
  currentState = newState;
  endCodeChange();                 // also clears the code buffer
  lcdMessage = MSG_NONE;
  lcdDirty = true;

  switch (newState) {
    case STATE_LOCKED:
      buzzerStop();
      if (lockIsOpen()) {
        lockClose();
      }
      buzzerBeep(BUZZER_LONG_MS);
      break;

    case STATE_UNLOCKED:
      wrongTries = 0;
      buzzerStop();              // silences the alarm when coming from ALERT
      lockOpen();
      buzzerBeep(BUZZER_LONG_MS);
      break;

    case STATE_ALERT:
      alertVibCount = 0;
      if (lockIsOpen()) {
        lockClose();             // only a safety net: ALERT comes from LOCKED
      }
      buzzerStartAlarm();
      break;
  }
}

// Digits and * edit the code buffer (LOCKED, ALERT and code change).
// Returns true if the key was a digit or *.
static bool editCodeKey(char key) {
  if (key >= '0' && key <= '9') {
    if (codeLen < CODE_LEN) {          // extra digits are ignored (no overflow)
      codeBuf[codeLen++] = key;
      codeBuf[codeLen] = '\0';
    }
    lcdMessage = MSG_NONE;
    lcdDirty = true;
    buzzerBeep(BUZZER_SHORT_MS);
  } else if (key == '*') {
    if (codeLen > 0) {
      codeBuf[--codeLen] = '\0';
    }
    lcdMessage = MSG_NONE;
    lcdDirty = true;
    buzzerBeep(BUZZER_SHORT_MS);
  } else {
    return false;
  }
  return true;
}

// Code entry is the same in LOCKED and ALERT
static void handleCodeKey(char key) {
  if (editCodeKey(key)) {
    return;
  }
  if (key == '#') {
    if (codeIsCorrect()) {
      enterState(STATE_UNLOCKED);      // from LOCKED or ALERT
      return;
    }
    clearCode();
    if (currentState == STATE_LOCKED) {
      wrongTries++;
      if (wrongTries >= MAX_WRONG_TRIES) {
        enterState(STATE_ALERT);
        return;
      }
      buzzerBeep(BUZZER_LONG_MS);
    }
    showMessage(MSG_WRONG);
  }
  // A, B, C, D: no meaning while locked
}

// UNLOCKED, normal screen: A = lock, B = change the code
static void handleOpenKey(char key) {
  if (key == 'A') {
    enterState(STATE_LOCKED);
  } else if (key == 'B') {
    clearCode();
    changeStep = CHG_NEW;
    changeLastKeyMs = millis();
    lcdMessage = MSG_NONE;
    lcdDirty = true;
    buzzerBeep(BUZZER_SHORT_MS);
  }
}

// UNLOCKED, code change: digits, * (delete), # (next / save), C (cancel), A (cancel + lock)
static void handleChangeKey(char key) {
  changeLastKeyMs = millis();
  if (editCodeKey(key)) {
    return;
  }
  switch (key) {
    case 'A':
      enterState(STATE_LOCKED);        // lock at once, the change is dropped
      break;

    case 'C':
      endCodeChange();
      showMessage(MSG_CANCELLED);
      buzzerBeep(BUZZER_LONG_MS);
      break;

    case '#':
      if (codeLen < CODE_LEN) {
        showMessage(MSG_SHORT);
        buzzerBeep(BUZZER_LONG_MS);
      } else if (changeStep == CHG_NEW) {
        strcpy(newCode, codeBuf);      // keep it, ask for it again
        clearCode();
        changeStep = CHG_CONFIRM;
        lcdMessage = MSG_NONE;
        lcdDirty = true;
        buzzerBeep(BUZZER_SHORT_MS);
      } else {                         // CHG_CONFIRM
        bool same = strcmp(newCode, codeBuf) == 0;
        if (same) {
          codeStoreSave(newCode);      // RAM now, EEPROM in the background
        }
        endCodeChange();
        showMessage(same ? MSG_SAVED : MSG_NO_MATCH);
        buzzerBeep(BUZZER_LONG_MS);
      }
      break;

    default:
      break;                           // B, D: no meaning here
  }
}

static void checkChangeTimeout() {
  if (changeStep != CHG_NONE && millis() - changeLastKeyMs >= CODE_CHANGE_TIMEOUT_MS) {
    endCodeChange();
    showMessage(MSG_CANCELLED);
    buzzerBeep(BUZZER_LONG_MS);
  }
}

static void handleKey(char key) {
  switch (currentState) {
    case STATE_LOCKED:
    case STATE_ALERT:
      handleCodeKey(key);
      break;

    case STATE_UNLOCKED:
      if (changeStep == CHG_NONE) {
        handleOpenKey(key);
      } else {
        handleChangeKey(key);
      }
      break;
  }
}

static void handleVibration() {
  if (!vibrationAlarmTriggered()) {    // always read, so an old alarm is not kept
    return;
  }
  switch (currentState) {
    case STATE_LOCKED:
      enterState(STATE_ALERT);
      break;
    case STATE_UNLOCKED:
      break;                           // safe is open: vibration ignored
    case STATE_ALERT:
      if (alertVibCount < 255) {
        alertVibCount++;               // counted for the report only
      }
      break;
  }
}

// Line 2 with the entered code: "Code: **__"
static void buildCodeLine(char *line) {
  strcpy_P(line, PSTR("Code: "));   // text from flash, not RAM
  uint8_t pos = 6;
  for (uint8_t i = 0; i < CODE_LEN; i++) {
    line[pos++] = (i < codeLen) ? '*' : '_';
  }
  line[pos] = '\0';
}

static void updateDisplay() {
  unsigned long now = millis();

  if (lcdMessage != MSG_NONE && (now - messageStartMs >= MSG_SHOW_MS)) {
    lcdMessage = MSG_NONE;             // message expired: back to the state screen
    lcdDirty = true;
  }

  if (!lcdDirty || (now - lastLcdMs < LCD_MIN_UPDATE_MS)) {
    return;
  }
  lcdDirty = false;
  lastLcdMs = now;

  char line2[LCD_COLS + 1];

  switch (currentState) {
    case STATE_LOCKED:
      if (lcdMessage == MSG_WRONG) {
        snprintf_P(line2, sizeof(line2), PSTR("Wrong (%u/%u)"),
                   (unsigned)wrongTries, (unsigned)MAX_WRONG_TRIES);
      } else {
        buildCodeLine(line2);
      }
      displayShowLines(F("LOCKED"), line2);
      break;

    case STATE_UNLOCKED:
      if (changeStep != CHG_NONE) {
        if (lcdMessage == MSG_SHORT) {
          snprintf_P(line2, sizeof(line2), PSTR("Need %u digits"), (unsigned)CODE_LEN);
        } else {
          buildCodeLine(line2);
        }
        if (changeStep == CHG_NEW) {
          displayShowLines(F("New code, #"), line2);
        } else {
          displayShowLines(F("Repeat code, #"), line2);
        }
      } else if (lcdMessage == MSG_SAVED) {
        displayShowMessage(F("OPEN"), F("Code saved"));
      } else if (lcdMessage == MSG_NO_MATCH) {
        displayShowMessage(F("OPEN"), F("No match-not set"));
      } else if (lcdMessage == MSG_CANCELLED) {
        displayShowMessage(F("OPEN"), F("Change cancelled"));
      } else {
        displayShowMessage(F("OPEN"), F("A:lock B:code"));
      }
      break;

    case STATE_ALERT:
      if (lcdMessage == MSG_WRONG) {
        displayShowMessage(F("ALARM!"), F("Wrong code"));
      } else if (codeLen == 0) {
        displayShowMessage(F("ALARM!"), F("Enter code"));
      } else {
        buildCodeLine(line2);
        displayShowLines(F("ALARM!"), line2);
      }
      break;
  }
}

// ---------- Public ----------
void fsmInit() {
  currentState = STATE_LOCKED;         // safe state at power-up (lockInit() closed the lock)
  endCodeChange();
  wrongTries = 0;
  alertVibCount = 0;
  lcdMessage = MSG_NONE;
  lcdDirty = true;
  lastLcdMs = millis() - LCD_MIN_UPDATE_MS;   // allow the first draw at once
}

void fsmUpdate() {
  handleVibration();                   // first: alarm within 50ms of the hit

  checkChangeTimeout();

  char key = keypadGetKey();
  if (key != KEYPAD_NO_KEY) {
    handleKey(key);
  }

  updateDisplay();
}

bool fsmRequestLock() {
  if (currentState != STATE_UNLOCKED) {
    return false;
  }
  enterState(STATE_LOCKED);
  return true;
}

bool fsmRequestReset() {
  if (currentState != STATE_ALERT) {
    return false;
  }
  wrongTries = 0;
  enterState(STATE_LOCKED);
  return true;
}

SetCodeResult fsmRequestSetCode(const char *code) {
  if (currentState != STATE_UNLOCKED) {
    return SETCODE_ERR_STATE;          // only after the current code was entered
  }
  if (!codeStoreSave(code)) {
    return SETCODE_ERR_CODE;           // not exactly CODE_LEN digits
  }
  endCodeChange();                     // a keypad change in progress is dropped
  showMessage(MSG_SAVED);
  buzzerBeep(BUZZER_LONG_MS);
  return SETCODE_OK;
}

SafeState fsmGetState() {
  return currentState;
}

const __FlashStringHelper *fsmStateName(SafeState state) {
  switch (state) {
    case STATE_LOCKED:   return F("LOCKED");
    case STATE_UNLOCKED: return F("UNLOCKED");
    case STATE_ALERT:    return F("ALERT");
  }
  return F("?");
}

uint8_t fsmGetWrongTries() {
  return wrongTries;
}

uint8_t fsmGetAlertVibCount() {
  return alertVibCount;
}
