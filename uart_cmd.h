// uart_cmd.h - UART commands and status report
#ifndef UART_CMD_H
#define UART_CMD_H

#include <Arduino.h>

void uartInit();
void uartUpdate();                           // call every loop: commands, reports
void uartRecordLoopTime(unsigned long us);   // call at the end of loop() with its duration

// Per-module time (max since boot), printed by the TIMES command
enum ModuleId {
  MOD_VIBRATION,
  MOD_FSM,
  MOD_DISPLAY,
  MOD_LOCK,
  MOD_BUZZER,
  MOD_UART,
  MOD_CODE,        // bonus 1: background EEPROM write
  MOD_COUNT
};
void uartRecordModuleTime(uint8_t module, unsigned long us);

#endif
