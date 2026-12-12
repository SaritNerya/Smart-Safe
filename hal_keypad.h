// hal_keypad.h - 4x4 keypad, own matrix scan with debouncing (stage 6)
#ifndef HAL_KEYPAD_H
#define HAL_KEYPAD_H

#include <Arduino.h>

#define KEYPAD_NO_KEY '\0'

void keypadInit();
char keypadGetKey();   // non-blocking: returns one key per press or KEYPAD_NO_KEY

#endif
