// Falcon BMS caution panel on a WS2812 / NeoPixel chain.
// Libraries: FalconBMSArduinoConnector, FastLED
// Wiring:    DATA_PIN -> 330 ohm -> DIN, separate 5 V supply, common GND
#include <Arduino.h>
#include <FastLED.h>
#include <FalconBMSArduinoConnector.h>

FalconBMSArduinoConnector bms;

#define DATA_PIN 4
#define BRIGHTNESS 40

typedef bool (FalconBMSArduinoConnector::*LampGetter)();

// ---- One entry per LED, in chain order. nullptr = no signal for this position ----
const LampGetter panel[] = {
  &FalconBMSArduinoConnector::isFltControlSys,
  &FalconBMSArduinoConnector::isElecFault,
  &FalconBMSArduinoConnector::isProbeHeat,
  &FalconBMSArduinoConnector::isCadc,
  &FalconBMSArduinoConnector::isConfig,
  &FalconBMSArduinoConnector::isATFNotEngaged,
  &FalconBMSArduinoConnector::isFwdFuelLow,
  &FalconBMSArduinoConnector::isAftFuelLow,
  &FalconBMSArduinoConnector::isEngineFault,
  &FalconBMSArduinoConnector::isSEC,
  &FalconBMSArduinoConnector::isFuelOilHot,
  &FalconBMSArduinoConnector::isInletIcing,
  &FalconBMSArduinoConnector::isOverheat,
  nullptr,  // EEC
  &FalconBMSArduinoConnector::isBUC,
  nullptr,  // blank
  &FalconBMSArduinoConnector::isAvionics,
  &FalconBMSArduinoConnector::isEquipHot,
  &FalconBMSArduinoConnector::isRadarAlt,
  &FalconBMSArduinoConnector::isIFF,
  nullptr,  // NUCLEAR
  nullptr,  // blank
  nullptr,  // blank
  nullptr,  // blank
  &FalconBMSArduinoConnector::isSeatArm,
  &FalconBMSArduinoConnector::isNWSFail,
  &FalconBMSArduinoConnector::isAntiSkid,
  &FalconBMSArduinoConnector::isHook,
  &FalconBMSArduinoConnector::isOxyLow,
  &FalconBMSArduinoConnector::isCabinPress,
  nullptr,  // blank
  nullptr,  // blank
};
const uint8_t LED_COUNT = sizeof(panel) / sizeof(panel[0]);
CRGB leds[LED_COUNT];

const unsigned long POLL_MS = 50;

void setup() {
  FastLED.addLeds<WS2812, DATA_PIN, GRB>(leds, LED_COUNT);
  FastLED.setBrightness(BRIGHTNESS);
  FastLED.clear(true);
  Serial.begin(115200);  // must match the baud rate in the FBAC app
  bms.begin(Serial);
}

void loop() {
  bms.update();

  static unsigned long lastPoll = 0;
  if (millis() - lastPoll < POLL_MS) return;
  lastPoll = millis();

  bool connected = bms.isConnected();
  if (connected) bms.checkAllLights();

  // Send to the LEDs only when a lamp changed.
  bool changed = false;
  for (uint8_t i = 0; i < LED_COUNT; i++) {
    bool on = connected && panel[i] != nullptr && (bms.*panel[i])();
    CRGB color = on ? CRGB(CRGB::DarkOrange) : CRGB(CRGB::Black);
    if (leds[i] != color) {
      leds[i] = color;
      changed = true;
    }
  }
  if (changed) FastLED.show();
}
