# Smart Safe (Embedded course final project)

Team: Tov and Sarit. Board: Freenove FNK0017 (Arduino UNO R3 compatible).
Development: Wokwi simulation first (stages 1-6), then the real kit (stage 7).

## Purpose
A small smart safe model with a body built from recycled cardboard. A 4-digit code typed on a keypad opens the lock (servo latch, the lid opens upward). Three wrong codes in a row, or moving / shaking the safe while it is locked (MPU6050 motion sensor inside the box), start an alarm (buzzer). An LCD shows the state, and UART reports the state and accepts control commands. Three states: LOCKED, UNLOCKED, ALERT.

## Components
Freenove FNK0017 kit:
- Control board (Arduino UNO R3 compatible)
- LCD1602 with I2C backpack
- 4x4 membrane keypad
- SG90 servo (lock)
- Active buzzer, NPN transistor S8050 and a 1k resistor
- MPU6050 accelerometer module (motion sensor, I2C + INT pin), mounted inside the cardboard box
- Breadboard (Project Board) and jumper wires

## Libraries and tools
- LiquidCrystal I2C (Frank de Brabander)
- No library for the MPU6050: its registers are written directly over Wire (hal_vibration.cpp)
- Servo, Wire (Arduino core)
- avr-libc: avr/eeprom.h, avr/wdt.h, util/atomic.h
- Arduino IDE with the Arduino AVR Boards core (board: Arduino Uno)

## Build, upload, run
1. Put all files in a folder named `smart_safe` (the .ino name must match the folder name).
2. In `config.h` set `SIM_BUZZER_TONE` to 0 (active buzzer) and check `LCD_I2C_ADDR` (0x27 or 0x3F).
3. In Arduino IDE choose Board: Arduino Uno and the COM port, then Upload.
4. Open Serial Monitor: 9600 baud, line ending Newline.
5. Default code: 1234 then #. A locks, B changes the code (only when unlocked).
6. UART commands: STATUS, LOCK, RESET, SETCODE nnnn, FAULT, TIMES, REBOOT, HANG.

## Files
| File | Role |
|---|---|
| smart_safe.ino | setup() and loop(), calls modules only |
| config.h | pins, timings, code, buffer sizes |
| safe_fsm.* | state machine LOCKED / UNLOCKED / ALERT (no hardware access) |
| hal_keypad.* | 4x4 keypad (own matrix scan, no library) |
| hal_vibration.* | MPU6050 motion sensor: I2C setup + its INT pin on INT0 (pushbutton in Wokwi up to stage 6) |
| hal_lock.* | SG90 servo lock |
| hal_buzzer.* | active buzzer (driven through an NPN transistor on the kit) |
| hal_display.* | LCD1602 over I2C |
| uart_cmd.* | UART commands and status report |
| sys_status.* | status flag byte (bit masks) and freeRam() |
| code_store.* | the secret code in RAM + EEPROM (magic + checksum), background write (bonus 1) |
| watchdog.* | watchdog timer (2s), reset cause from MCUSR + RAM note, REBOOT / HANG (bonus 3) |
| diagram.json, libraries.txt | Wokwi simulation |

## Pin map
D2 MPU6050 INT (INT0) | D4-D7 keypad rows R1-R4 | A0-A3 keypad columns C1-C4 | D9 servo | D12 buzzer | D13 status LED (blinks when the LCD is missing) | A4/A5 I2C SDA/SCL, shared by the LCD (0x27) and the MPU6050 (0x68)

The keypad ribbon has printed pin numbers 1-8: 1 = R1 ... 4 = R4, 5 = C1 ... 8 = C4.

## Log
### Stage 1 - skeleton in Wokwi
- All parts wired in Wokwi, module files are empty stubs, watchdog 2s, boot message on UART and "Hello" on LCD.
- AI use: the skeleton and diagram.json were drafted with an AI assistant and checked by running the simulation.

### Stage 2 - inputs (keypad + vibration)
- hal_keypad: Keypad library, 30ms debounce, returns one key per press.
- hal_vibration: ISR on INT0 (FALLING) only counts edges and saves the time; vibrationUpdate() copies them inside ATOMIC_BLOCK and counts at most one hit per VIB_DEBOUNCE_MS; VIBRATION after VIB_HITS_TO_ALARM hits within VIB_WINDOW_MS.
- Test: keys print "KEY x" on Serial; red button presses print "hit n/3" and then "VIBRATION".
- Initial values from simulation: VIB_DEBOUNCE_MS 50, VIB_HITS_TO_ALARM 3, VIB_WINDOW_MS 1000 (tuned on the real switch in stage 7, final values in the stage 7 section).

### Stage 3 - outputs (servo + buzzer)
- hal_lock: Servo library on D9. lockOpen()/lockClose() only send the angle and save the time; lockUpdate() detaches the servo after SERVO_MOVE_MS (800ms) without blocking (saves power, stops jitter). Power-up position is LOCKED.
- hal_buzzer: buzzerBeep(ms) for short/long beeps, buzzerStartAlarm() for a 200/200ms on/off pattern, buzzerStop(). All timing by millis() in buzzerUpdate(). Wokwi uses tone() (SIM_BUZZER_TONE 1), the kit's active buzzer uses HIGH/LOW (SIM_BUZZER_TONE 0).
- Test (temporary stage3OutputTest in loop): keypad or Serial Monitor keys B open, A close, C alarm, D stop, * short beep, # long beep. Vibration starts the alarm. LCD shows the last action.

### Stage 4 - state machine
- safe_fsm: enum + switch for LOCKED / UNLOCKED / ALERT, entry actions in one function (enterState). Calls HAL functions only.
- Keys: 0-9 code digit, # confirm, * delete last digit, A lock (in UNLOCKED). Code buffer char[CODE_LEN+1], extra digits ignored.
- LOCKED: correct code -> UNLOCKED. Wrong code shows "Wrong (n/3)" for MSG_SHOW_MS; 3 in a row or vibration -> ALERT.
- UNLOCKED: A or UART LOCK -> LOCKED. Vibration ignored.
- ALERT: correct code -> silence + UNLOCKED; UART RESET -> silence, stays LOCKED. Vibrations only counted.
- LCD redrawn only when content changes, at most every LCD_MIN_UPDATE_MS.
- uart_cmd (minimal, full in stage 5): bounded line buffer, LOCK / RESET -> OK or ERR STATE, other -> ERR CMD, too long -> ERR LEN, "STATE=..." on every change.
- Removed the temporary stage3OutputTest.
- AI use: FSM and UART code drafted with an AI assistant; the logic was checked with a PC test of all transitions (HAL stubbed) and then in Wokwi.

### Stage 5 - UART
- uart_cmd: full protocol from plan section 7 (9600 baud, one command per line):
  - STATUS -> `STATE=LOCKED TRIES=1 VIB=3 LCD=OK LOOPMAX=4.2ms`
  - LOCK -> OK / ERR STATE (only in UNLOCKED), RESET -> OK / ERR STATE (only in ALERT)
  - FAULT -> OK, then `ERR LCD` (LCD fault injected for testing)
  - anything else -> ERR CMD, line longer than CMD_MAX (16) -> ERR LEN
- Input handling: bounded buffer char[CMD_MAX+1], never overflows; case ignored; spaces/tabs around the command ignored; other control and non-ASCII bytes dropped; empty lines ignored; works with LF, CR or CRLF.
- Reports: the status line every UART_REPORT_MS (1s, millis(), rollover safe) and at once on every state change; `ERR LCD` / `LCD OK` when the LCD flag changes.
- LOOPMAX: loop() measures its own time with micros() and keeps the maximum since boot (target < 20ms). Printed in ms with one decimal without float.
- hal_display: LCD fault flag (displayIsOk, displayInjectFault). While the flag is down no I2C writes are made. Stage 6 adds the real I2C check every second, recovery and the D13 LED.
- No UART command opens the safe (security).
- AI use: protocol code drafted with an AI assistant; checked with a PC test (22 cases: every command, wrong state, unknown command, 16/17 char lines, split lines, CR/LF, periodic report, millis() rollover) and then in Wokwi.
- Design decision (for the report and the presentation): status report every 1s (UART_REPORT_MS), not 5s.
  - Matches the timing table in the plan (section 5): once a second and on every state change.
  - Works as a heartbeat: if the board hangs, it is seen within 1s.
  - Cost is negligible: a ~50 char line takes ~50ms at 9600 baud and is sent in the background (println only queues it).
  - Power (lesson 7.12): an UNO board draws ~50mA even when idle, mostly the ON LED, USB chip, regulator, plus LCD backlight and servo; UART adds almost nothing. The safe is powered over USB anyway.
  - Deep sleep (Power-down) does not fit: keypad scan every 10ms, buzzer within 50ms of a vibration, and buzzer/servo timing need millis(), which Power-down stops. Idle sleep mode is a possible extension.
- Finding in Wokwi: first run showed LOOPMAX=31.6ms (target < 20ms). Cause: every LCD character costs ~1.2ms (LiquidCrystal_I2C sends 6 I2C transfers per character in 4-bit mode at 100kHz), so a full clear + redraw blocked loop() for ~30ms.
- Fix: hal_display keeps two RAM copies of the screen (wanted / shown). The show functions only fill the RAM copy; displayUpdate() (every loop) sends only characters that changed, at most LCD_CHARS_PER_LOOP (4) per loop, no lcd.clear(). A key press now sends 1 character instead of ~20. displayFlush() draws everything at once and is used only in setup(). Checked with a PC test (mock LCD). Result in Wokwi: LOOPMAX 31.6ms -> 11.4ms (max during a full run: keys, open/lock, ALERT by vibration and by 3 wrong codes, RESET, FAULT). Stage 5 done.

### Stage 6 - robustness and resources
- hal_keypad: own 4x4 scan instead of the Keypad library (same interface, keypadGetKey()). Every KEYPAD_SCAN_MS (10ms) one row at a time is driven LOW, the other rows float (INPUT, so two pressed keys never short HIGH to LOW), columns are INPUT_PULLUP; a LOW column = pressed key. The 16 keys are bits of one uint16_t (bit row*4+col). Debounce: a reading is accepted after it stayed the same for KEY_DEBOUNCE_MS (30ms); new presses = stable & ~previous, each returned once. Key map in flash (PROGMEM). Keypad removed from libraries.txt.
- Wokwi finding: with the first version (every 10ms all 4 rows switched OUTPUT/INPUT = ~800 pin changes per second) the simulation ran slower than real time, so beeps sounded longer and keys felt slow. Fix: between scans all rows stay output LOW, and each scan first reads only the 4 columns; the row-by-row scan runs only when a column is LOW (a key is down). Idle = no pin changes at all, also less CPU work on the real board.
- A/B test in Wokwi (2026-12-09): with the Keypad library the beeps were just as long, so the keypad scan is not the cause. Likely cause: tone() in the simulation (Timer2 interrupt toggles the buzzer pin ~4000 times per second, which slows the simulator during a beep). The kit's active buzzer (SIM_BUZZER_TONE 0) has no tone(). Kept the own scan; to be re-checked on the hardware in stage 7.
- LCD fault (plan section 6), in hal_display:
  - Detect: every LCD_CHECK_MS (1s) Wire.beginTransmission(LCD address) + endTransmission() == 0. Wire.setWireTimeout(3ms) so a stuck bus returns an error instead of freezing loop().
  - React: FLAG_LCD_OK down, no I2C writes, `ERR LCD` on UART, D13 blinks every 250ms. Keys, vibration, alarm and UART keep working; the safe stays in its state.
  - Recover: lcd.init() blocks ~1.1s (delay(1000) inside the library), so the HD44780 init commands (0x33, 0x32, 0x28, 0x0C, 0x01, 0x06) are sent one per loop, 10ms apart, then the current screen is redrawn from the RAM copy and `LCD OK` is sent.
  - Simulation: UART FAULT makes the LCD count as missing for LCD_FAULT_SIM_MS (5s), then the real check runs and the recovery happens. On the kit: pull the SDA wire.
- Bit flags: sys_status.h has one status byte sysFlags with masks FLAG_LCD_OK, FLAG_LCD_FAULT_SIM, FLAG_LCD_REINIT, FLAG_SERVO_MOVING, FLAG_LOCK_OPEN, FLAG_ALARM_ON (set |=, clear &= ~, test &). hal_lock and hal_display keep their state only in these bits. Same idea as the hardware: digitalWrite(12, HIGH) is PORTB |= (1 << PB4).
- freeRam(): gap between the heap end and the stack top. STATUS now ends with `RAM=<free bytes> FLAGS=0x..`.
- F() everywhere: the remaining RAM strings ("Code: " and the secret code) moved to flash (strcpy_P / strcmp_P). The .data section now holds no text of ours. No String, no malloc, no float. All time variables are unsigned long, all intervals use now - last >= INTERVAL (rollover safe).
- Build (avr-gcc 7.3, same flags as the IDE): stage 5 Flash 12766 / RAM 815 bytes; stage 6 Flash 13108 / RAM 698 bytes (the Keypad object and RAM strings are gone). The Arduino IDE / Wokwi numbers may differ by a few bytes.
- AI use: code drafted with an AI assistant; checked by an avr-gcc build and a PC test with a simulated key matrix and LCD (every key once, 40ms press-to-key latency, contact bounce gives one key, 15ms glitch gives none, two keys together, millis() rollover, FAULT -> recovery after 5s, real disconnect detected within 1s, re-init command order, screen redrawn, stuck bus timeout), then in Wokwi.
- TIMES command (UART): max time of every module since boot (VIB FSM DISP LOCK BUZZ UART, in ms), measured in loop() with micros() around each call. Added to find a one-time LOOPMAX of 75.1ms seen in a Wokwi run that still had old hal_lock / hal_buzzer files; after copying all stage 6 files it did not come back.
- Wokwi result (2026-12-09): all keys work with the own scan; FAULT -> ERR LCD -> LCD OK after ~5s in LOCKED and ALERT, the safe kept its state; LOOPMAX 17.0ms (< 20ms; the status line is now longer than the 64-byte Serial buffer, so printing it waits a few ms); RAM=1292 between reports and 1267 on state-change reports (a deeper call path), unchanged over the whole run -> no leak; FLAGS follow the hardware: 0x09 servo moving while locking, 0x19 / 0x11 open, 0x21 alarm. Stage 6 done.
- TIMES in Wokwi (max per module): VIB 0.0, FSM 0.4, DISP 11.3, LOCK 0.0, BUZZ 0.0, UART 10.6 ms. DISP = up to 4 LCD characters + cursor moves over I2C (~1.2ms per transfer). UART = the ~68-char status line does not fit the 64-byte TX buffer, so println waits for the rest. Both rarely happen in the same loop, so LOOPMAX is 17.0ms (< 20ms). If more margin is needed: LCD_CHARS_PER_LOOP 2, or a shorter status line.

### Bonus 1 - change the secret code, saved in EEPROM
- Backup of the stage 6 code before this change: code/smart_safe_stage6_backup/.
- Keypad (only in UNLOCKED, i.e. after the current code was entered): B -> LCD "New code, #" -> 4 digits + # -> "Repeat code, #" -> the same 4 digits + # -> "Code saved". Different second entry -> "No match-not set" (old code kept). # with less than 4 digits -> "Need 4 digits". * deletes a digit, C cancels, A cancels and locks, 20s without a key cancels (CODE_CHANGE_TIMEOUT_MS). The UNLOCKED screen now shows "A:lock B:code".
- UART: `SETCODE 4321` -> OK / ERR STATE (not UNLOCKED) / ERR CODE (not exactly 4 digits), then `EEPROM SAVED` when the write is done. The code is never printed back. `REBOOT` -> OK and a watchdog reset (ERR STATE in ALERT, so a reboot cannot silence the alarm; ERR BUSY while the EEPROM is being written).
- EEPROM layout from address 0 (CODE_EE_ADDR): 2 bytes magic 0x5A 0xFE, 4 digit characters, 1 checksum byte (sum of the digits, inverted). At boot codeStoreInit() reads the 7 bytes; empty EEPROM (all 0xFF on a new chip), wrong magic, a non-digit or a bad checksum -> default code 1234 (SECRET_CODE). The boot message says `CODE=EEPROM` or `CODE=DEFAULT`.
- Timing: one EEPROM byte write takes ~3.4ms, so writing 7 bytes in one go would take ~24ms and break the 20ms loop budget. codeStoreSave() changes the RAM copy at once (the new code works immediately) and codeStoreUpdate() (every loop) writes one byte only when eeprom_is_ready(), so no loop ever waits for the EEPROM. The whole save takes ~7 loops.
- Safety: the checksum byte is written last, so a power cut in the middle of a save gives a checksum mismatch -> default 1234, never half of a code. eeprom_update_byte() writes only bytes that changed (EEPROM is rated ~100,000 writes per cell).
- Watchdog fix found on the way: after a watchdog reset the WDRF flag keeps the watchdog on, and wdt_disable() does nothing until MCUSR is cleared. setup() now does `MCUSR = 0` before wdt_disable() (without it, REBOOT would cause a reset loop on a board without a bootloader, such as Wokwi). Boot prints `Reset by watchdog` after such a reset.
- TIMES has a new column CODE (background EEPROM write).
- Build (avr-gcc 7.3, this cloud's core version): stage 6 Flash 13940 / RAM 722 -> bonus 1 Flash 15508 / RAM 754 bytes (+32 bytes RAM: the code in RAM, the 7-byte write buffer, the code change state). Numbers in the Arduino IDE / Wokwi may differ a little.
- AI use: code drafted with an AI assistant; checked by an avr-gcc build and a PC test (code change by keypad: short code, mismatch, success, C, timeout, A; SETCODE in every state and with bad input; one byte per loop and nothing while the EEPROM is busy; reboot keeps the code; same code again writes nothing; corrupted magic / digit / checksum -> 1234; power cut before the checksum -> 1234; new code also stops ALERT), then in Wokwi.
- Wokwi result (2026-12-09): code changed with the keypad -> `EEPROM SAVED`, old code fails, new code opens (also from ALERT); REBOOT -> `Reset by watchdog` + `CODE=EEPROM`, the new code still works; SETCODE gives ERR STATE in LOCKED, OK + `EEPROM SAVED` in UNLOCKED, ERR CODE for a bad code. LOOPMAX 17.0ms (same as stage 6), TIMES CODE=0.0ms (the EEPROM write never blocks), RAM=1258 free (stage 6: 1292, -34 bytes as expected) and stable. Bonus 1 done.

### Bonus 3 - watchdog timer and reset cause
- Backup of the bonus 1 code before this change: code/smart_safe_bonus1_backup/.
- Watchdog (as in the 7.12 lesson): `watchdogStart()` = `wdt_enable(WDTO_2S)` as the last line of setup() (after the ~1.1s LCD init), `wdt_reset()` only at the top of loop(), not in an ISR or a waiting loop. 2s is >100 times the longest loop (LOOPMAX ~17-18ms), so a normal run never resets. Nothing in loop() waits (Wire timeout, non-blocking LCD and EEPROM), so one wdt_reset() is enough.
- Mode: interrupt + reset (WDIE set after wdt_enable). After 2s without wdt_reset() the WDT interrupt runs first: it writes a note "loop stuck" into RAM and resets in ~16ms. If interrupts are off while stuck, the datasheet says the next timeout resets anyway (after ~4s), just without the note.
- Reset cause: `watchdogEarly()` runs in section .init3, before main() and before Arduino init() (the avr-libc way): it copies MCUSR, clears it (needed: while WDRF is set the watchdog cannot be turned off) and turns the watchdog off. setup() then prints e.g. `Reset by: WATCHDOG (loop stuck) MCUSR=0x08`. Causes: POWER (PORF, bit 0), EXTERNAL (EXTRF, bit 1, RESET button / upload), BROWNOUT (BORF, bit 2), WATCHDOG (WDRF, bit 3).
- Real UNO: its bootloader (optiboot 4.4, checked in the Arduino core source) clears MCUSR before our program starts, so we get MCUSR=0x00. That is why we also keep a note in .noinit RAM (not cleared at start, kept through a reset, random after power-off): a 16-bit magic says "RAM was kept" and a byte says REBOOT / loop stuck. With MCUSR=0x00: magic OK -> EXTERNAL (guess), else POWER (guess). Brownout cannot be told apart on the real board.
- UART: `HANG` -> OK, then `while (true) {}` like in the lesson: the 2s watchdog restarts the board -> `Reset by: WATCHDOG (loop stuck)`. `REBOOT` (bonus 1) is a planned restart in ~16ms -> `Reset by: WATCHDOG (REBOOT command)`. Both: ERR STATE in ALERT, ERR BUSY while the EEPROM is written. After any reset the safe starts in LOCKED (safe state).
- Build (avr-gcc 7.3, same script for both): bonus 1 Flash 15348 / RAM 754 -> bonus 3 Flash 15776 / RAM 767 bytes (+13: 4 .noinit bytes, cause, flags). Numbers in the Arduino IDE / Wokwi may differ a little.
- AI use: code drafted with an AI assistant; checked by an avr-gcc build, the disassembly (watchdogEarly sits in .init3 before the RAM clear), and simavr (an AVR simulator): power-on -> `POWER MCUSR=0x01`; 3s with wdt_reset() -> no reset; REBOOT -> `WATCHDOG (REBOOT command) MCUSR=0x08`; HANG -> reset after 2s, `WATCHDOG (loop stuck) MCUSR=0x08`; full program runs without a reset. (simavr does not do the "interrupts off -> reset on the 2nd timeout" rule, so that case is checked only from the datasheet.)
- Wokwi result (2026-12-09): power-on -> `Reset by: POWER (guess) MCUSR=0x00` (Wokwi leaves MCUSR at 0 at power-on, so the RAM fallback decided); HANG -> OK, ~2s freeze, `Reset by: WATCHDOG (loop stuck) MCUSR=0x08`; REBOOT -> `Reset by: WATCHDOG (REBOOT command) MCUSR=0x08` (Wokwi keeps RAM through a reset, so the note works); in ALERT both HANG and REBOOT -> ERR STATE, no reset, alarm went on, correct code -> UNLOCKED. LOOPMAX 17.0ms, RAM=1245 free and stable. Bonus 3 done.

### Stage 7 - real hardware (2026-12-13)
- Built on the kit breadboard (Project Board). 5V and GND of the control board feed the breadboard power rails; every part takes power from the rails.
- Wiring (printed pin numbers on the board):
  - LCD1602 I2C: SDA A4, SCL A5, VCC 5V, GND
  - Keypad ribbon (pins 1-8) in breadboard columns 1-8: R1-R4 to pins 4, 5, 6, 7 and C1-C4 to A0, A1, A2, A3
  - Servo SG90: signal pin 9, red to 5V, brown to GND (power from the breadboard 5V rail, fed by the control board)
  - Active buzzer: pin 12 through a 1k resistor to the base of NPN S8050; emitter to GND; collector to the buzzer minus leg; buzzer plus leg to 5V
  - MPU6050 module (inside the box): VCC 5V, GND, SDA A4, SCL A5 (same bus as the LCD), INT to pin 2 (INT0, RISING). AD0 not connected -> address 0x68
- Settings used: SIM_BUZZER_TONE 0, LCD_I2C_ADDR 0x27, MPU_I2C_ADDR 0x68, MPU_MOTION_THRESH 120 (x4mg = ~0.5g), VIB_DEBOUNCE_MS 50, VIB_HITS_TO_ALARM 3, VIB_WINDOW_MS 1000.
- Findings on the hardware:
  - Keypad: the ribbon must follow the printed numbers 1-8 (1 = R1, 8 = C4). A wrong order gave wrong keys (one key read as another) and a dead row.
  - Buzzer: the round body covers breadboard holes, so the wire goes to another hole of the same column; the two power rails on opposite sides of the breadboard are separate, so wires go to the rails that are connected to 5V and GND.
  - Vibration switch -> MPU6050: the kit's vibration switch (a small cylinder with two thin legs) did not give a reliable contact on the breadboard, so we replaced it with the kit's MPU6050 accelerometer. See "Sensor change" below.
  - Upload error "cannot open port COM3": check the USB cable (data cable), choose the port again in Tools > Port, close Serial Monitor.
  - The loop time and free RAM on the real board (from the STATUS line): LOOPMAX 22.8 ms, RAM 1263 bytes free, stable over the run; MPU=OK, LCD=OK.
  - LOOPMAX 22.8 ms is a little above the 20 ms we set for ourselves in the simulation (17.0 ms in Wokwi). The I2C bus now carries the LCD updates and the MPU INT_STATUS read in the same loop. It is still far below the 100 ms response target and the 2 s watchdog, and no key or alarm was missed. If more margin is needed: LCD_CHARS_PER_LOOP 2.
- Final build with the MPU6050 code (avr-gcc 7.3, same flags as the Arduino IDE): Flash 16242 bytes (50%), RAM 766 bytes (37%). The Arduino IDE may show a few bytes more or less.
- AI use: the wiring guide and the debugging of connection problems were done with an AI assistant, and checked on the board: keys and sensor read in Serial Monitor, buzzer heard, servo moved.

### Sensor change - vibration switch -> MPU6050 (stage 7)
- Why: the kit's vibration switch (a small metal cylinder with two thin legs) did not make reliable contact in the breadboard, so a shake was not always seen. We moved to the MPU6050 accelerometer module from the same kit, which measures motion on 3 axes.
- Wiring: the MPU6050 sits on the same I2C bus as the LCD (A4/A5), each with its own address (LCD 0x27, MPU 0x68), so no extra pins are needed. Its INT pin goes to D2, so the alarm still starts from a hardware interrupt (INT0), as the course asks.
- No library: hal_vibration.cpp writes the registers directly with Wire: reset + wake (PWR_MGMT_1), all axes on, accelerometer filter 184 Hz, INT pin active high + latched (INT_PIN_CFG 0x20), wake-on-motion interrupt (INT_ENABLE 0x40, MOT_DETECT_CTRL 0xC0), threshold MPU_MOTION_THRESH (4 mg per unit). WHO_AM_I is checked at boot (0x68 = MPU6050, 0x70 = MPU6500, both work).
- Flow: motion bigger than the threshold -> the MPU raises INT -> the ISR on INT0 (RISING) only counts the edge and saves the time (no I2C in the ISR, I2C is slow and needs interrupts) -> vibrationUpdate() in loop() reads INT_STATUS once to release the latched pin -> the same debounce / hits-in-window logic as before (3 hits within 1 s -> VIBRATION event -> FSM goes to ALERT).
- The HAL interface did not change (vibrationInit / vibrationUpdate / vibrationHitsInWindow), so safe_fsm.cpp was not touched. That is the reason for the HAL layer: replacing a sensor changed one file (+ config.h).
- New: vibrationSensorOk(); STATUS shows `MPU=OK` or `MPU=FAIL`. If the sensor does not answer at boot, the safe keeps working without the motion alarm (the code and the 3-wrong-codes alarm still work).
- AI use: the MPU6050 wiring and the register settings were worked out with an AI assistant and checked on the board with a small test sketch (`MPU found`, readings change when the box moves), then in the full program (shake -> ALARM!).

## Tests (stage 7)
| # | Action | Expected | Actual |
|---|---|---|---|
| 1 | Type 1234 and # while LOCKED | Servo to 90 degrees, LCD "OPEN", `STATE=UNLOCKED`; A locks again | Pass: OPEN / "A:lock B:code", the lid lifts; A -> LOCKED (video) |
| 2 | Type 3 wrong codes in a row | ALERT, LCD "ALARM!", buzzer 200/200ms; correct code silences it | Pass: "Wrong (1/3)", "Wrong (2/3)", then ALARM!; 1234 + # -> OPEN (video) |
| 3 | Move / shake the safe while LOCKED | ALERT and buzzer, VIB counter goes up | Pass: moving the box -> ALARM! and buzzer; code -> OPEN (video) |
| 4 | Keep typing while the buzzer is on | Every key is read at once (no blocking) | Pass: the code was typed during the alarm and the safe opened (video); LOOPMAX 22.8 ms |
| 5 | UART: `STATUS`, `LOCK` in LOCKED, `HELLO`, a line longer than 16 characters | Status line; `ERR STATE`; `ERR CMD`; `ERR LEN` | STATUS line every second on the board (video); the error replies were checked in Wokwi |
| 6 | Pull the SDA wire, then put it back | `ERR LCD` within ~1s, D13 blinks, the safe keeps its state; then `LCD OK` and the screen is redrawn | Checked in Wokwi with `FAULT` (recovery after ~5 s); not repeated on the board |
| 7 | Response time: from # (correct code) to the servo move | Target: within 100 ms of a valid key press | ~40 ms from press to key (10 ms scan + 30 ms debounce, PC test), then the servo command in the same loop (LOOPMAX 22.8 ms). On video the servo moves together with the OPEN screen |
| 8 | Bonus 1: B in UNLOCKED, new code twice | "New code, #", "Repeat code, #", `EEPROM SAVED`; the new code opens | Pass: "New code, #" -> "Repeat code, #" -> back to OPEN, code changed with the keypad (video) |
