#include "hal_display.h"
#include "config.h"
#include "sys_status.h"
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <string.h>

// Every character sent to the LCD costs ~1.2ms (6 I2C transfers in 4-bit mode
// at 100kHz), so a full clear + redraw took ~30ms and pushed LOOPMAX over the
// 20ms target. Now: a RAM copy of what we want (wanted) and of what is on the
// glass (shown); only differing characters are sent, a few per loop.
//
// Stage 6 - LCD fault:
// - Detect: every LCD_CHECK_MS, Wire.beginTransmission(addr) + endTransmission().
//   0 = the I2C backpack answered (ACK). Wire.setWireTimeout() makes a stuck
//   bus return an error instead of freezing the board.
// - React: FLAG_LCD_OK down, no I2C writes, D13 blinks. Keys, vibration,
//   alarm and UART keep working; the safe stays in its state.
// - Recover: lcd.init() blocks ~1.1s (delay(1000) inside the library), too
//   long for loop(). So the HD44780 init commands are sent one per step,
//   LCD_INIT_STEP_MS apart, then the current screen is redrawn from RAM.

static LiquidCrystal_I2C lcd(LCD_I2C_ADDR, LCD_COLS, LCD_ROWS);

static char wanted[LCD_ROWS][LCD_COLS];
static char shown[LCD_ROWS][LCD_COLS];
static uint8_t scanPos = 0;        // where the next search for a change starts

static unsigned long lastCheckMs = 0;
static unsigned long faultStartMs = 0;
static unsigned long lastBlinkMs = 0;
static unsigned long lastStepMs = 0;
static uint8_t reinitStep = 0;

// HD44780 init in 4-bit mode, one command per step.
// 0x33 + 0x32 = nibbles 3,3,3,2: back to 4-bit mode from any state.
static const uint8_t REINIT_CMDS[] PROGMEM = {
  0x33,   // reset nibbles
  0x32,   // reset nibbles, then 4-bit mode
  0x28,   // function set: 4-bit, 2 lines, 5x8 font
  0x0C,   // display on, cursor off, blink off
  0x01,   // clear (takes up to 2ms -> the next step is LCD_INIT_STEP_MS later)
  0x06    // entry mode: left to right, no shift
};
static const uint8_t REINIT_COUNT = sizeof(REINIT_CMDS);

// Copy one line into the wanted buffer, padded with spaces
static void setLineP(uint8_t row, const __FlashStringHelper *text) {
  const char *p = (const char *)text;
  bool ended = false;
  for (uint8_t col = 0; col < LCD_COLS; col++) {
    char c = ended ? '\0' : (char)pgm_read_byte(p + col);
    if (c == '\0') {
      ended = true;
      c = ' ';
    }
    wanted[row][col] = c;
  }
}

static void setLine(uint8_t row, const char *text) {
  bool ended = false;
  for (uint8_t col = 0; col < LCD_COLS; col++) {
    char c = ended ? '\0' : text[col];
    if (c == '\0') {
      ended = true;
      c = ' ';
    }
    wanted[row][col] = c;
  }
}

// Send up to maxChars changed characters. Returns true when nothing is left.
static bool writeChanges(uint8_t maxChars) {
  const uint8_t cells = LCD_ROWS * LCD_COLS;
  uint8_t sent = 0;
  int8_t cursorPos = -1;           // LCD cursor position we know, -1 = unknown

  for (uint8_t n = 0; n < cells; n++) {
    uint8_t pos = (scanPos + n) % cells;
    uint8_t row = pos / LCD_COLS;
    uint8_t col = pos % LCD_COLS;
    if (wanted[row][col] == shown[row][col]) {
      continue;
    }
    if (sent >= maxChars) {
      scanPos = pos;               // continue from here next loop
      return false;
    }
    if (cursorPos != (int8_t)pos) {
      lcd.setCursor(col, row);     // only when not right after the last char
    }
    lcd.write((uint8_t)wanted[row][col]);
    shown[row][col] = wanted[row][col];
    cursorPos = (col == LCD_COLS - 1) ? -1 : pos + 1;   // no auto-wrap to row 2
    sent++;
  }
  scanPos = 0;
  return true;
}

// Does the I2C backpack answer at its address? (~0.2ms)
static bool lcdAnswers() {
  Wire.beginTransmission(LCD_I2C_ADDR);
  uint8_t err = Wire.endTransmission();   // 0 = ACK, 2 = no answer, 5 = timeout
  if (Wire.getWireTimeoutFlag()) {
    Wire.clearWireTimeoutFlag();
    return false;
  }
  return err == 0;
}

static void lcdLost() {
  flagClear(FLAG_LCD_OK | FLAG_LCD_REINIT);
  lastBlinkMs = millis();
}

static void startReinit() {
  flagSet(FLAG_LCD_REINIT);
  reinitStep = 0;
  lastStepMs = millis();           // first command one step later (LCD power settles)
}

// One init command per call, LCD_INIT_STEP_MS apart
static void reinitStepRun(unsigned long now) {
  if (now - lastStepMs < LCD_INIT_STEP_MS) {
    return;
  }
  lastStepMs = now;
  if (reinitStep == 0) {
    lcd.backlight();
  }
  lcd.command(pgm_read_byte(&REINIT_CMDS[reinitStep]));
  reinitStep++;
  if (reinitStep >= REINIT_COUNT) {
    memset(shown, ' ', sizeof(shown));   // glass is blank after clear
    scanPos = 0;
    flagClear(FLAG_LCD_REINIT);
    flagSet(FLAG_LCD_OK);                // uart_cmd reports "LCD OK"
    digitalWrite(PIN_STATUS_LED, LOW);
  }
}

// Every LCD_CHECK_MS: is the LCD still there / back again?
static void checkLcd(unsigned long now) {
  bool present;
  if (flagIsSet(FLAG_LCD_FAULT_SIM)) {
    if (now - faultStartMs < LCD_FAULT_SIM_MS) {
      present = false;                   // injected fault still active
    } else {
      flagClear(FLAG_LCD_FAULT_SIM);     // injected fault over: use the real check
      present = lcdAnswers();
    }
  } else {
    present = lcdAnswers();
  }

  if (!present) {
    if (flagIsSet(FLAG_LCD_OK | FLAG_LCD_REINIT)) {
      lcdLost();
    }
  } else if (!flagIsSet(FLAG_LCD_OK | FLAG_LCD_REINIT)) {
    startReinit();
  }
}

// ---------- Public ----------
void displayInit() {
  pinMode(PIN_STATUS_LED, OUTPUT);
  digitalWrite(PIN_STATUS_LED, LOW);

  lcd.init();                      // blocking ~1.1s: OK in setup(), watchdog not on yet
  Wire.setWireTimeout(I2C_TIMEOUT_US, true);   // after lcd.init(), which calls Wire.begin()
  lcd.backlight();
  lcd.clear();
  memset(wanted, ' ', sizeof(wanted));
  memset(shown, ' ', sizeof(shown));   // after clear() the glass is blank
  scanPos = 0;
  reinitStep = 0;

  flagClear(FLAG_LCD_OK | FLAG_LCD_FAULT_SIM | FLAG_LCD_REINIT);
  if (lcdAnswers()) {
    flagSet(FLAG_LCD_OK);
  } else {
    lcdLost();                     // no LCD at boot: the rest of the safe still starts
  }
  lastCheckMs = millis();
}

void displayUpdate() {
  unsigned long now = millis();

  if (now - lastCheckMs >= LCD_CHECK_MS) {
    lastCheckMs = now;
    checkLcd(now);
  }

  if (flagIsSet(FLAG_LCD_OK)) {
    writeChanges(LCD_CHARS_PER_LOOP);
  } else if (flagIsSet(FLAG_LCD_REINIT)) {
    reinitStepRun(now);
  } else if (now - lastBlinkMs >= LED_BLINK_MS) {
    lastBlinkMs = now;             // LCD missing: blink D13
    digitalWrite(PIN_STATUS_LED, !digitalRead(PIN_STATUS_LED));
  }
}

void displayFlush() {
  if (!flagIsSet(FLAG_LCD_OK)) {
    return;
  }
  writeChanges(LCD_ROWS * LCD_COLS);
}

void displayShowMessage(const __FlashStringHelper *line1,
                        const __FlashStringHelper *line2) {
  setLineP(0, line1);
  setLineP(1, line2);
}

void displayShowLines(const __FlashStringHelper *line1, const char *line2) {
  setLineP(0, line1);
  setLine(1, line2);
}

bool displayIsOk() {
  return flagIsSet(FLAG_LCD_OK);
}

void displayInjectFault() {
  flagSet(FLAG_LCD_FAULT_SIM);
  faultStartMs = millis();
  lastCheckMs = faultStartMs;      // next check one period from now
  lcdLost();
}
