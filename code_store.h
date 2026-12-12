// code_store.h - the secret code in RAM + EEPROM (bonus 1)
#ifndef CODE_STORE_H
#define CODE_STORE_H

#include <Arduino.h>

// EEPROM layout (7 bytes from CODE_EE_ADDR, config.h):
//   [0..1] magic 0x5AFE   [2..5] 4 code digits ('0'..'9')   [6] checksum
// Empty EEPROM (0xFF), wrong magic, a non-digit or a bad checksum
// -> the default code SECRET_CODE ("1234") is used.
//
// Writing an EEPROM byte takes ~3.4ms, 7 bytes ~24ms > the 20ms loop budget.
// So codeStoreSave() only changes the RAM copy (the new code works at once)
// and codeStoreUpdate() writes one byte per loop, only when the EEPROM is ready.

enum CodeSource {
  CODE_FROM_DEFAULT,     // EEPROM empty or damaged
  CODE_FROM_EEPROM
};

void codeStoreInit();                  // setup(): load and check the EEPROM
void codeStoreUpdate();                // call every loop: background EEPROM write
bool codeStoreIsValid(const char *code);   // exactly CODE_LEN digits
bool codeStoreMatches(const char *code);   // compare with the current code
bool codeStoreSave(const char *code);  // false if not CODE_LEN digits
bool codeStoreBusy();                  // EEPROM write still running
CodeSource codeStoreSource();

#endif
