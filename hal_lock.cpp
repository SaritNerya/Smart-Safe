#include "hal_lock.h"
#include "config.h"
#include "sys_status.h"
#include <Servo.h>

// Stage 3: SG90 servo on D9 (Servo library, Timer1).
// lockOpen() / lockClose() only send the new angle and save the time.
// lockUpdate() waits SERVO_MOVE_MS without blocking and then detaches the
// servo: no more pulses, so the motor stops drawing current and jittering.
// Stage 6: "open" and "moving" are bits in sysFlags (FLAG_LOCK_OPEN, FLAG_SERVO_MOVING).

static Servo servo;
static unsigned long moveStartMs = 0;

static void startMove(uint8_t angle) {
  servo.write(angle);          // set the pulse width first, so attach does not jump to 90
  if (!servo.attached()) {
    servo.attach(PIN_SERVO);
  }
  servo.write(angle);
  moveStartMs = millis();
  flagSet(FLAG_SERVO_MOVING);
}

void lockInit() {
  flagClear(FLAG_LOCK_OPEN);
  startMove(SERVO_ANGLE_LOCKED);   // safe state at power-up: locked
}

void lockOpen() {
  flagSet(FLAG_LOCK_OPEN);
  startMove(SERVO_ANGLE_OPEN);
}

void lockClose() {
  flagClear(FLAG_LOCK_OPEN);
  startMove(SERVO_ANGLE_LOCKED);
}

bool lockIsMoving() {
  return flagIsSet(FLAG_SERVO_MOVING);
}

bool lockIsOpen() {
  return flagIsSet(FLAG_LOCK_OPEN);
}

void lockUpdate() {
  if (flagIsSet(FLAG_SERVO_MOVING) && (millis() - moveStartMs >= SERVO_MOVE_MS)) {
    servo.detach();   // move finished: stop the PWM signal (saves power)
    flagClear(FLAG_SERVO_MOVING);
  }
}
