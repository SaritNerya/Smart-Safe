// hal_buzzer.h - buzzer with non-blocking beeps and alarm pattern
#ifndef HAL_BUZZER_H
#define HAL_BUZZER_H

#include <Arduino.h>

void buzzerInit();
void buzzerBeep(unsigned long durationMs);   // one beep, e.g. BUZZER_SHORT_MS / BUZZER_LONG_MS
void buzzerStartAlarm();                     // repeating on/off pattern until buzzerStop()
void buzzerStop();                           // silence now (beep or alarm)
bool buzzerIsAlarmOn();
void buzzerUpdate();                         // call every loop

#endif
