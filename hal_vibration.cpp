#include "hal_vibration.h"
#include "config.h"
#include <Wire.h>
#include <util/atomic.h>

// Motion sensor MPU6050 / MPU6500 (I2C) instead of the vibration switch.
//
// The sensor has a "wake on motion" interrupt. Its INT pin goes HIGH when the
// acceleration changes by more than MPU_MOTION_THRESH (4mg per unit) and STAYS
// high (latched) until INT_STATUS is read. So:
//   - the ISR on INT0 (D2, RISING) only counts edges and saves the time (as before),
//   - the loop reads INT_STATUS over I2C to release the latch (never inside the ISR,
//     because I2C is slow and needs interrupts),
//   - the debounce / hits-in-window logic is the same as for the switch.

// ---------- Shared with the ISR (volatile, read only inside ATOMIC_BLOCK) ----------
static volatile uint16_t isrEdgeCount = 0;      // 2 bytes: not atomic on AVR
static volatile unsigned long isrLastEdgeMs = 0; // 4 bytes: not atomic on AVR

// ---------- Loop-only state ----------
static uint16_t lastSeenEdgeCount = 0;
static unsigned long lastHitMs = 0;
static unsigned long windowStartMs = 0;
static uint8_t hitsInWindow = 0;
static bool alarmPending = false;
static bool sensorOk = false;

// MPU register addresses
static const uint8_t REG_THRESH     = 0x1F;   // motion threshold (4mg per unit)
static const uint8_t REG_ACCEL_CFG2 = 0x1D;
static const uint8_t REG_INT_CFG    = 0x37;
static const uint8_t REG_INT_ENABLE = 0x38;
static const uint8_t REG_INT_STATUS = 0x3A;   // reading it releases the latched INT pin
static const uint8_t REG_MOT_CTRL   = 0x69;
static const uint8_t REG_PWR_MGMT1  = 0x6B;
static const uint8_t REG_PWR_MGMT2  = 0x6C;
static const uint8_t REG_WHO_AM_I   = 0x75;

static void vibrationIsr() {
  // Keep it short: no Serial, no I2C, no loops
  isrEdgeCount++;
  isrLastEdgeMs = millis();
}

static bool mpuWrite(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(MPU_I2C_ADDR);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

// Returns the register value, or -1 if the sensor did not answer
static int mpuRead(uint8_t reg) {
  Wire.beginTransmission(MPU_I2C_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return -1;
  }
  if (Wire.requestFrom((uint8_t)MPU_I2C_ADDR, (uint8_t)1) != 1) {
    return -1;
  }
  return Wire.read();
}

void vibrationInit() {
  pinMode(PIN_VIBRATION, INPUT);   // the sensor drives the pin (push-pull, active high)
  Wire.begin();                    // already started by the LCD; calling it again is harmless

  int id = mpuRead(REG_WHO_AM_I);  // 0x68 = MPU6050, 0x70 = MPU6500 (both work here)
  sensorOk = (id > 0 && id != 0xFF);
  if (!sensorOk) {
    return;                        // no sensor: no vibration alarm, reported in STATUS
  }

  // The same settings as in the tested sketch. The delays are fine here:
  // setup() runs before the watchdog starts.
  mpuWrite(REG_PWR_MGMT1, 0x80);   // reset
  delay(100);
  mpuWrite(REG_PWR_MGMT1, 0x00);   // wake up
  delay(50);
  mpuWrite(REG_PWR_MGMT2, 0x00);   // all axes on
  mpuWrite(REG_ACCEL_CFG2, 0x09);  // accelerometer filter 184Hz
  mpuWrite(REG_INT_CFG, 0x20);     // INT pin: active high, latched
  mpuWrite(REG_INT_ENABLE, 0x40);  // wake-on-motion interrupt
  mpuWrite(REG_MOT_CTRL, 0xC0);    // motion detect, compare with the previous sample
  mpuWrite(REG_THRESH, MPU_MOTION_THRESH);
  mpuRead(REG_INT_STATUS);         // release the latch if it was set

  EIFR = (1 << INTF0);             // clear a pending INT0 flag left from power-up
  attachInterrupt(digitalPinToInterrupt(PIN_VIBRATION), vibrationIsr, RISING);
}

void vibrationUpdate() {
  if (!sensorOk) {
    return;
  }

  // INT is latched: while it is HIGH no new rising edge can come.
  // Read INT_STATUS (one short I2C read) to release it for the next motion.
  if (digitalRead(PIN_VIBRATION) == HIGH) {
    mpuRead(REG_INT_STATUS);
  }

  uint16_t edges;
  unsigned long edgeMs;

  // Copy the shared variables with interrupts off, so the ISR cannot
  // change them half way through a multi-byte read.
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    edges = isrEdgeCount;
    edgeMs = isrLastEdgeMs;
  }

  unsigned long now = millis();

  // Window expired: start counting again
  if (hitsInWindow > 0 && (now - windowStartMs) > VIB_WINDOW_MS) {
    hitsInWindow = 0;
  }

  if (edges == lastSeenEdgeCount) {
    return;   // no new edges
  }
  lastSeenEdgeCount = edges;

  // Debounce: at most one hit per VIB_DEBOUNCE_MS (subtraction is overflow safe)
  if ((edgeMs - lastHitMs) < VIB_DEBOUNCE_MS) {
    return;
  }
  lastHitMs = edgeMs;

  if (hitsInWindow == 0) {
    windowStartMs = edgeMs;
  }
  hitsInWindow++;

  if (hitsInWindow >= VIB_HITS_TO_ALARM) {
    alarmPending = true;
    hitsInWindow = 0;
  }
}

bool vibrationAlarmTriggered() {
  if (alarmPending) {
    alarmPending = false;   // report each alarm once
    return true;
  }
  return false;
}

uint8_t vibrationHitsInWindow() {
  return hitsInWindow;
}

bool vibrationSensorOk() {
  return sensorOk;
}