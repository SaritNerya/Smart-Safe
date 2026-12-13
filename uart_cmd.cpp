#include "uart_cmd.h"
#include "config.h"
#include "safe_fsm.h"
#include "hal_display.h"
#include "sys_status.h"
#include "code_store.h"
#include "hal_vibration.h"
#include "watchdog.h"
#include <string.h>

// Stage 5: UART protocol (plan, section 7). 9600 baud, one command per line.
//   STATUS -> STATE=LOCKED TRIES=1 VIB=3 LCD=OK LOOPMAX=4.2ms RAM=1210 FLAGS=0x01
//   LOCK   -> OK / ERR STATE        RESET -> OK / ERR STATE
//   TIMES  -> max time of every module since boot, e.g. VIB=0.1 FSM=0.4 ... (ms)
//   FAULT  -> OK (LCD treated as missing for LCD_FAULT_SIM_MS: "ERR LCD", then "LCD OK")
//   SETCODE 4321 -> OK / ERR STATE (only in UNLOCKED) / ERR CODE (not 4 digits),
//                   then "EEPROM SAVED" when the background write is done (bonus 1)
//   REBOOT -> OK, then a planned watchdog reset in ~16ms (bonus 1: the code survives).
//   HANG   -> OK, then an endless loop: the 2s watchdog must restart the board
//             (bonus 3). Boot then prints "Reset by: WATCHDOG ...".
//             REBOOT and HANG: ERR STATE in ALERT (a reset must not silence the alarm),
//             ERR BUSY while the EEPROM is being written
//   anything else -> ERR CMD,   line longer than CMD_MAX -> ERR LEN
// Input: case is ignored, spaces/tabs around the command are ignored,
// other control characters are dropped, empty lines are ignored.
// Reports: the status line every UART_REPORT_MS and on every state change,
// "ERR LCD" / "LCD OK" when the LCD flag changes.
// No command opens the safe (security).

static char cmdBuf[CMD_MAX + 1];    // bounded line buffer (+1 for '\0')
static uint8_t cmdLen = 0;
static bool cmdTooLong = false;

static SafeState lastReportedState = STATE_LOCKED;
static bool lastLcdOk = true;
static unsigned long lastReportMs = 0;
static unsigned long loopMaxUs = 0;
static unsigned long moduleMaxUs[MOD_COUNT];

// Module names for TIMES, same order as enum ModuleId (in flash)
static const char NAME_VIB[] PROGMEM = "VIB";
static const char NAME_FSM[] PROGMEM = "FSM";
static const char NAME_DISP[] PROGMEM = "DISP";
static const char NAME_LOCK[] PROGMEM = "LOCK";
static const char NAME_BUZZ[] PROGMEM = "BUZZ";
static const char NAME_UART[] PROGMEM = "UART";
static const char NAME_CODE[] PROGMEM = "CODE";
static const char *const MODULE_NAMES[MOD_COUNT] PROGMEM = {
  NAME_VIB, NAME_FSM, NAME_DISP, NAME_LOCK, NAME_BUZZ, NAME_UART, NAME_CODE
};
static bool lastEepromBusy = false;

// us -> "12.3" (ms with one decimal, no float)
static void printMs(unsigned long us) {
  Serial.print(us / 1000UL);
  Serial.print('.');
  Serial.print((us % 1000UL) / 100UL);
}

// "VIB=0.1 FSM=0.4 DISP=5.0 LOCK=0.1 BUZZ=0.1 UART=6.2 (ms)"
static void printTimes() {
  for (uint8_t i = 0; i < MOD_COUNT; i++) {
    Serial.print((const __FlashStringHelper *)pgm_read_word(&MODULE_NAMES[i]));
    Serial.print('=');
    printMs(moduleMaxUs[i]);
    Serial.print(' ');
  }
  Serial.println(F("(ms)"));
}

// "STATE=LOCKED TRIES=1 VIB=3 LCD=OK LOOPMAX=4.2ms RAM=1210 FLAGS=0x01"
// RAM = free SRAM in bytes (freeRam), FLAGS = sysFlags byte (bits in sys_status.h)
static void printStatus() {
  Serial.print(F("STATE="));
  Serial.print(fsmStateName(fsmGetState()));
  Serial.print(F(" TRIES="));
  Serial.print(fsmGetWrongTries());
  Serial.print(F(" VIB="));
  Serial.print(fsmGetAlertVibCount());
  Serial.print(F(" LCD="));
  Serial.print(displayIsOk() ? F("OK") : F("FAIL"));
  Serial.print(F(" MPU="));
  Serial.print(vibrationSensorOk() ? F("OK") : F("FAIL"));

  unsigned long maxUs = loopMaxUs;         // ms with one decimal, no float
  Serial.print(F(" LOOPMAX="));
  Serial.print(maxUs / 1000UL);
  Serial.print('.');
  Serial.print((maxUs % 1000UL) / 100UL);
  Serial.print(F("ms RAM="));
  Serial.print(freeRam());
  Serial.print(F(" FLAGS=0x"));
  if (sysFlags < 0x10) {
    Serial.print('0');
  }
  Serial.println(sysFlags, HEX);

  lastReportMs = millis();                 // next periodic report one period from now
}

// Is the command in the buffer equal to a command name in flash?
static bool isCommand(const char *name_P) {
  return strcmp_P(cmdBuf, name_P) == 0;
}

// "SETCODE 4321": the code after the command name and spaces. The code is never echoed.
static void setCodeCommand() {
  const char *code = cmdBuf + 7;           // strlen("SETCODE")
  while (*code == ' ') {
    code++;
  }
  switch (fsmRequestSetCode(code)) {
    case SETCODE_OK:        Serial.println(F("OK"));        break;
    case SETCODE_ERR_STATE: Serial.println(F("ERR STATE")); break;
    case SETCODE_ERR_CODE:  Serial.println(F("ERR CODE"));  break;
  }
}

// REBOOT and HANG both end in a watchdog reset; refused when a reset would do harm
static bool resetAllowed() {
  if (fsmGetState() == STATE_ALERT) {
    Serial.println(F("ERR STATE"));
    return false;
  }
  if (codeStoreBusy()) {
    Serial.println(F("ERR BUSY"));        // EEPROM write not finished yet
    return false;
  }
  Serial.println(F("OK"));
  Serial.flush();                          // let "OK" leave before the reset
  return true;
}

static void executeCommand() {
  if (isCommand(PSTR("STATUS"))) {
    printStatus();
  } else if (isCommand(PSTR("LOCK"))) {
    Serial.println(fsmRequestLock() ? F("OK") : F("ERR STATE"));
  } else if (isCommand(PSTR("RESET"))) {
    Serial.println(fsmRequestReset() ? F("OK") : F("ERR STATE"));
  } else if (isCommand(PSTR("TIMES"))) {
    printTimes();
  } else if (strncmp_P(cmdBuf, PSTR("SETCODE"), 7) == 0 &&
             (cmdBuf[7] == ' ' || cmdBuf[7] == '\0')) {
    setCodeCommand();
  } else if (isCommand(PSTR("REBOOT"))) {
    if (resetAllowed()) {
      watchdogReboot();
    }
  } else if (isCommand(PSTR("HANG"))) {
    if (resetAllowed()) {
      watchdogSimulateHang();
    }
  } else if (isCommand(PSTR("FAULT"))) {
    displayInjectFault();
    Serial.println(F("OK"));
  } else {
    Serial.println(F("ERR CMD"));
  }
}

// End of line: check length, trim trailing spaces, run the command
static void endOfLine() {
  if (cmdTooLong) {
    Serial.println(F("ERR LEN"));
  } else {
    while (cmdLen > 0 && cmdBuf[cmdLen - 1] == ' ') {
      cmdLen--;                            // trailing spaces
    }
    if (cmdLen > 0) {                      // empty lines (e.g. "\r\n") are ignored
      cmdBuf[cmdLen] = '\0';
      executeCommand();
    }
  }
  cmdLen = 0;
  cmdTooLong = false;
}

static void readCommands() {
  while (Serial.available() > 0) {
    char c = Serial.read();

    if (c == '\n' || c == '\r') {
      endOfLine();
      continue;
    }
    if (c == '\t') {
      c = ' ';
    }
    if (c < ' ' || c > '~') {
      continue;                            // drop other control / non-ASCII bytes
    }
    if (c == ' ' && cmdLen == 0) {
      continue;                            // leading spaces
    }
    if (cmdTooLong) {
      continue;                            // keep reading until end of line
    }
    if (cmdLen >= CMD_MAX) {
      cmdTooLong = true;                   // never write past the buffer
      continue;
    }
    if (c >= 'a' && c <= 'z') {
      c = c - 'a' + 'A';                   // commands are not case sensitive
    }
    cmdBuf[cmdLen++] = c;
  }
}

static void sendReports() {
  SafeState state = fsmGetState();
  if (state != lastReportedState) {        // on every state change, at once
    lastReportedState = state;
    printStatus();
  }

  bool lcdOk = displayIsOk();
  if (lcdOk != lastLcdOk) {
    lastLcdOk = lcdOk;
    Serial.println(lcdOk ? F("LCD OK") : F("ERR LCD"));
  }

  bool eepromBusy = codeStoreBusy();
  if (lastEepromBusy && !eepromBusy) {
    Serial.println(F("EEPROM SAVED"));     // new code fully written
  }
  lastEepromBusy = eepromBusy;

  if (millis() - lastReportMs >= UART_REPORT_MS) {   // periodic, rollover safe
    printStatus();
  }
}

// ---------- Public ----------
void uartInit() {
  Serial.begin(UART_BAUD);
  Serial.println(F("Smart Safe - stage 6 + bonus 1 + bonus 3"));
  Serial.println(F("Commands: STATUS LOCK RESET FAULT TIMES SETCODE REBOOT HANG"));
  Serial.println(codeStoreSource() == CODE_FROM_EEPROM ? F("CODE=EEPROM")
                                                       : F("CODE=DEFAULT"));
  lastEepromBusy = false;
  cmdLen = 0;
  cmdTooLong = false;
  loopMaxUs = 0;
  memset(moduleMaxUs, 0, sizeof(moduleMaxUs));
  lastLcdOk = true;
  lastReportedState = STATE_LOCKED;
  lastReportMs = millis();
}

void uartUpdate() {
  readCommands();
  sendReports();
}

void uartRecordLoopTime(unsigned long us) {
  if (us > loopMaxUs) {
    loopMaxUs = us;
  }
}

void uartRecordModuleTime(uint8_t module, unsigned long us) {
  if (module < MOD_COUNT && us > moduleMaxUs[module]) {
    moduleMaxUs[module] = us;
  }
}