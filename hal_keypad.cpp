#include "hal_keypad.h"
#include "config.h"

// Stage 6: own 4x4 matrix scan (replaces the Keypad library, same interface).
//
// Columns are inputs with pull-up (read HIGH). A pressed key connects its
// row to its column; if that row is LOW, the column reads LOW.
//
// Scan (every KEYPAD_SCAN_MS), in two steps:
// 1. Quick check: between scans all rows stay output LOW, so any pressed key
//    pulls its column LOW. All columns HIGH -> nothing pressed, done
//    (4 reads, no pin changes: cheap for the CPU and for the simulator).
// 2. Full scan, only when a key is down: one row at a time is driven LOW,
//    the other rows float (INPUT), so two pressed keys can never short a
//    HIGH output to a LOW one. Then all rows go back to output LOW.
//
// The 16 keys are kept as bits of one uint16_t: bit (row * 4 + col).
// Debounce: a new raw reading is accepted only after it stayed the same for
// KEY_DEBOUNCE_MS. Keys that went from released to pressed in the accepted
// state are new presses (stable & ~previous); each is returned once.

static const uint8_t KEY_ROWS = 4;
static const uint8_t KEY_COLS = 4;

static const char keyMap[KEY_ROWS][KEY_COLS] PROGMEM = {   // in flash, not RAM
  { '1', '2', '3', 'A' },
  { '4', '5', '6', 'B' },
  { '7', '8', '9', 'C' },
  { '*', '0', '#', 'D' }
};

static const uint8_t rowPins[KEY_ROWS] = { PIN_KEY_ROW1, PIN_KEY_ROW2, PIN_KEY_ROW3, PIN_KEY_ROW4 };
static const uint8_t colPins[KEY_COLS] = { PIN_KEY_COL1, PIN_KEY_COL2, PIN_KEY_COL3, PIN_KEY_COL4 };

static uint16_t lastRaw = 0;          // last scan result
static uint16_t stableKeys = 0;       // debounced state
static uint16_t pendingPresses = 0;   // new presses not yet returned
static unsigned long lastScanMs = 0;
static unsigned long rawChangedMs = 0;

static void allRowsLow() {
  for (uint8_t r = 0; r < KEY_ROWS; r++) {
    pinMode(rowPins[r], OUTPUT);            // PORT bit is 0 -> output LOW
  }
}

static bool anyColumnLow() {
  for (uint8_t c = 0; c < KEY_COLS; c++) {
    if (digitalRead(colPins[c]) == LOW) {
      return true;
    }
  }
  return false;
}

// One scan of the matrix: returns a bit mask of the pressed keys
static uint16_t scanMatrix() {
  if (!anyColumnLow()) {
    return 0;                               // step 1: no key down
  }

  for (uint8_t r = 0; r < KEY_ROWS; r++) {
    pinMode(rowPins[r], INPUT);             // all rows floating (no pull-up: PORT bit 0)
  }
  uint16_t pressed = 0;
  for (uint8_t r = 0; r < KEY_ROWS; r++) {  // step 2: one row LOW at a time
    pinMode(rowPins[r], OUTPUT);
    delayMicroseconds(KEY_SETTLE_US);       // let the line settle (wire capacitance)
    for (uint8_t c = 0; c < KEY_COLS; c++) {
      if (digitalRead(colPins[c]) == LOW) {
        pressed |= (uint16_t)1 << (r * KEY_COLS + c);
      }
    }
    pinMode(rowPins[r], INPUT);
  }
  allRowsLow();                             // ready for the next quick check
  delayMicroseconds(KEY_SETTLE_US);
  return pressed;
}

void keypadInit() {
  for (uint8_t r = 0; r < KEY_ROWS; r++) {
    digitalWrite(rowPins[r], LOW);          // PORT bit 0: LOW as output, no pull-up as input
  }
  allRowsLow();
  for (uint8_t c = 0; c < KEY_COLS; c++) {
    pinMode(colPins[c], INPUT_PULLUP);
  }
  lastRaw = 0;
  stableKeys = 0;
  pendingPresses = 0;
  lastScanMs = millis();
  rawChangedMs = lastScanMs;
}

char keypadGetKey() {
  unsigned long now = millis();

  if (now - lastScanMs >= KEYPAD_SCAN_MS) {   // rollover safe
    lastScanMs = now;
    uint16_t raw = scanMatrix();

    if (raw != lastRaw) {
      lastRaw = raw;                          // still bouncing: restart the debounce time
      rawChangedMs = now;
    } else if (raw != stableKeys && (now - rawChangedMs >= KEY_DEBOUNCE_MS)) {
      pendingPresses |= raw & (uint16_t)~stableKeys;   // released -> pressed only
      stableKeys = raw;                                 // releases are accepted too
    }
  }

  if (pendingPresses == 0) {
    return KEYPAD_NO_KEY;
  }
  for (uint8_t i = 0; i < KEY_ROWS * KEY_COLS; i++) {   // lowest bit first
    uint16_t bit = (uint16_t)1 << i;
    if (pendingPresses & bit) {
      pendingPresses &= (uint16_t)~bit;
      return (char)pgm_read_byte(&keyMap[i / KEY_COLS][i % KEY_COLS]);
    }
  }
  return KEYPAD_NO_KEY;
}
