---
name: falcon-bms-arduino
description: Write, wire and debug Arduino/ESP32 sketches that use the FalconBMSArduinoConnector (FBAC) library to drive home-cockpit hardware from Falcon BMS (or DCS F-16C through the FBAC PC app). Use whenever someone wants microcontroller code for an F-16 simpit or cockpit panel, such as a caution panel, Master Caution light, DED or PFL OLED, fuel flow display, RPM/FTIT/oil/hydraulic gauge, RWR or ECM lights, gear lights, UHF or IFF readout, chaff/flare counter, or a switch, button, encoder or pot panel that controls the sim. Also use when a sketch includes FalconBMSArduinoConnector.h, or when FBAC won't connect, compile or update, even if the user never names the library.
---

# Falcon BMS Arduino projects

FalconBMSArduinoConnector lets a sketch ask a Windows PC app (FBAC) for cockpit data over USB serial. The Arduino sends a request, the PC answers, and the sketch puts the value on LEDs, displays or gauges.

Since library 0.8.0 the board can also send buttons and axes back, through vJoy on the PC. See "Switches and buttons" below.

## Workflow

1. **Get the hardware facts.** You need the board, the parts (including the display controller chip and I2C/SPI), and the signals to show. If the user already gave these, start. If something is missing, ask once, briefly. If a sensible assumption works, make it and put it in the pin constants at the top of the sketch.
2. **Start from a template** in `assets/`. All of them have been compiled for Uno, Mega, Pro Micro and ESP32.

   | Project | Template |
   |---|---|
   | LEDs on pins, with blinking | `assets/lamp_leds/lamp_leds.ino` |
   | WS2812 / NeoPixel panel | `assets/ws2812_caution_panel/ws2812_caution_panel.ino` |
   | DED or PFL on an OLED | `assets/ded_oled/ded_oled.ino` |
   | Servo needle gauge | `assets/servo_gauge/servo_gauge.ino` |

3. **Look up every name** in `references/api.md` before using it. Capitalisation is irregular (`getRPM`, `getfwd`, `gettotalFuel`, `getblinkBits`), and some fields don't match their getter: `getbearingToBeacon()` fills `bearingToBearing`. If the library is installed locally, its `FalconBMSArduinoConnector.h` is the final authority.
4. **Read `references/hardware.md`** for displays, 7-segment, ESP32-C3/S3, Pro Micro, several Arduinos on one USB cable (I2C master/slave), PlatformIO setup or connection trouble.
5. **Compile it** if `pio` or `arduino-cli` is available. Otherwise say it hasn't been compiled.
6. **Deliver** the sketch, a pin/wiring table, the extra libraries to install, and how to connect (below).

## The core pattern

```cpp
#include <FalconBMSArduinoConnector.h>

FalconBMSArduinoConnector bms;          // global, so its fields start at zero

void setup() {
  Serial.begin(115200);                 // bms.begin() does NOT open the port
  bms.begin(Serial);
}

void loop() {
  bms.update();                         // every pass: handshake and reconnect

  if (!bms.isConnected()) {
    // blank the outputs
    return;
  }

  static unsigned long lastPoll = 0;
  if (millis() - lastPoll >= 50) {
    lastPoll = millis();
    bms.checkAllLights();               // 1. request
    digitalWrite(5, bms.isMasterCaution());  // 2. then read
  }
}
```

## Rules that prevent the usual bugs

- **Request, then read.** `isXxx()` and fields such as `bms.rpm` only return the last value received. Without the matching `get...()` or `checkAllLights()` they stay at zero forever.
- **Nothing else may write to the link's serial port.** The PC app treats each byte as a command, so a debug `Serial.print()` breaks the link. Debug on an LED, a display, or a second port (`Serial1` on Mega, Pro Micro and ESP32). The Serial Monitor also can't share the COM port with FBAC.
- **No long `delay()` in `loop()`.** It stalls the handshake and makes lamps lag. Use `millis()` timers.
- **Request only what the project shows, at a sensible rate.** Each request blocks until its reply arrives, up to 250 ms if the PC is silent. Lamps at 20 Hz, DED/PFL at 5-10 Hz and gauges at 10-20 Hz are plenty. Use one `checkAllLights()` for lamps; it also covers blink bits and ECM.
- **Keep polling at least once a second.** Library 0.5 drops the link after 3 s without a reply.
- **Blank outputs when disconnected.** Getters don't report failure and fields keep their old values, so a stale warning light would otherwise stay lit.
- **Blinking is the sketch's job.** A `...Blinking()` getter means "this lamp should be flashing now"; it does not toggle. Combine it with the lamp's own getter and a `millis()` phase, as `lamp_leds.ino` does.
- **Avoid the library's global names.** Its headers define unscoped enum values including `ECM`, `IFF`, `CAN`, `HYD`, `FLCS`, `CONFIG`, `ENGINE`, `SEC`, `BUC`, `Hook`, `Launch`, `Go`, `Rdy`, `Air`, `Unk`, `Naval`, `Cadc` and `SpeedBrake`. Reusing one as a variable gives confusing "redeclared" errors. Prefix pins: `PIN_HOOK`.
- **Include the library from one source file only.** Its config header can define display objects, which causes duplicate-symbol link errors otherwise.
- **`FBAC_...` defines go above the include**, or they do nothing.
- **All zeros while connected is normal** when the sim isn't running or the player isn't in the jet. Use `getSimStatus()` then `isIn3D()` to tell that apart.

## Switches and buttons

There are two ways. Both end with the user binding joystick buttons in BMS.

- **vJoy, on any board** (library 0.8.0 or newer): `#include <FBAC_VJoy.h>`, `FBAC_VJoy vjoy(bms);`, then `vjoy.setButton(...)` and `vjoy.update()` every loop. The FBAC app feeds a vJoy virtual joystick. Use this for Uno, Nano, Mega, ESP32 and I2C slaves. Start from the `VJoy_Inputs` example; calls are in `references/api.md`. The user must install vJoy, give the device enough buttons in Configure vJoy (it starts with 8), and pick the device on the board's tab in FBAC.
- **USB joystick, on boards with native USB**: Pro Micro or Leonardo with the `Joystick` library (MHeironimus), or an ESP32-S2/S3 with a USB HID library. Needs nothing on the PC. It runs next to FBAC on `Serial`; see `Full_ICP_WITH_DED`.

Read encoders in an interrupt, as `VJoy_Inputs` does: every request to the PC blocks the loop for a few milliseconds, and polling would miss steps.

## Telling the user how to connect

1. Install the libraries and upload the sketch. FBAC must be disconnected during upload because it holds the COM port.
2. Close the Serial Monitor.
3. In the FBAC PC app ([releases](https://github.com/Bacon8tor/FalconBMSArduinoConnector/releases)), pick the board's COM port and the baud rate used in `Serial.begin()`. For Pro Micro/Leonardo, tick **Micro/ProMicro/Leonardo_Device**.
4. Connect, then enter the cockpit in the sim.

An easy first test is the cockpit lamp test (MAL & IND LTS), which should light every mapped caution lamp.
