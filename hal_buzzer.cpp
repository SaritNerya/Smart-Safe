#include "hal_buzzer.h"
#include "config.h"
#include "sys_status.h"

// Stage 3: non-blocking buzzer.
// SIM_BUZZER_TONE 1 (Wokwi): the Wokwi buzzer needs a frequency -> tone() (Timer2).
// SIM_BUZZER_TONE 0 (kit): active buzzer, a plain HIGH/LOW on the pin is enough.
// digitalWrite(PIN_BUZZER, HIGH) is the same as PORTB |= (1 << PB4).

enum BuzzerMode {
  BUZZ_OFF,
  BUZZ_BEEP,    // one beep until beepEndMs
  BUZZ_ALARM    // on/off pattern
};

static BuzzerMode mode = BUZZ_OFF;
static bool outputOn = false;
static unsigned long stepStartMs = 0;    // when the current on/off step started
static unsigned long beepDurationMs = 0;

static void soundOn() {
#if SIM_BUZZER_TONE
  tone(PIN_BUZZER, BUZZER_FREQ_HZ);
#else
  digitalWrite(PIN_BUZZER, HIGH);
#endif
  outputOn = true;
}

static void soundOff() {
#if SIM_BUZZER_TONE
  noTone(PIN_BUZZER);
#endif
  digitalWrite(PIN_BUZZER, LOW);
  outputOn = false;
}

void buzzerInit() {
  pinMode(PIN_BUZZER, OUTPUT);
  soundOff();
  mode = BUZZ_OFF;
  flagClear(FLAG_ALARM_ON);
}

void buzzerBeep(unsigned long durationMs) {
  if (mode == BUZZ_ALARM) {
    return;   // the alarm has priority over feedback beeps
  }
  beepDurationMs = durationMs;
  stepStartMs = millis();
  mode = BUZZ_BEEP;
  soundOn();
}

void buzzerStartAlarm() {
  if (mode == BUZZ_ALARM) {
    return;   // already running, keep the pattern going
  }
  mode = BUZZ_ALARM;
  flagSet(FLAG_ALARM_ON);
  stepStartMs = millis();
  soundOn();   // start at once (target: buzzer within 50ms of the alarm)
}

void buzzerStop() {
  mode = BUZZ_OFF;
  flagClear(FLAG_ALARM_ON);
  soundOff();
}

bool buzzerIsAlarmOn() {
  return mode == BUZZ_ALARM;
}

void buzzerUpdate() {
  unsigned long elapsed = millis() - stepStartMs;   // overflow safe

  switch (mode) {
    case BUZZ_OFF:
      break;

    case BUZZ_BEEP:
      if (elapsed >= beepDurationMs) {
        buzzerStop();
      }
      break;

    case BUZZ_ALARM:
      if (outputOn && elapsed >= BUZZER_ON_MS) {
        soundOff();
        stepStartMs = millis();
      } else if (!outputOn && elapsed >= BUZZER_OFF_MS) {
        soundOn();
        stepStartMs = millis();
      }
      break;
  }
}
