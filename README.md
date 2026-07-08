# Ultrasonic Proximity-Triggered Trash Can

> A touchless trash can that opens its lid when a hand enters a 30 cm range, using an HC-SR04 ultrasonic sensor with interrupt-driven echo timing, a distance-threshold state machine in Embedded C, and servo actuation over PWM — with a non-blocking auto-close timer.

![Platform](https://img.shields.io/badge/platform-ESP32--C%20%2F%20Embedded%20C-blue)
![Sensor](https://img.shields.io/badge/sensor-HC--SR04-orange)
![Actuator](https://img.shields.io/badge/actuator-servo%20PWM%200--180%C2%B0-green)
![License](https://img.shields.io/badge/license-MIT-lightgrey)

---

## Overview

A hands-free waste bin built as an embedded-systems exercise in real-time sensing and actuation. An HC-SR04 ultrasonic sensor measures the distance to whatever is in front of the bin; when an object (a hand) comes within **30 cm**, the firmware drives a servo to swing the lid open, holds it, and then **auto-closes after 2 seconds** of no further detection.

The interesting engineering isn't the single open — it's making the lid behave *consistently*: the HC-SR04 echo pulse is timed in an **interrupt service routine** (a pin-change ISR on the ECHO pin) rather than a blocking wait, a small state machine tracks whether the lid is currently open, a `millis()`-based timer handles the close without blocking the sensing loop, and the distance read is guarded against the sensor's most common failure mode (no echo returned).

The firmware is written in **Embedded C** (Arduino framework) and targets an **ESP32-C** dev board, prototyped on a breadboard with a cardboard-box enclosure whose hinged paper lid is driven by the servo horn.

> Built at Open Project Space (Irvine, CA) as one of a run of embedded hardware builds focused on sensor interfacing and debugging GPIO/UART for stable, fault-free readings.

---

## Architecture / How It Works

```
   +------------+   TRIG (10us pulse, GPIO 9)   +-----------+
   |            |------------------------------>|           |
   |  ESP32-C   |                               |  HC-SR04  |
   | (Embedded  |   ECHO (GPIO 10) -> CHANGE    | ultrasonic|
   |     C)     |<---- interrupt (ISR times ----|  sensor   |
   |            |      the echo pulse edges)    +-----------+
   |            |
   |            |   PWM (servo, GPIO 6, 50 Hz)  +-----------+
   |            |------------------------------>|   Servo   |--> lid open (180) / closed (0)
   +------------+                               +-----------+
         |
         | UART @ 9600 ("Lid opened" / "Lid closed")
         v
     [ serial monitor ]
```

**Control loop (`loop()`):**

1. **Trigger** — `triggerPulse()` pulses TRIG high for 10 µs, launching an ultrasonic burst.
2. **Capture (interrupt-driven)** — a `CHANGE` interrupt on the ECHO pin runs `handleEchoInterrupt()` (marked `IRAM_ATTR`): the rising edge records `echoStart = micros()`, the falling edge computes `echoDuration` and sets an `echoReady` flag. The timing lives entirely in the ISR, so the main loop never busy-waits on the echo. The loop allows ~30 ms for the round trip before reading the result.
3. **Convert** — `computeDistanceCM()` turns the echo time into distance via the speed of sound: `distance = duration × 0.0343 / 2` (0.0343 cm/µs, halved for the round trip); a zero duration returns `-1` (invalid).
4. **Open** — if a valid reading is `≤ 30 cm` and the lid is currently closed, `openLid()` writes the servo to 180° and sets the `lidOpen` flag. Each in-range reading refreshes `lastTriggerTime`.
5. **Auto-close** — if the lid is open and `millis() - lastTriggerTime > 2000 ms`, `closeLid()` writes the servo back to 0°. Using `millis()` rather than `delay()` keeps sensing responsive while the lid is open.
6. **Debug** — each state change prints over UART at 9600 baud for calibration and fault-finding.

---

## Technical Details

Parameters are exposed as named constants at the top of the sketch (`ultrasonictrashcan.ino`):

| Parameter | Value | Meaning |
|-----------|-------|---------|
| `OPEN_DISTANCE_CM` | 30 | Lid opens for readings within this range |
| `CLOSE_DELAY_MS` | 2000 | Hold-open time after the last in-range detection |
| `SERVO_OPEN_ANGLE` | 180° | Lid-open servo position |
| `SERVO_CLOSED_ANGLE` | 0° | Lid-closed servo position |
| Echo capture | Pin-change ISR (`CHANGE`) | Rising/falling edges timed with `micros()` |
| Echo settle window | 30 ms | Loop wait before reading `echoReady` (~5 m ceiling) |
| Servo PWM | 50 Hz, 500–2400 µs | `ESP32Servo` period + pulse-width range |
| UART baud | 9600 | Serial debug output |

### Pin map (as written in the sketch)

| Signal | Pin | Notes |
|--------|-----|-------|
| HC-SR04 TRIG | 9 | 10 µs trigger pulse |
| HC-SR04 ECHO | 10 | Echo input — **must be interrupt-capable** |
| Servo signal | 6 | PWM control (50 Hz via `ESP32Servo`) |
| HC-SR04 / servo VCC | 5 V | Servo may need an external supply under load |
| GND | GND | Common ground |

### Hardware

| Component | Part | Role |
|-----------|------|------|
| Microcontroller | **ESP32-C** dev board | Runs the firmware |
| Ultrasonic sensor | **HC-SR04** | Distance via echo timing |
| Actuator | **Blue micro servo (SG90-class)** | Drives the lid flap |
| Enclosure | Cardboard box + hinged paper lid | The "trash can" |
| Prototyping | Solderless breadboard, USB power | Wiring + 5 V supply |

---

## Build Photos

![Full prototype — breadboard, servo, and the cardboard-box lid open](docs/Screenshot%202026-07-07%20172150.png)

![Breadboard wiring — HC-SR04 and ESP32-C](docs/Screenshot%202026-07-07%20172212.png)

![Hand entering the detection range, triggering the lid](docs/Screenshot%202026-07-07%20172231.png)

---

## Challenges & Learnings

**Interrupt-driven echo timing.** Timing the HC-SR04 echo with a blocking wait ties the CPU up for the entire round trip. Moving the measurement into a pin-change ISR (`attachInterrupt(..., CHANGE)`) — capturing `micros()` on the rising edge and the pulse width on the falling edge — keeps the timing off the main loop. The shared variables (`echoStart`, `echoDuration`, `echoReady`) are `volatile` because they're written in the ISR and read in `loop()`, and the handler is placed in IRAM (`IRAM_ATTR`) so it stays resident for fast, reliable servicing on the ESP32.

**Guarding against the sensor's silent-failure mode.** The single biggest reliability issue with an HC-SR04 is a *missing* echo — an out-of-range or badly-angled surface returns nothing. Bounding the wait to ~30 ms and treating a zero/absent duration as `-1` (invalid) means a non-responding sensor is simply ignored that cycle rather than freezing the system.

**Non-blocking auto-close.** Using `delay(2000)` to hold the lid open would stall sensing for two seconds — a hand waved during that window would be missed. Tracking `lastTriggerTime` and comparing against `millis()` lets the lid stay open while the sensor keeps reading, and refreshes the timer on every new detection so the lid stays open as long as someone's there.

**Distance-threshold state machine.** A single `lidOpen` boolean prevents redundant servo writes (re-commanding 180° every loop while a hand hovers), which keeps the servo from buzzing and the motion repeatable across many cycles.

**Driving the servo cleanly on the ESP32.** The `ESP32Servo` library replaces the AVR-only `Servo.h` and needs explicit setup — `setPeriodHertz(50)` for a standard 50 Hz servo frame and `attach(pin, 500, 2400)` to map 0–180° onto a 500–2400 µs pulse-width range so the lid hits consistent open/closed endpoints.

---

## Repository Structure

```
ultrasonic-proximity-trash-can/
├── README.md
├── LICENSE
├── src/
│   └── ultrasonictrashcan.ino    # HC-SR04 + servo firmware
└── docs/
    ├── Screenshot 2026-07-07 172150.png   # full prototype, lid open
    ├── Screenshot 2026-07-07 172212.png   # breadboard wiring
    └── Screenshot 2026-07-07 172231.png   # hand-approach demo
```

---

## Build & Flash (Arduino IDE)

1. Open `src/ultrasonictrashcan.ino` in the Arduino IDE.
2. Install the **`ESP32Servo`** library from the Library Manager (provides a drop-in `Servo` class for the ESP32-C).
3. Select the board (ESP32-C3 dev module) and the correct serial port.
4. Wire per the pin map above (TRIG 9, ECHO 10 on an interrupt-capable GPIO, servo 6, 5 V / GND). Give the servo its own 5 V supply if it browns out under load.
5. Upload, then open the Serial Monitor at **9600 baud** to watch `Lid opened` / `Lid closed` and calibrate the 30 cm threshold.

---

