// sys_status.h - system status flags (one byte, bit masks) and free RAM
#ifndef SYS_STATUS_H
#define SYS_STATUS_H

#include <Arduino.h>

// One bit per condition. Set with |=, clear with &= ~mask, test with &.
#define FLAG_LCD_OK         (1 << 0)   // LCD answers on I2C and is initialised
#define FLAG_LCD_FAULT_SIM  (1 << 1)   // LCD fault injected by the UART FAULT command
#define FLAG_LCD_REINIT     (1 << 2)   // LCD is back, non-blocking re-init running
#define FLAG_SERVO_MOVING   (1 << 3)   // servo attached and moving
#define FLAG_LOCK_OPEN      (1 << 4)   // last servo command was "open"
#define FLAG_ALARM_ON       (1 << 5)   // buzzer alarm pattern running

// Changed only from loop() code, never from an ISR, so no volatile / atomic needed.
extern uint8_t sysFlags;

static inline void flagSet(uint8_t mask)   { sysFlags |= mask; }
static inline void flagClear(uint8_t mask) { sysFlags &= (uint8_t)~mask; }
static inline bool flagIsSet(uint8_t mask) { return (sysFlags & mask) != 0; }

// Bytes between the top of the heap and the top of the stack (free SRAM now)
int freeRam();

#endif
