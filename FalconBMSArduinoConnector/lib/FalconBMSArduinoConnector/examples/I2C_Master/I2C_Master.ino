// I2C master: the only Arduino that is plugged into the PC.
// It passes BMS data on to the slaves, and can drive its own hardware too.
//
// Wiring, for every board:  SDA-SDA, SCL-SCL, GND-GND
//   Uno/Nano: SDA = A4, SCL = A5     Mega: 20, 21     Pro Micro/Leonardo: 2, 3
//   One 4.7k resistor from SDA to 5V and one from SCL to 5V, once for the whole bus.
//   Power the slaves as well, for example 5V to 5V.
//   Don't connect a 3.3V board (ESP32) to a 5V board without a level shifter.

#include <Arduino.h>
#include <FalconBMSArduinoConnector.h>
#include <FBAC_I2C.h>

FalconBMSArduinoConnector bms;
FBAC_I2C_Master slaves(bms);

const int ledPin = LED_BUILTIN;

void setup() {
  Serial.begin(115200);
  bms.begin(Serial);

  slaves.begin();
  slaves.addSlave(0x10); // one line per slave, each with its own address
  slaves.addSlave(0x11);

  pinMode(ledPin, OUTPUT);
}

void loop() {
  bms.update();
  slaves.update(); // call this often: the slaves wait while the loop is busy

  // The master's own hardware works as in any other sketch
  static unsigned long last = 0;
  if (bms.isConnected() && millis() - last >= 50) {
    last = millis();
    bms.checkAllLights();
  }
  digitalWrite(ledPin, bms.isConnected() && bms.isMasterCaution());
}
