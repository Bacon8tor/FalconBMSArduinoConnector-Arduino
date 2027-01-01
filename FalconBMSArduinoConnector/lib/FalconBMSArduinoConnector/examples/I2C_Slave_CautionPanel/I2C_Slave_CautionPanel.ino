// I2C slave: caution lights on an Arduino that is not plugged into the PC.
// Needs another Arduino running the I2C_Master example. See there for wiring.
//
// Any other sketch becomes a slave the same way: add the FBAC_I2C.h include and
// the "i2cLink" line, then use i2cLink.begin() and bms.begin(i2cLink) in setup() instead
// of Serial.begin() and bms.begin(Serial). The rest stays as it is.

#include <Arduino.h>
#include <FalconBMSArduinoConnector.h>
#include <FBAC_I2C.h>

FalconBMSArduinoConnector bms;
FBAC_I2C_Slave i2cLink(0x10); // the same address as in the master's addSlave()

const int masterCautionPin = 4;
const int engFirePin = 5;
const int fuelLowPin = 6;
const int noseGearPin = 7;

void setup() {
  i2cLink.begin();
  bms.begin(i2cLink);

  pinMode(masterCautionPin, OUTPUT);
  pinMode(engFirePin, OUTPUT);
  pinMode(fuelLowPin, OUTPUT);
  pinMode(noseGearPin, OUTPUT);
}

void loop() {
  bms.update();

  if (bms.isConnected()) { // false while the master or the PC is missing
    bms.checkAllLights();
    digitalWrite(masterCautionPin, bms.isMasterCaution());
    digitalWrite(engFirePin, bms.isEngFire());
    digitalWrite(fuelLowPin, bms.isFuelLow());
    digitalWrite(noseGearPin, bms.isNoseGearDown());
  } else {
    digitalWrite(masterCautionPin, LOW);
    digitalWrite(engFirePin, LOW);
    digitalWrite(fuelLowPin, LOW);
    digitalWrite(noseGearPin, LOW);
  }
}
