// hal_lock.h - servo lock (non-blocking)
#ifndef HAL_LOCK_H
#define HAL_LOCK_H

#include <Arduino.h>

void lockInit();        // moves to the locked position
void lockOpen();        // starts moving to SERVO_ANGLE_OPEN, returns at once
void lockClose();       // starts moving to SERVO_ANGLE_LOCKED, returns at once
bool lockIsMoving();    // true until SERVO_MOVE_MS passed since the last command
bool lockIsOpen();      // last commanded position
void lockUpdate();      // call every loop: detaches the servo when the move is done

#endif
