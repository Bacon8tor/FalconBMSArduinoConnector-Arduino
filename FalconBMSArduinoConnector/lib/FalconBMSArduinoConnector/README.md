# FalconBMSArduinoConnector

Drive real cockpit hardware from **Falcon BMS**. This library gives your Arduino or ESP32 live F-16 data over USB: warning lights, the DED and PFL, engine gauges, fuel, radios and more.

```
Falcon BMS  ->  FBAC app (Windows)  ->  USB serial  ->  your board  ->  LEDs, displays, gauges
Falcon BMS  <-  vJoy  <-  FBAC app  <-  USB serial  <-  your board  <-  buttons, switches, pots
```

You need the free **FBAC PC app**, which reads the sim and answers the board: [download it here](https://github.com/Bacon8tor/FalconBMSArduinoConnector/releases).

## What you can build

- Caution panel, warning lights, AOA indexer, gear lights, RWR and ECM lights
- DED and PFL on an OLED, with the F-16 fonts and inverse text included
- Fuel flow, RPM, FTIT, oil, nozzle and hydraulic gauges
- UHF, IFF and chaff/flare readouts
- Switch panels, rotary encoders and pots, on any board (see [Buttons and switches](#buttons-and-switches))

## Install

Add this to `platformio.ini`:

```ini
[env:uno]
platform = atmelavr
board = uno
framework = arduino
lib_deps =
    bacon8tor/FalconBMSArduinoConnector @ ^0.8.0
    ; olikraus/U8g2 @ ^2.36.12      ; add for OLED displays
    ; fastled/FastLED @ ^3.10.1     ; add for WS2812 LEDs
```

Using the Arduino IDE? Get the zip from the [releases page](https://github.com/Bacon8tor/FalconBMSArduinoConnector-Arduino/releases), then choose Sketch > Include Library > Add .ZIP Library.

## Quick start: Master Caution light

Connect an LED with a 220-470 ohm resistor between pin 4 and GND.

```cpp
#include <Arduino.h>
#include <FalconBMSArduinoConnector.h>

FalconBMSArduinoConnector bms;
const int LED_PIN = 4;

void setup() {
  pinMode(LED_PIN, OUTPUT);
  Serial.begin(115200);   // same baud rate as in the FBAC app
  bms.begin(Serial);
}

void loop() {
  bms.update();           // call every loop: keeps the link alive

  if (!bms.isConnected()) {
    digitalWrite(LED_PIN, LOW);
    return;
  }

  static unsigned long lastPoll = 0;
  if (millis() - lastPoll >= 50) {
    lastPoll = millis();
    bms.checkAllLights();                          // 1. ask the PC
    digitalWrite(LED_PIN, bms.isMasterCaution());  // 2. use the answer
  }
}
```

1. Upload the sketch and close the Serial Monitor.
2. In the FBAC app, pick the board's COM port and 115200 baud. On a Pro Micro or Leonardo, also tick **Micro/ProMicro/Leonardo_Device**.
3. Connect, then enter the cockpit. The cockpit lamp test is a quick way to check your lights.

## Reading data

Always **request first, then read**. Without the request, values stay at zero.

| Data | Request | Read |
|---|---|---|
| All lights | `checkAllLights()` | `isMasterCaution()`, `isEngFire()`, `isNoseGearDown()`, ... |
| Blinking lights | `checkAllLights()` | `isLaunchBlinking()`, `isProbeHeatBlinking()`, ... |
| ECM buttons | `checkAllLights()` | `getECMStatus(0)` to `getECMStatus(4)` |
| DED / PFL text | `getDED()` / `getPFL()` | `dedLines[0..4]` / `pflLines[0..4]` |
| Engine RPM | `getRPM()` | `rpm` |
| FTIT | `getFTIT()` | `ftit` |
| Oil pressure | `getOilPressure()` | `oilPress` |
| Nozzle position | `getNozzlePos()` | `nozzlePos` |
| Hydraulic pressure | `getHYDPress()` | `hydPressA`, `hydPressB` |
| Fuel flow | `getFuelFlow()` | `fuelFlow` |
| Total fuel | `gettotalFuel()` | `totalFuel` |
| Airspeed | `getKIAS()` | `kias` |
| Chaff / flares | `getChaffFlareCount()` | `chaffCount`, `flareCount` |
| Backup UHF | `getuhfFreq()`, `getuhfPreset()` | `uhfFreq` (251000 = 251.000), `uhfPreset` |
| In the cockpit? | `getSimStatus()` | `isIn3D()` |

There are about 90 lights and many more values. See the [full list](https://github.com/Bacon8tor/FalconBMSArduinoConnector-Arduino/blob/main/skills/falcon-bms-arduino/references/api.md).

## Examples

| Example | Shows | Also needs |
|---|---|---|
| `Blank` | Empty starting point | |
| `Basic_MasterCaution_Blink` | One light on the onboard LED | |
| `ECM_Lights_FastLED` | ECM buttons on WS2812 LEDs | FastLED |
| `ssd1309_DED_u8g2` | DED on a 128x64 OLED | U8g2 |
| `ssd1309_PFL_u8g2` | PFL on a 128x64 OLED | U8g2 |
| `deduino_example` | DED on a 256x64 SSD1322 OLED ([wiring diagram](https://github.com/Bacon8tor/FalconBMSArduinoConnector-Arduino/blob/main/FalconBMSArduinoConnector/lib/FalconBMSArduinoConnector/examples/deduino_example/FBAC_SSD1322_OLED.png)) | U8g2 |
| `FuelFlow` | Rolling fuel flow display | U8g2 |
| `Bacon's_UHF_Panel` | UHF on a MAX7219 7-segment display | LedControl |
| `IFFModeDigits` | Reading the IFF digits | |
| `Full_ICP_WITH_DED` | ICP buttons as a joystick, plus the DED | U8g2, Joystick, PCF8575 |
| `VJoy_Inputs` | Button, switch, rotary encoder and pot as a joystick | vJoy on the PC |
| `I2C_Master` | The board on USB, passing data to other Arduinos | |
| `I2C_Slave_CautionPanel` | Caution lights on a board without USB | |
| `I2C_Slave_Switches` | Switches on a board without USB | vJoy on the PC |
| `I2C_Slave_Monitor` | Checks the wiring between master and slave | |
| `FBAC_All` | DED, fuel flow and a 32-LED caution panel | U8g2, FastLED |

## Buttons and switches

An Uno, Nano, Mega or ESP32 can't be a USB joystick itself. Instead it sends its inputs to the FBAC app, which passes them to **vJoy**, a virtual joystick that Falcon BMS sees like a real one.

```cpp
#include <FalconBMSArduinoConnector.h>
#include <FBAC_VJoy.h>

FalconBMSArduinoConnector bms;
FBAC_VJoy vjoy(bms);

void setup() {
  Serial.begin(115200);
  bms.begin(Serial);
  pinMode(5, INPUT_PULLUP);                    // button between pin 5 and GND
}

void loop() {
  bms.update();
  vjoy.setButton(1, digitalRead(5) == LOW);    // vJoy button 1
  vjoy.setAxis(FBAC_AXIS_X, analogRead(A0));   // a pot on the X axis
  vjoy.update();                               // sends what has changed
}
```

| Call | What it does |
|---|---|
| `setButton(1 to 128, pressed)` | The state of a button or switch. Call it every loop. |
| `pressButton(1 to 128)` | One short press, for each click of a rotary encoder. Fast clicks are counted and played one by one. |
| `setAxis(axis, value)` | `FBAC_AXIS_X`, `Y`, `Z`, `RX`, `RY`, `RZ`, `SLIDER1` or `SLIDER2`. For anything but `analogRead()`, add the highest value: `setAxis(axis, value, 255)`. |
| `update()` | Sends the changes. Call it after `bms.update()`. |
| `isReady()` | True while the PC passes this board's inputs to vJoy. |

**On the PC, once:**

1. Install vJoy and restart. On Windows 11 use a signed version: [2.2.2.0](https://github.com/BrunnerInnovation/vJoy/releases) or [2.1.9.1](https://github.com/jshafer817/vJoy/releases).
2. Open **Configure vJoy** and give device 1 enough buttons. It starts with only 8.
3. In the FBAC app, pick that **vJoy device** on the board's tab. You need an FBAC version that shows this list. The tab shows which buttons are pressed.
4. Bind the buttons in BMS.

Good to know:

- Two boards can use the same vJoy device. Give them different button numbers, and use each axis on one board only.
- If a board is unplugged or stops, its buttons are released within about 3 seconds. Axes stay where they were.
- A Pro Micro, Leonardo or ESP32-S2/S3 can also be a USB joystick without vJoy. See `Full_ICP_WITH_DED`.

This has been tested with simulated Unos, and separately with the real vJoy driver, but not yet with a real board.

## Several Arduinos on one USB cable

Plug one Arduino into the PC and connect the others to it with three wires. The one on USB is the **master**. It passes BMS data on to the **slaves** over I2C.

```
PC --USB-- master --I2C-- slave, slave, slave ...   (up to 8)
```

**Master:** start from the `I2C_Master` example. It can drive its own lights and displays too.

```cpp
#include <FalconBMSArduinoConnector.h>
#include <FBAC_I2C.h>

FalconBMSArduinoConnector bms;
FBAC_I2C_Master slaves(bms);

void setup() {
  Serial.begin(115200);
  bms.begin(Serial);
  slaves.begin();
  slaves.addSlave(0x10);   // one line per slave
  slaves.addSlave(0x11);
}

void loop() {
  bms.update();
  slaves.update();
}
```

**Slave:** use a normal sketch and change where the data comes from. All the `get...()` and `is...()` calls stay the same.

```cpp
#include <FalconBMSArduinoConnector.h>
#include <FBAC_I2C.h>

FalconBMSArduinoConnector bms;
FBAC_I2C_Slave i2cLink(0x10);   // a different address for each slave

void setup() {
  i2cLink.begin();        // instead of Serial.begin()
  bms.begin(i2cLink);     // instead of bms.begin(Serial)
}
```

**Switches on a slave** work as described under [Buttons and switches](#buttons-and-switches); see `I2C_Slave_Switches`. All boards on the bus share the vJoy device picked on the master's tab, so give each its own button numbers. The master and the slaves all need library 0.8.0 or newer for this.

**Wiring:** connect SDA to SDA, SCL to SCL and GND to GND on every board, and power the slaves.

| Board | SDA | SCL |
|---|---|---|
| Uno, Nano | A4 | A5 |
| Mega | 20 | 21 |
| Pro Micro, Leonardo | 2 | 3 |

- Add one 4.7k resistor from SDA to 5V and one from SCL to 5V, once for the whole bus.
- Keep the wires short. I2C is meant for boards in the same panel or the one next to it.
- Don't wire a 3.3V board such as an ESP32 straight to a 5V board. Use a level shifter.
- Don't connect an I2C screen to a slave's SDA and SCL pins, because the master uses them. Use an SPI screen there, or put the I2C screen on the master.
- Avoid long `delay()` calls on the master. The slaves wait while it is busy.

**Nothing on a slave?** Load `I2C_Slave_Monitor` on it, plug that board into USB as well and open the Serial Monitor. It tells you whether the master, the PC app or the data is missing.

This has been tested in simulation with three Unos, but not yet on real boards. It also compiles for Mega, Pro Micro and ESP32. Using an ESP32 as a slave is the least certain, so prefer it as the master.

## Boards

The library compiles for Uno, Nano, Mega 2560, Leonardo, Pro Micro and ESP32. On an Uno or Nano, use U8g2's page mode for displays, because RAM is tight.

## Not working?

| Problem | Check |
|---|---|
| Won't connect | `Serial.begin()` is in `setup()`, the baud rates match, and the Serial Monitor is closed |
| Pro Micro or Leonardo won't connect | The **Micro/ProMicro/Leonardo_Device** box is ticked in FBAC |
| Connects, then drops | Remove every `Serial.print()`, because the PC app reads it as commands. Avoid long `delay()` calls |
| Everything reads zero | You are in the cockpit, and the sketch requests the data before reading it |
| Buttons do nothing | A vJoy device is picked on the board's tab in FBAC, and `vjoy.update()` is in `loop()`. The tab says if vJoy or the device is missing |
| High button numbers do nothing | The vJoy device has enough buttons in Configure vJoy |
| Upload fails | Disconnect the board in FBAC first, because it holds the COM port |
| `multiple definition` errors | Include the library from only one source file |

## Let Claude write your sketch

The [Claude skill](https://github.com/Bacon8tor/FalconBMSArduinoConnector-Arduino/tree/main/skills/falcon-bms-arduino) teaches Claude this library. Describe your panel and get a sketch, a wiring table and connection steps.

## Links

- [Source code and serial protocol](https://github.com/Bacon8tor/FalconBMSArduinoConnector-Arduino)
- [Report a problem](https://github.com/Bacon8tor/FalconBMSArduinoConnector-Arduino/issues)
- [Buy me a coffee](https://buymeacoffee.com/bacon8tor)

Created by [Bacon8tor](https://github.com/Bacon8tor). Licensed under GPL-3.0.
