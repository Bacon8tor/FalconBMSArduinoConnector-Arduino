// I2C slave that prints what it receives. Use it to check the wiring.
// A slave's own USB port is free, so plug it in and open the Serial Monitor at
// 115200. The FBAC PC app must be connected to the master, not to this board.
// See the I2C_Master example for the wiring.

#include <Arduino.h>
#include <FalconBMSArduinoConnector.h>
#include <FBAC_I2C.h>

FalconBMSArduinoConnector bms;
FBAC_I2C_Slave i2cLink(0x11); // the same address as in the master's addSlave()

void setup() {
  Serial.begin(115200);
  i2cLink.begin();
  bms.begin(i2cLink);
}

void loop() {
  bms.update();

  static unsigned long last = 0;
  if (millis() - last < 1000) return;
  last = millis();

  if (!i2cLink.isMasterOnline()) {
    Serial.println(F("No master: check SDA, SCL, GND and the address"));
  } else if (!bms.isConnected()) {
    Serial.println(F("Master found, waiting for the PC app"));
  } else {
    bms.checkAllLights();
    bms.getDED();
    bms.getFuelFlow();
    Serial.print(F("Master Caution: "));
    Serial.println(bms.isMasterCaution() ? F("ON") : F("off"));
    Serial.print(F("Fuel flow: "));
    Serial.println(bms.fuelFlow);
    for (int i = 0; i < 5; i++) Serial.println(bms.dedLines[i]);
  }
}
