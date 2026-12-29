// Falcon BMS lamps on plain LEDs, one pin per lamp, with blinking.
// Library: FalconBMSArduinoConnector
// Wiring:  pin -> resistor (220-470 ohm) -> LED -> GND
#include <Arduino.h>
#include <FalconBMSArduinoConnector.h>

FalconBMSArduinoConnector bms;

typedef bool (FalconBMSArduinoConnector::*LampGetter)();

struct Lamp {
  uint8_t pin;
  LampGetter isOn;
  LampGetter isBlinking;  // nullptr = this lamp never blinks
};

#if defined(ESP32)
const uint8_t PIN_LAUNCH = 18, PIN_PROBE_HEAT = 19;
#else
const uint8_t PIN_LAUNCH = 6, PIN_PROBE_HEAT = 7;
#endif

// ---- Edit this table to match your panel ----
const Lamp lamps[] = {
  {4, &FalconBMSArduinoConnector::isMasterCaution, nullptr},
  {5, &FalconBMSArduinoConnector::isEngFire, nullptr},
  {PIN_LAUNCH, &FalconBMSArduinoConnector::isLaunch, &FalconBMSArduinoConnector::isLaunchBlinking},
  {PIN_PROBE_HEAT, &FalconBMSArduinoConnector::isProbeHeat, &FalconBMSArduinoConnector::isProbeHeatBlinking},
};
const uint8_t LAMP_COUNT = sizeof(lamps) / sizeof(lamps[0]);

const unsigned long POLL_MS = 50;    // ask the PC 20 times a second
const unsigned long BLINK_MS = 250;  // on/off time of a blinking lamp

void setup() {
  for (uint8_t i = 0; i < LAMP_COUNT; i++) {
    pinMode(lamps[i].pin, OUTPUT);
    digitalWrite(lamps[i].pin, LOW);
  }
  Serial.begin(115200);  // must match the baud rate in the FBAC app
  bms.begin(Serial);
}

void loop() {
  bms.update();
  bool connected = bms.isConnected();

  static unsigned long lastPoll = 0;
  if (connected && millis() - lastPoll >= POLL_MS) {
    lastPoll = millis();
    bms.checkAllLights();
  }

  bool blinkPhase = (millis() / BLINK_MS) % 2;
  for (uint8_t i = 0; i < LAMP_COUNT; i++) {
    bool on = connected && (bms.*lamps[i].isOn)();
    if (on && lamps[i].isBlinking != nullptr && (bms.*lamps[i].isBlinking)()) {
      on = blinkPhase;
    }
    digitalWrite(lamps[i].pin, on ? HIGH : LOW);
  }
}
