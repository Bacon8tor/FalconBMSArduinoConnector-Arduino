// Builds the example sketches themselves, one per environment. The includes are
// written out so that PlatformIO notices when an example or the library changes.
#if defined(MASTER)
#include "../../../FalconBMSArduinoConnector/lib/FalconBMSArduinoConnector/examples/I2C_Master/I2C_Master.ino"
#elif defined(PANEL)
#include "../../../FalconBMSArduinoConnector/lib/FalconBMSArduinoConnector/examples/I2C_Slave_CautionPanel/I2C_Slave_CautionPanel.ino"
#elif defined(MONITOR)
#include "../../../FalconBMSArduinoConnector/lib/FalconBMSArduinoConnector/examples/I2C_Slave_Monitor/I2C_Slave_Monitor.ino"
#endif
