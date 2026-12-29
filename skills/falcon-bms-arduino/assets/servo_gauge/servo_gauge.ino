// Falcon BMS value on a servo needle. Shown here: engine RPM.
// Libraries: FalconBMSArduinoConnector, Servo (AVR) or ESP32Servo (ESP32)
// Wiring:    signal -> SERVO_PIN, separate 5 V supply, common GND
#include <Arduino.h>
#if defined(ESP32)
#include <ESP32Servo.h>
#else
#include <Servo.h>
#endif
#include <FalconBMSArduinoConnector.h>

FalconBMSArduinoConnector bms;
Servo needle;

// ---- Settings ----
#if defined(ESP32)
const uint8_t SERVO_PIN = 13;  // GPIO 6-11 are the flash chip on classic ESP32
#else
const uint8_t SERVO_PIN = 9;
#endif
const unsigned long POLL_MS = 50;
const float SMOOTHING = 0.3;  // 1.0 = no smoothing

// Dial calibration, lowest value first. Add points for a non-linear dial.
struct DialPoint {
  float value;
  float angle;
};
const DialPoint dial[] = {
  {0, 10},
  {60, 70},
  {100, 170},
};
const uint8_t DIAL_POINTS = sizeof(dial) / sizeof(dial[0]);

// Change these two lines for another gauge, e.g. getFTIT() / ftit.
float readValue() {
  bms.getRPM();
  return bms.rpm;
}

float valueToAngle(float value) {
  if (value <= dial[0].value) return dial[0].angle;
  for (uint8_t i = 1; i < DIAL_POINTS; i++) {
    if (value <= dial[i].value) {
      float t = (value - dial[i - 1].value) / (dial[i].value - dial[i - 1].value);
      return dial[i - 1].angle + t * (dial[i].angle - dial[i - 1].angle);
    }
  }
  return dial[DIAL_POINTS - 1].angle;
}

void setup() {
  needle.attach(SERVO_PIN);
  needle.write((int)dial[0].angle);
  Serial.begin(115200);  // must match the baud rate in the FBAC app
  bms.begin(Serial);
}

void loop() {
  bms.update();

  static unsigned long lastPoll = 0;
  if (millis() - lastPoll < POLL_MS) return;
  lastPoll = millis();

  // The needle returns to its rest position when the link is down.
  float target = bms.isConnected() ? valueToAngle(readValue()) : dial[0].angle;

  static float angle = dial[0].angle;
  angle += (target - angle) * SMOOTHING;
  needle.write((int)(angle + 0.5));
}
