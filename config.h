// config.h - all pins, timings and constants in one place
#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// ---------- Build mode ----------
// 1 = Wokwi simulation (buzzer via tone(), pushbutton instead of vibration switch)
// 0 = real hardware (active buzzer, MPU6050 motion sensor)
#define SIM_BUZZER_TONE   0

// ---------- UART ----------
#define UART_BAUD         9600UL
#define CMD_MAX           16      // max UART command length (chars)

// ---------- Pins ----------
// D0, D1 reserved for UART (USB)
#define PIN_VIBRATION     2       // INT0, connected to the INT pin of the MPU6050 (active high)
// D3 free (INT1 reserved for extensions)
#define PIN_KEY_ROW1      4
#define PIN_KEY_ROW2      5
#define PIN_KEY_ROW3      6
#define PIN_KEY_ROW4      7
#define PIN_SERVO         9       // Timer1 (Servo lib disables PWM on D9/D10)
#define PIN_BUZZER        12      // PB4
#define PIN_STATUS_LED    13      // built-in LED
#define PIN_KEY_COL1      A0
#define PIN_KEY_COL2      A1
#define PIN_KEY_COL3      A2
#define PIN_KEY_COL4      A3
// A4 = SDA, A5 = SCL (I2C: LCD and MPU6050 share the same two wires)

// ---------- LCD ----------
#define LCD_I2C_ADDR      0x27    // some modules use 0x3F
#define LCD_COLS          16
#define LCD_ROWS          2
#define LCD_CHARS_PER_LOOP 4      // max chars sent per loop (~1.2ms each), keeps loop < 20ms
#define I2C_TIMEOUT_US     3000UL  // Wire timeout: a stuck I2C bus cannot freeze loop()
#define LCD_INIT_STEP_MS   10UL    // gap between LCD re-init commands (non-blocking recovery)
#define LCD_FAULT_SIM_MS   5000UL  // how long the UART FAULT command "disconnects" the LCD

// ---------- Safe code ----------
#define CODE_LEN          4
#define SECRET_CODE       "1234"  // default code: used when the EEPROM is empty or damaged
#define MAX_WRONG_TRIES   3
#define CODE_EE_ADDR      0       // EEPROM address of the saved code (7 bytes, code_store.h)
#define CODE_CHANGE_TIMEOUT_MS 20000UL   // code change cancelled after 20s without a key

// ---------- Servo ----------
#define SERVO_ANGLE_LOCKED  0
#define SERVO_ANGLE_OPEN    90
#define SERVO_MOVE_MS       800UL

// ---------- Buzzer ----------
#define BUZZER_FREQ_HZ      2000  // used only when SIM_BUZZER_TONE == 1
#define BUZZER_ON_MS        200UL   // alarm pattern: on time
#define BUZZER_OFF_MS       200UL   // alarm pattern: off time
#define BUZZER_SHORT_MS     100UL   // short beep (key press feedback)
#define BUZZER_LONG_MS      600UL   // long beep (wrong code, lock / unlock)

// ---------- Timing ----------
#define KEYPAD_SCAN_MS      10UL
#define KEY_DEBOUNCE_MS     30UL
#define KEY_SETTLE_US       5       // wait after driving a keypad row LOW, before reading columns
#define LCD_MIN_UPDATE_MS   200UL   // max 5 updates per second
#define UART_REPORT_MS      1000UL
#define LCD_CHECK_MS        1000UL  // I2C check of the LCD (fault detection and recovery)
#define LED_BLINK_MS        250UL   // D13 blink period while the LCD is missing
#define MSG_SHOW_MS         1500UL  // how long "Wrong (n/3)" stays on the LCD

// ---------- Motion sensor MPU6050 ----------
#define MPU_I2C_ADDR        0x68    // 0x69 if the AD0 pin is HIGH
#define MPU_MOTION_THRESH   120     // motion threshold, 4mg per unit (100 = 400mg), tuned on the sensor

// ---------- Vibration threshold (tuned in stages 2 and 7) ----------
#define VIB_DEBOUNCE_MS     50UL
#define VIB_HITS_TO_ALARM   3
#define VIB_WINDOW_MS       1000UL

#endif