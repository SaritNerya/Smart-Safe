// hal_vibration.h - MPU6050/MPU6500 motion sensor (I2C) with its INT pin on INT0
#ifndef HAL_VIBRATION_H
#define HAL_VIBRATION_H

#include <Arduino.h>

void vibrationInit();
void vibrationUpdate();            // call every loop: turns raw ISR edges into hits
bool vibrationAlarmTriggered();    // true once when hits in the window reach the threshold
uint8_t vibrationHitsInWindow();   // hits counted in the current window (for debug and tuning)
bool vibrationSensorOk();          // false if the sensor did not answer at boot (no vibration alarm then)

#endif