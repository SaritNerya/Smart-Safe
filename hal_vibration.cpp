#include "hal_vibration.h"
#include "config.h"
#include <util/atomic.h>

// Stage 2: ISR on INT0 (D2) + atomic read + threshold of hits in a time window.
//
// The switch (and the Wokwi pushbutton) bounces, so one shake can fire the ISR
// many times. The ISR only counts edges and saves the time. The loop turns
// edges into at most one "hit" per VIB_DEBOUNCE_MS, and the alarm fires after
// VIB_HITS_TO_ALARM hits inside VIB_WINDOW_MS.

// ---------- Shared with the ISR (volatile, read only inside ATOMIC_BLOCK) ----------
static volatile uint16_t isrEdgeCount = 0;      // 2 bytes: not atomic on AVR
static volatile unsigned long isrLastEdgeMs = 0; // 4 bytes: not atomic on AVR

// ---------- Loop-only state ----------
static uint16_t lastSeenEdgeCount = 0;
static unsigned long lastHitMs = 0;
static unsigned long windowStartMs = 0;
static uint8_t hitsInWindow = 0;
static bool alarmPending = false;

static void vibrationIsr() {
  // Keep it short: no Serial, no millis() arithmetic, no loops
  isrEdgeCount++;
  isrLastEdgeMs = millis();
}

void vibrationInit() {
  pinMode(PIN_VIBRATION, INPUT_PULLUP);
  EIFR = (1 << INTF0);   // clear a pending INT0 flag left from power-up
  attachInterrupt(digitalPinToInterrupt(PIN_VIBRATION), vibrationIsr, FALLING);
}

void vibrationUpdate() {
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
