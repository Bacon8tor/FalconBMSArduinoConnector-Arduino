// I2C slave: switches and a light on an Arduino that is not plugged into the PC.
// Needs another Arduino running the I2C_Master example. See there for wiring.
//
// The buttons arrive on the vJoy device that is picked in the FBAC app for the
// master's tab. All boards on the bus share that device, so give every board its
// own button numbers. For the setup on the PC see the VJoy_Inputs example.

#include <Arduino.h>
#include <FalconBMSArduinoConnector.h>
#include <FBAC_I2C.h>
#include <FBAC_VJoy.h>

FalconBMSArduinoConnector bms;
FBAC_I2C_Slave i2cLink(0x11); // the same address as in the master's addSlave()
FBAC_VJoy vjoy(bms);

const int firstButton = 33; // these switches are vJoy buttons 33 to 36
const int switchPins[] = {2, 3, 4, 5}; // each between its pin and GND
const int switchCount = sizeof(switchPins) / sizeof(switchPins[0]);

const int masterCautionPin = 7;

void setup() {
  i2cLink.begin();
  bms.begin(i2cLink);

  for (int i = 0; i < switchCount; i++)
    pinMode(switchPins[i], INPUT_PULLUP);
  pinMode(masterCautionPin, OUTPUT);
}

void loop() {
  bms.update();

  for (int i = 0; i < switchCount; i++)
    vjoy.setButton(firstButton + i, digitalRead(switchPins[i]) == LOW);
  vjoy.update();

  static unsigned long last = 0;
  if (bms.isConnected() && millis() - last >= 50) {
    last = millis();
    bms.checkAllLights();
  }
  digitalWrite(masterCautionPin, bms.isConnected() && bms.isMasterCaution());
}
