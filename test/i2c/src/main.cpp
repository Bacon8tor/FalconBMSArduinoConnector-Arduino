// Builds the example sketches themselves, one per environment. The includes are
// written out so that PlatformIO notices when an example or the library changes.
#if defined(MASTER)
#include "../../../FalconBMSArduinoConnector/lib/FalconBMSArduinoConnector/examples/I2C_Master/I2C_Master.ino"
#elif defined(PANEL)
#include "../../../FalconBMSArduinoConnector/lib/FalconBMSArduinoConnector/examples/I2C_Slave_CautionPanel/I2C_Slave_CautionPanel.ino"
#elif defined(MONITOR)
#include "../../../FalconBMSArduinoConnector/lib/FalconBMSArduinoConnector/examples/I2C_Slave_Monitor/I2C_Slave_Monitor.ino"
#elif defined(SWITCHES)
#include "../../../FalconBMSArduinoConnector/lib/FalconBMSArduinoConnector/examples/I2C_Slave_Switches/I2C_Slave_Switches.ino"
#elif defined(FULL)
#include <FBAC_I2C.h>
#include <FBAC_VJoy.h>
FalconBMSArduinoConnector bms;
FBAC_I2C_Slave i2cLink(0x10);
FBAC_VJoy vjoy(bms);
void setup() { i2cLink.begin(); bms.begin(i2cLink); }
void loop() {
  bms.update();
  for (int i = 1; i <= 128; i++) vjoy.setButton(i, i % 3 == 0);
  for (int i = 0; i < 8; i++) vjoy.setAxis((FbacAxis)i, i + 1, 8);
  vjoy.update();
}
#elif defined(VJOY)
#include "../../../FalconBMSArduinoConnector/lib/FalconBMSArduinoConnector/examples/VJoy_Inputs/VJoy_Inputs.ino"
#endif
