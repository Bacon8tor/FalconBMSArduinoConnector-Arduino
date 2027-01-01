# FalconBMSArduinoConnector (Arduino Library)

**FalconBMSArduinoConnector** is an Arduino library that allows you to connect your microcontroller to a PC running Falcon BMS via a serial interface. It provides easy access to cockpit data such as LightBits, LightBits2, LightBits3, DED lines and other Flight Data.

This library is part of a larger ecosystem allowing home cockpit builders and simulation enthusiasts to bring Falcon BMS data into real-world hardware like LEDs, displays, or gauges.

## PC APP Release 
The PC Companion App's Latest Release can be found here. [Latest Release](https://github.com/Bacon8tor/FalconBMSArduinoConnector/releases)
## Features

* Serial communication with Falcon BMS via custom PC tool
* Read status of LightBits, LightBits2, and LightBits3 (e.g., Master Caution, Fuel Low, etc.)
* Retrieve DED lines (Data Entry Display)
* Connection status detection
* Several Arduinos on one USB cable (I2C master and slaves)
* Buttons, switches and pots on any board, through [vJoy](#buttons-and-switches)

## Flash without coding (test version)
Don't want to write a sketch? Use the [web flasher](https://bacon8tor.github.io/FalconBMSArduinoConnector-Arduino/): choose your board, add your hardware and pins, then click **Flash board**. It works in Chrome or Edge on a computer, with no PlatformIO or VS Code needed.

Have [DEDuino](https://github.com/uriba107/deduino) hardware? Click **Set up for DEDuino** to fill in its DED, fuel flow screen and indexer lights. On an Uno, the pins match the DEDuino shield. It runs with the FBAC PC app, not the DEDuino one.

So far only the Arduino Uno has been tested on a real board. Nano and Mega have only been tested in simulation, and ESP32 flashing hasn't been tested yet. The DEDuino screens have only been tested in simulation.

To write your own code, follow the steps below.

## Installation


### Platformio (RECOMMENDED)
1. Download or clone this repository [FBAC_Example](https://github.com/Bacon8tor/FBAC_PIO_Example)
2. Copy or Open one of the included example sketches

### Arduino IDE or Arduino Cloud
1. Download the latest release 
2. Upload to IDE 
3. Create Sketch or load example


```cpp
#include <FalconBMSArduinoConnector.h>
```

## Claude Skill (AI-assisted sketches)

[`skills/falcon-bms-arduino`](skills/falcon-bms-arduino) is a skill that teaches Claude how to use this library, so you can ask for things like *"make a caution panel with 32 WS2812 LEDs on a Nano"* and get a sketch, a wiring table and connection steps.

* **Claude Code:** copy the `falcon-bms-arduino` folder into `~/.claude/skills/` (all projects) or `.claude/skills/` inside your project.
* **Claude app:** zip the `falcon-bms-arduino` folder and upload it where you manage your skills.

Then describe your panel: board, parts and which cockpit signals you want. Always check the wiring and pins against your own hardware before powering it up.

## Usage

### Initialization

```cpp
FalconBMSArduinoConnector bms;

void setup() {
Serial.begin(115200);
  bms.begin(Serial); //Starts the Serial Connection
}

void loop() {
  bms.update(); //Updates BMS Data and Checks Serial Connection
  // Your code here
}
```

### Check Connection

```cpp
if (bms.isConnected()) {
  // Proceed with data access
}
```

### Access DED Lines

```cpp
bms.getDED();  // Request DED
```

### LightBits Example

```cpp
bms.getLightBits(1); // checks LightBits
if (bms.isMasterCaution()) {
  digitalWrite(ledPin, HIGH);
}
```
### ECM Example 

```cpp
bms.getECMBits();
//Go Over Every Button 
for(int i =0; i < 4;i++){
        switch(bms.getECMStatus(i))
        {
            //unpressed no lit
            case 0:
                //turn all leds off
            break;
            //unpress all lit 
            case 1:
                //turn all leds on
            break;
            //pressed no lit 
            case 2:
                //turn all leds off
            break;
            //pressed standy
            case 3:
                //turn standby led on 
            break;
            // pressed active
            case 4:
                //turn active led on 
            break;
            //pressed transmit
            case 5:
                //turn on transmit led 
            break;
            //pressed fail 
            case 6:
                //turn on fail led 
            break;
            //Pressed all lit
            case 7:
                //turn all leds on 
            break;
            default:
               //default off
            break;
        }
        
    }
```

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

Full example: [`VJoy_Inputs`](FalconBMSArduinoConnector/lib/FalconBMSArduinoConnector/examples/VJoy_Inputs/VJoy_Inputs.ino), with a button, a switch, a rotary encoder and a pot.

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

---

## Class API Reference


```cpp
void checkAllLights();
void getLightBits(int lb);
void getblinkBits();
void getDED();
void getFuelFlow();
void getPFL();
void getChaffFlareCount();
void getECMBits();
int getECMStatus(int ecmLight);
void getOilPressure();
void getOilPressure2();
void getNozzlePos();
void getNozzlePos2();
void getFTIT();
void getFTIT2();
void getCabinAlt();
void getKIAS();
void getinternalFuel();
void getexternalFuel();
void getEPUFuel();
void getHYDPress();
```


### DED and PFL

```cpp
char dedLines[5][27];
char pflLines[5][27];
```

### Fuel

```cpp
float fuelFlow;
float internalFuel;
float externalFuel;
float epuFuel;
```

### Chaff / Flare

```cpp
float chaffCount;
float flareCount;
```

### RPM

```cpp
float rpm;
```

### ECM

```cpp
uint32_t ecm[5];
```

### Oil Pressure

```cpp
float oilPress;
float oilPress2;
```

### Nozzle Position

```cpp
float nozzlePos;
float nozzlePos2;
```

### FTIT (Fan Turbine Inlet Temperature)

```cpp
float ftit;
float ftit2;
```

### Cabin Altitude

```cpp
float cabinAlt;
```

### Airspeed

```cpp
float kias;
```

### Hydraulic Pressure

```cpp
float hydPressA;
float hydPressB;
```
### In3d

```cpp
bool isIn3D();
```

### Inputs (`FBAC_VJoy.h`)

```cpp
void setButton(uint8_t button, bool pressed);
void pressButton(uint8_t button);
void setAxis(FbacAxis axis, long value, long max = FBAC_ANALOG_MAX);
void update();
bool isReady();
FbacInputStatus status();
```

## How It Works

This library listens for incoming serial data in the Falcon BMS shared memory format. A corresponding PC app should send LightBits/DED/FlightData packets over serial. The Arduino then parses and stores relevant data in memory-accessible variables and methods.

* Call `bms.update()` inside `loop()` to verify connection status.
* In your loop you will wan tto check `bms.isConnected()` this will return `true` or `false`, after this evulates true we start sending commands.
* Data Call: Make a data call like `bms.checkAllLights();` or `bms.getDED()` this is spilt up, to not call unneccessary data, call what you need. 
* Ensure your PC-side application is sending compatible packets

## Serial Protocol (v2)

115200 baud by default, 8N1, no flow control. The Arduino asks and the PC answers.

* **Handshake:** the PC sends `0xA5` every 250 ms (for up to 4 s) until the Arduino replies `0x5A`. The retries cover boards that reset when the port opens (Uno/Nano).
* **Request:** the Arduino sends a single command byte (table below).
* **Request with data:** only `0x45`. It is sent as `[0x45][len][payload...][checksum]`, with the checksum calculated as in a response. See [Inputs](#inputs-0x45).
* **Response:** the PC sends `[0xAA][type][len][data...][checksum]`. `type` equals the command, multi-byte values are little-endian, and `checksum = (type + len + sum(data)) & 0xFF`.
* **Unknown command:** the PC replies with type `0x00`.
* **No BMS data:** the PC still replies, with the correct type and length and all bytes zero.
* **Version check:** after the handshake the library sends `0x43` once. An older PC app answers `0x00`, so the library falls back to protocol v1 and requests lights one word at a time.
* **Timeouts:** each request waits up to 250 ms (`bms.setRequestTimeout(ms)` to change). After 5 failed requests in a row, `isConnected()` turns false. The library then pings (`0x0F`) once a second to reconnect, and also answers a new handshake.
* Don't `Serial.print()` debug output on the port the PC app uses. The PC reads those bytes as commands.

| Cmd  | Description                       | Arduino field                    | Payload               |
| ---- | --------------------------------- | -------------------------------- | --------------------- |
| 0x01 | LightBits                         | `isMasterCaution()` …            | `uint32_t`            |
| 0x02 | LightBits2                        | `isHandOff()` …                  | `uint32_t`            |
| 0x03 | LightBits3                        | `isFlcsPmg()` …                  | `uint32_t`            |
| 0x04 | BlinkBits                         | `is…Blinking()`                  | `uint32_t`            |
| 0x05 | DED Lines (normalized)            | `dedLines[5]`                    | 5 × 24 chars          |
| 0x06 | Fuel Flow                         | `fuelFlow`                       | `float`               |
| 0x07 | Instrument Light Level            | `getInstrLightStatus()`          | `uint8_t`             |
| 0x08 | PFL Lines (normalized)            | `pflLines[5]`                    | 5 × 24 chars          |
| 0x09 | Chaff Count                       | `chaffCount`                     | `float`               |
| 0x0F | Ping                              | –                                | `0xAB`                |
| 0x10 | Flare Count                       | `flareCount`                     | `float`               |
| 0x11 | Flood Console Brightness          | `getFloodConsoleStatus()`        | `uint8_t` (0-6)       |
| 0x12 | RPM                               | `rpm`                            | `float`               |
| 0x13 | ECM Bits                          | `ecm[5]`, `getECMStatus(i)`      | 5 × `uint32_t`        |
| 0x14 | Oil Pressure 1                    | `oilPress`                       | `float`               |
| 0x15 | Oil Pressure 2                    | `oilPress2`                      | `float`               |
| 0x16 | Nozzle Position 1                 | `nozzlePos`                      | `float`               |
| 0x17 | Nozzle Position 2                 | `nozzlePos2`                     | `float`               |
| 0x18 | FTIT 1                            | `ftit`                           | `float`               |
| 0x19 | FTIT 2                            | `ftit2`                          | `float`               |
| 0x20 | Cabin Altitude                    | `cabinAlt`                       | `float`               |
| 0x21 | KIAS (Speed)                      | `kias`                           | `float`               |
| 0x22 | Internal Fuel                     | `internalFuel`                   | `float`               |
| 0x23 | External Fuel                     | `externalFuel`                   | `float`               |
| 0x24 | EPU Fuel                          | `epuFuel`                        | `float`               |
| 0x25 | Hydraulic Pressure A              | `hydPressA`                      | `float`               |
| 0x26 | Hydraulic Pressure B              | `hydPressB`                      | `float`               |
| 0x27 | CMDS Mode                         | `cmdsMode`                       | `int32_t`             |
| 0x28 | UHF Preset                        | `uhfPreset`                      | `int32_t`             |
| 0x29 | UHF Frequency                     | `uhfFreq`                        | `int32_t`             |
| 0x30 | Speed Brake                       | `speedBrake`                     | `float`               |
| 0x31 | IFF Mode 1 Digit 1                | `IFFMode1Digit1`                 | `uint8_t`             |
| 0x32 | IFF Mode 1 Digit 2                | `IFFMode1Digit2`                 | `uint8_t`             |
| 0x33 | IFF Mode 3A Digit 1               | `IFFMode3Digit1`                 | `uint8_t`             |
| 0x34 | IFF Mode 3A Digit 2               | `IFFMode3Digit2`                 | `uint8_t`             |
| 0x35 | Fuel FWD                          | `fwd`                            | `float`               |
| 0x36 | Fuel AFT                          | `aft`                            | `float`               |
| 0x37 | Fuel Total                        | `totalFuel`                      | `float`               |
| 0x38 | Desired Course                    | `desiredCourse`                  | `float`               |
| 0x39 | Course Deviation                  | `courseDeviation`                | `float`               |
| 0x40 | Distance To Beacon                | `distanceToBearing`              | `float`               |
| 0x41 | Bearing To Beacon                 | `bearingToBearing`               | `float`               |
| 0x42 | Sim Status (bit 0 = in 3D)        | `simStatus`, `isIn3D()`          | `uint32_t`            |
| 0x43 | Protocol Version *(v2)*           | `protocolVersion`                | `[version, flags]`    |
| 0x44 | All Lights *(v2)*                 | used by `checkAllLights()`       | 4 × `uint32_t` (LightBits, LightBits2, LightBits3, BlinkBits) + 5 × `uint32_t` ECM |
| 0x45 | Inputs for vJoy                   | `FBAC_VJoy`                      | status `uint8_t`      |

### Inputs (0x45)

The Arduino may only send this if bit 0 of the flags in the `0x43` reply is set. Older PC apps send 0 there and would take the payload for commands.

Payload: `[source][buttonBytes][axisMask][buttons...][axes...]`, 35 bytes at most.

* `source`: 0 for the board on USB, or the I2C address of a slave behind it.
* `buttons`: `buttonBytes` (0-16) bytes, button 1 is bit 0 of the first.
* `axes`: a `uint16_t` from 0 to 32767 for every bit set in `axisMask` (bit 0 = X, then Y, Z, RX, RY, RZ, slider 1, slider 2).

It always carries the complete state. The library sends it on every change and every 500 ms. The PC releases a source's buttons after 3 s without one.

Status in the reply: 0 no vJoy device selected, 1 OK, 2 vJoy not installed or disabled, 3 device missing or in use, 0xFF frame damaged, send it again.

The command IDs are defined in `FBAC_Commands.h` (Arduino) and in the `FbacCommand` enum in `ArduinoConnector.cs` (PC). Keep both in sync.

## Credits

Created by [Bacon8tor](https://github.com/Bacon8tor)

[![Buy Me A Coffee](https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png)](https://buymeacoffee.com/bacon8tor)

Contributions welcome! Feel free to fork and submit PRs or issues.
