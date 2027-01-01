# Hardware and setup

- [Installing the library](#installing-the-library)
- [Boards](#boards)
- [LEDs](#leds)
- [OLED displays](#oled-displays)
- [7-segment displays](#7-segment-displays)
- [Gauges](#gauges)
- [Troubleshooting](#troubleshooting)

## Installing the library

**PlatformIO:** the registry package is `bacon8tor/FalconBMSArduinoConnector`.

```ini
[env:uno]
platform = atmelavr
board = uno
framework = arduino
monitor_speed = 115200
lib_deps =
    bacon8tor/FalconBMSArduinoConnector
    olikraus/U8g2 @ ^2.36.12        ; OLEDs
    ; fastled/FastLED @ ^3.10.1     ; WS2812
    ; wayoda/LedControl @ ^1.0.6    ; MAX7219
    ; arduino-libraries/Servo       ; servos on AVR
    ; madhephaestus/ESP32Servo      ; servos on ESP32
```

The registry can lag behind GitHub. For a newer version, copy the repository's `FalconBMSArduinoConnector/lib/FalconBMSArduinoConnector` folder into the project's `lib/`. A plain GitHub URL in `lib_deps` won't work because the library isn't at the repository root.

In PlatformIO put the sketch in `src/main.cpp`, add `#include <Arduino.h>` at the top, and declare functions before use.

**Arduino IDE:** get the library zip from the [GitHub releases](https://github.com/Bacon8tor/FalconBMSArduinoConnector-Arduino/releases), then Sketch > Include Library > Add .ZIP Library.

## Boards

| Board | Notes |
|---|---|
| Uno / Nano (2 KB RAM) | Page-mode displays only. Leave pins 0 and 1 free; they are the link. |
| Mega 2560 | Good for big panels. `Serial1`-`Serial3` free for debugging. |
| Pro Micro / Leonardo | Tick the **Micro/ProMicro/Leonardo_Device** box in FBAC. Can also be a joystick. Don't use `while (!Serial)`: the panel would stay dead until a PC opens the port. |
| ESP32 dev board | 3.3 V logic. Avoid GPIO 6-11 (flash); 34-39 are input-only. |
| ESP32-C3 / S3 on native USB | `Serial` only reaches the USB port with USB CDC On Boot enabled. PlatformIO: `build_flags = -DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=1`. If it won't connect, try the Leonardo box in FBAC. |

One FBAC app can serve several boards, each on its own COM port and tab.

## LEDs

- Each plain LED needs its own series resistor (220-470 Ω at 5 V). Stay under about 20 mA per pin and 200 mA in total on an ATmega; use a driver (ULN2803, TPIC6B595, MAX7219) for more or for 12 V lamps.
- WS2812: 300-500 Ω in the data line, a 5 V supply sized for the LED count (up to 60 mA each at full white), and a common ground. An ESP32's 3.3 V data line may need a level shifter.
- Call `FastLED.show()` only between library calls, and only when something changed. On AVR it turns interrupts off, which loses incoming serial bytes. Most WS2812 strips are `GRB`; if red and green are swapped, change the colour order.

## OLED displays

Use U8g2. `assets/ded_oled/ded_oled.ino` handles DED and PFL on both common sizes.

To get the library's fonts with **your own** display object, do this in order:

```cpp
#include <U8g2lib.h>
#define FBAC_FONT_U8G2
#include <FalconBMSArduinoConnector.h>
```

| Font | Use |
|---|---|
| `FalconDED_wide` (alias `SD1322_FONT`) | DED/PFL on 256x64 |
| `u8g2_font_FBAC_DED_FONT_5x8_tf` (alias `SD1306_FONT`) | DED/PFL on 128x64 |
| `fuelflow_u8g2` (alias `ffFont`) | large fuel flow digits |

The library also has ready-made objects: `FBAC_DED_1322` creates `u8g2_DED`, and `FBAC_FF_1306` or `FBAC_FF_1107` creates `u8g2_FuelFlow`. Their pins are fixed in `FBAC_Config.h`, so your own object is usually better. **`FBAC_DED_1309` and `FBAC_PFL_1309` create no object** (the line is commented out), so declare the display yourself, as the `ssd1309_*` examples do. (Those examples don't compile in 0.5.0, where the declaration is missing.)

Constructor choice:

- `_1_` or `_2_` buffers use little RAM and need the `firstPage()` / `nextPage()` loop. `_F_` needs 1 KB for 128x64 or 2 KB for 256x64, so never on Uno, Nano or Pro Micro. The page loop also works with `_F_`, so use it everywhere.
- Never request data inside the page loop. Fetch first, then draw, or the image can tear.
- Match the controller. SSD1306, SSD1309 and SH1106 look alike; a wrong choice gives snow or shifted columns.
- 24 DED characters in the 5x8 font are about 120 px wide, so 128 px is the minimum width.
- SSD1322 boards usually ship in 8-bit parallel mode and need resistor jumpers moved for 4-wire SPI.
- I2C pins: Uno/Nano A4 (SDA), A5 (SCL); Mega 20, 21; Pro Micro 2, 3; ESP32 21, 22.

## 7-segment displays

MAX7219 with LedControl, for example the backup UHF (after `getuhfFreq()`):

```cpp
long f = bms.uhfFreq;                      // 251000 = 251.000
for (int8_t pos = 0; pos < 6; pos++) {     // position 0 = rightmost digit
  lc.setDigit(0, pos, f % 10, pos == 3);   // decimal point after the MHz
  f /= 10;
}
```

Call `lc.shutdown(0, false)` and `lc.setIntensity(0, 8)` in `setup()`. Digit order depends on the wiring; many modules number from the right as here.

## Gauges

- **Servo:** `assets/servo_gauge/`. Power it from its own 5 V supply with a common ground.
- **Non-linear dials** (the F-16 RPM and FTIT gauges): interpolate through a small table of {value, angle} points instead of a single `map()`.
- **X27.168 steppers:** a non-blocking library such as SwitecX25; call its `update()` every loop and home it at start-up. Requests block for a few ms, so keep the poll rate low for smooth motion.
- `map()` works on integers. Scale small floats such as `speedBrake` first, or do the maths in float.

## Several Arduinos on one USB cable

Needs library 0.7.0 or newer (`FBAC_I2C.h`). Only the master is on USB; it relays each slave's requests to the PC. Examples: `I2C_Master`, `I2C_Slave_CautionPanel`, `I2C_Slave_Monitor` (wiring check).

- **Master:** `FBAC_I2C_Master slaves(bms);`, in `setup()` `slaves.begin(); slaves.addSlave(0x10);` (up to 8), and `slaves.update();` after `bms.update()` on every pass. Keep its loop under about 100 ms, because slave requests time out after 250 ms.
- **Slave:** a normal sketch with `FBAC_I2C_Slave i2cLink(0x10);`, `i2cLink.begin();` and `bms.begin(i2cLink);` in place of `Serial`. Don't name it `link`; that clashes on ESP32. The slave's `Serial` is free for debug prints, unlike on the master. `i2cLink.isMasterOnline()` tells a wiring fault from a missing PC.
- Switches on a slave work with `FBAC_VJoy` as on any board, if master and slaves all have library 0.8.0 or newer. They share the master's vJoy device, so use different button numbers. Example: `I2C_Slave_Switches`.
- Connect SDA, SCL and GND on all boards, with one pair of 4.7k pull-ups to 5 V. Use a level shifter between 3.3 V and 5 V boards.
- No I2C screen or expander on a slave's hardware I2C pins; use SPI there. On the master they can share the bus if the addresses differ.
- Tested in simulation with Unos only. An ESP32 as a slave is untested, so prefer it as the master.

## Troubleshooting

| Symptom | Check |
|---|---|
| Never connects | `Serial.begin()` missing from `setup()`, baud differs from FBAC, Serial Monitor open, wrong COM port, Leonardo box not ticked |
| Connects then drops | `Serial.print()` on the link, long `delay()`, slow drawing every loop |
| Connected, all zeros | Sim not running or not in the cockpit, or the value was never requested |
| One value stuck at 0 | Missing or wrong `get...()` for that field |
| Lamps lag | Too many requests per loop; use `checkAllLights()` and poll timers |
| Random resets or garbage on Uno | Out of RAM; use a `_1_` display buffer |
| `u8g2_DED was not declared` | `#define` below the include, or a 1309 define |
| `multiple definition of u8g2_...` | Library included from more than one source file |
| `redeclared as different kind of symbol` | A sketch name clashes with a library enum value |
| vJoy buttons do nothing | No vJoy device picked on the board's tab in FBAC, FBAC too old to have that list, or the device has too few buttons in Configure vJoy |
| Upload fails, port busy | Disconnect FBAC first |

If the cause isn't clear, load a sketch that only shows `isConnected()` on the onboard LED. That separates link problems from panel problems.
