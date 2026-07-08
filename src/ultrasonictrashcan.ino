/*
 * Ultrasonic Proximity-Triggered Trash Can
 * HC-SR04 ultrasonic distance sensor + servo-actuated lid
 * Interrupt-driven echo timing (pin-change interrupt on ECHO pin)
 *
 * Wiring:
 *   HC-SR04 VCC  -> 5V
 *   HC-SR04 GND  -> GND
 *   HC-SR04 TRIG -> Pin 9
 *   HC-SR04 ECHO -> Pin 10 (must support interrupts)
 *   Servo signal -> Pin 6
 *   Servo VCC    -> 5V (external supply recommended under load)
 *   Servo GND    -> GND
 */
#include <ESP32Servo.h>

// ---- Pin definitions ----
const int TRIG_PIN = 9;
const int ECHO_PIN = 10;
const int SERVO_PIN = 6;

// ---- Tunable thresholds ----
const int OPEN_DISTANCE_CM   = 30;   // trigger lid open within this range
const int CLOSE_DELAY_MS     = 2000; // hold lid open before auto-closing
const int SERVO_OPEN_ANGLE   = 180;
const int SERVO_CLOSED_ANGLE = 0;

Servo lidServo;

bool lidOpen = false;
unsigned long lastTriggerTime = 0;

// ---- Interrupt-driven echo timing ----
volatile unsigned long echoStart = 0;
volatile unsigned long echoDuration = 0;
volatile bool echoReady = false;

void IRAM_ATTR handleEchoInterrupt() {
  if (digitalRead(ECHO_PIN) == HIGH) {
    // Rising edge: echo pulse begins
    echoStart = micros();
  } else {
    // Falling edge: echo pulse ends
    echoDuration = micros() - echoStart;
    echoReady = true;
  }
}

void setup() {
  Serial.begin(9600);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  attachInterrupt(digitalPinToInterrupt(ECHO_PIN), handleEchoInterrupt, CHANGE);

  lidServo.setPeriodHertz(50);
  lidServo.attach(SERVO_PIN, 500, 2400);
  lidServo.write(SERVO_CLOSED_ANGLE);
}

void loop() {
  triggerPulse();

  // Give the interrupt time to capture the echo, then check the result.
  // 30ms is a safe upper bound on round-trip time for a ~5m range ceiling.
  delay(30);

  if (echoReady) {
    long distance = computeDistanceCM(echoDuration);
    echoReady = false;

    if (distance > 0 && distance <= OPEN_DISTANCE_CM) {
      if (!lidOpen) {
        openLid();
      }
      lastTriggerTime = millis();
    }
  }

  // Auto-close after CLOSE_DELAY_MS of no detection
  if (lidOpen && (millis() - lastTriggerTime > CLOSE_DELAY_MS)) {
    closeLid();
  }
}

// Sends a 10us trigger pulse; the actual timing capture happens in handleEchoInterrupt()
void triggerPulse() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
}

// Speed of sound ~343 m/s -> 0.0343 cm/us; divide by 2 for round trip
long computeDistanceCM(unsigned long durationMicros) {
  if (durationMicros == 0) return -1;
  return durationMicros * 0.0343 / 2;
}

void openLid() {
  lidServo.write(SERVO_OPEN_ANGLE);
  lidOpen = true;
  Serial.println("Lid opened");
}

void closeLid() {
  lidServo.write(SERVO_CLOSED_ANGLE);
  lidOpen = false;
  Serial.println("Lid closed");
}
