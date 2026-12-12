// hal_vibration.h - vibration switch on INT0 (pushbutton in Wokwi)
#ifndef HAL_VIBRATION_H
#define HAL_VIBRATION_H

#include <Arduino.h>

void vibrationInit();
void vibrationUpdate();            // call every loop: turns raw ISR edges into hits
bool vibrationAlarmTriggered();    // true once when hits in the window reach the threshold
uint8_t vibrationHitsInWindow();   // hits counted in the current window (for debug and tuning)

#endif
