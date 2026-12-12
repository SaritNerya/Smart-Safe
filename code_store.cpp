#include "code_store.h"
#include "config.h"
#include <avr/eeprom.h>
#include <string.h>

#define EE_MAGIC_HI   0x5A
#define EE_MAGIC_LO   0xFE
#define EE_SIZE       (2 + CODE_LEN + 1)   // magic + digits + checksum

static char currentCode[CODE_LEN + 1];     // the code in use (RAM)
static CodeSource source = CODE_FROM_DEFAULT;

static uint8_t eeImage[EE_SIZE];           // bytes waiting to be written
static uint8_t eeWriteIndex = EE_SIZE;     // EE_SIZE = nothing to write

// Checksum: sum of the digits, inverted. 0xFF EEPROM never matches by chance,
// and a code of "0000" does not give a checksum of 0.
static uint8_t checksum(const char *digits) {
  uint8_t sum = 0;
  for (uint8_t i = 0; i < CODE_LEN; i++) {
    sum += (uint8_t)digits[i];
  }
  return (uint8_t)~sum;
}

bool codeStoreIsValid(const char *code) {
  for (uint8_t i = 0; i < CODE_LEN; i++) {
    if (code[i] < '0' || code[i] > '9') {
      return false;
    }
  }
  return code[CODE_LEN] == '\0';
}

void codeStoreInit() {
  uint8_t buf[EE_SIZE];
  eeprom_read_block(buf, (const void *)CODE_EE_ADDR, EE_SIZE);   // reading is fast

  char digits[CODE_LEN + 1];
  memcpy(digits, &buf[2], CODE_LEN);
  digits[CODE_LEN] = '\0';

  if (buf[0] == EE_MAGIC_HI && buf[1] == EE_MAGIC_LO &&
      codeStoreIsValid(digits) && buf[EE_SIZE - 1] == checksum(digits)) {
    strcpy(currentCode, digits);
    source = CODE_FROM_EEPROM;
  } else {
    strcpy_P(currentCode, PSTR(SECRET_CODE));   // default from flash
    source = CODE_FROM_DEFAULT;
  }
  eeWriteIndex = EE_SIZE;
}

void codeStoreUpdate() {
  if (eeWriteIndex >= EE_SIZE || !eeprom_is_ready()) {
    return;                                  // nothing to do / last byte still writing
  }
  // eeprom_update_byte writes only if the byte changed (EEPROM wear: ~100,000 writes)
  eeprom_update_byte((uint8_t *)(CODE_EE_ADDR + eeWriteIndex), eeImage[eeWriteIndex]);
  eeWriteIndex++;
}

bool codeStoreMatches(const char *code) {
  return strcmp(code, currentCode) == 0;
}

bool codeStoreSave(const char *code) {
  if (!codeStoreIsValid(code)) {
    return false;
  }
  strcpy(currentCode, code);
  source = CODE_FROM_EEPROM;

  // Checksum is written last: if power fails in the middle, it does not match
  // and the next boot falls back to the default code (never to a half code).
  eeImage[0] = EE_MAGIC_HI;
  eeImage[1] = EE_MAGIC_LO;
  memcpy(&eeImage[2], code, CODE_LEN);
  eeImage[EE_SIZE - 1] = checksum(code);
  eeWriteIndex = 0;                          // a new save restarts the write
  return true;
}

bool codeStoreBusy() {
  return eeWriteIndex < EE_SIZE;
}

CodeSource codeStoreSource() {
  return source;
}
