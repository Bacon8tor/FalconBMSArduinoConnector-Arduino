// Buttons, a switch, a rotary encoder and a pot as a joystick, on any board.
// An Uno, Nano, Mega or ESP32 can't be a USB joystick itself, so the FBAC app
// passes its inputs to vJoy, a virtual joystick that Falcon BMS sees.
//
// On the PC, once:
//   1. Install vJoy and restart. In "Configure vJoy", enable device 1 with at
//      least 5 buttons and the X axis.
//   2. In the FBAC app, pick vJoy device 1 on this board's tab and connect.
//   3. Bind the buttons in BMS. "Monitor vJoy" shows them without the sim.
//
// Wiring: every button and switch goes between its pin and GND.
//   Encoder: A and B to the two encoder pins, the middle pin to GND.
//   Pot: outer pins to 5V and GND, middle pin to the pot pin. On an ESP32 use
//   3.3V, never 5V.

#include <Arduino.h>
#include <FalconBMSArduinoConnector.h>
#include <FBAC_VJoy.h>

FalconBMSArduinoConnector bms;
FBAC_VJoy vjoy(bms);

#if defined(CONFIG_IDF_TARGET_ESP32) // the original ESP32
const int encoderPinA = 25, encoderPinB = 26, buttonPin = 27, switchPin = 32, potPin = 34;
#elif defined(ESP32) // C3, S2, S3
const int encoderPinA = 4, encoderPinB = 5, buttonPin = 6, switchPin = 7, potPin = 1;
#else // Uno, Nano, Mega. The encoder needs the interrupt pins 2 and 3.
const int encoderPinA = 2, encoderPinB = 3, buttonPin = 5, switchPin = 6, potPin = A0;
#endif

// How many steps the encoder makes per click that you can feel: usually 4, sometimes 2
const int stepsPerClick = 4;

// Runs on every change of the encoder, so no step is lost while the loop is busy
#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif
volatile int encoderSteps = 0;
void IRAM_ATTR encoderChanged() {
  static uint8_t last = 3;
  uint8_t now = digitalRead(encoderPinA) << 1 | digitalRead(encoderPinB);
  switch (last << 2 | now) {
    case 1: case 7: case 8: case 14: encoderSteps = encoderSteps - 1; break;
    case 2: case 4: case 11: case 13: encoderSteps = encoderSteps + 1; break;
  }
  last = now;
}

void readEncoder() {
  noInterrupts();
  int clicks = encoderSteps / stepsPerClick;
  encoderSteps = encoderSteps - clicks * stepsPerClick;
  interrupts();
  for (; clicks > 0; clicks--) vjoy.pressButton(4);
  for (; clicks < 0; clicks++) vjoy.pressButton(5);
}

void setup() {
  Serial.begin(115200);
  bms.begin(Serial);

  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(switchPin, INPUT_PULLUP);
  pinMode(encoderPinA, INPUT_PULLUP);
  pinMode(encoderPinB, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(encoderPinA), encoderChanged, CHANGE);
  attachInterrupt(digitalPinToInterrupt(encoderPinB), encoderChanged, CHANGE);
  pinMode(LED_BUILTIN, OUTPUT);
}

void loop() {
  bms.update();

  // Button 1. With INPUT_PULLUP a pin reads LOW while its contact is closed.
  vjoy.setButton(1, digitalRead(buttonPin) == LOW);

  // Button 2 while the switch is on, button 3 while it is off
  bool on = digitalRead(switchPin) == LOW;
  vjoy.setButton(2, on);
  vjoy.setButton(3, !on);

  readEncoder(); // buttons 4 and 5, one press per click

  vjoy.setAxis(FBAC_AXIS_X, analogRead(potPin));

  vjoy.update(); // sends what has changed

  digitalWrite(LED_BUILTIN, vjoy.isReady()); // lit: the PC feeds vJoy
}
