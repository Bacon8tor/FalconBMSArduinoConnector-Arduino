# API reference

Checked against library 0.6.0. Names are case-sensitive and exact.

- [Core](#core)
- [Lamps](#lamps): LightBits 1-3, blink, ECM
- [Values](#values): engine, fuel, navigation, radios
- [Text displays](#text-displays): DED and PFL
- [Inputs](#inputs): buttons and axes through vJoy
- [Version differences](#version-differences)

## Core

| Call | Purpose |
|---|---|
| `begin(Stream &serial = Serial)` | Choose the port. Call `Serial.begin(baud)` yourself first. |
| `update()` | Handshake, keep-alive, reconnect. Every `loop()`. |
| `isConnected()` | Link to the PC app is up. Doesn't mean the sim is running. |
| `getSimStatus()` then `isIn3D()` | Player is in the 3D cockpit. |
| `setRequestTimeout(ms)` | Reply timeout, default 250. **0.6+** |
| `protocolVersion` | 0 unknown, 1 legacy, 2 current. **0.6+** |

## Lamps

`checkAllLights()` refreshes everything in this section. To refresh one group: `getLightBits(1)`, `getLightBits(2)`, `getLightBits(3)`, `getblinkBits()`, `getECMBits()`. All `is...()` return `bool`.

### LightBits 1: `getLightBits(1)`

| Area | Getters |
|---|---|
| Glareshield / warning | `isMasterCaution` `isTF` `isOxyBrow` `isEngFire` `isHyd` `isFlcs` `isFlcsABCD` `isCan` `isTLConfig` |
| AOA indexer | `isAOAAbove` `isAOAOn` `isAOABelow` |
| Refuel / NWS indexer | `isRefuelRDY` `isRefuelAR` `isRefuelDSC` |
| Caution panel | `isFltControlSys` `isLEFlaps` `isEngineFault` `isOverheat` `isFuelLow` `isAvionics` `isRadarAlt` `isIFF` `isECM` `isHook` `isNWSFail` `isCabinPress` `isEquipHot` `isConfig` |
| Other | `isOnGround` `isAutoPilotOn` `isTFRSTBY` |

`isAllLampBitsOn()` is true during the lamp test. Mapped lamps light in the test anyway; use this for panel positions that have no signal.

### LightBits 2: `getLightBits(2)`

| Area | Getters |
|---|---|
| RWR (threat warning prime) | `isHandOff` `isLaunch` `isPriMode` `isNaval` `isUnk` `isTgtSep` |
| RWR (aux) | `isAuxSrch` `isAuxAct` `isAuxLow` `isAuxPwr` |
| CMDS | `isGo` `isNoGo` `isDegr` `isRdy` `isChaffLo` `isFlareLo` |
| ECM | `isEcmPwr` `isEcmFail` |
| Caution panel | `isFwdFuelLow` `isAftFuelLow` `isSEC` `isOxyLow` `isProbeHeat` `isSeatArm` `isBUC` `isFuelOilHot` `isAntiSkid` |
| Engine start / other | `isEPUOn` `isJFSOn` `isTFREngaged` `isGearHandle` (red light in handle) `isEngine` |

### LightBits 3: `getLightBits(3)`

| Area | Getters |
|---|---|
| ELEC panel | `isFlcsPmg` `isMainGen` `isStbyGen` `isEpuGen` `isEpuPmg` `isToFlcs` `isFlcsRly` `isBatFail` |
| EPU panel | `isHydrazine` `isAir` |
| Caution panel | `isElecFault` `isLefFault` `isCadc` `isATFNotEngaged` `isInletIcing` |
| FLCS / test panel | `isFlcsBitRun` `isFlcsBitFail` `isDbuWarn` `isSysTest` |
| Gear (greens) | `isNoseGearDown` `isLeftGearDown` `isRightGearDown` |
| State | `isParkBrakeOn` `isPowerOff` `isSpeedBrake` `isMCAnnounced` `isOnGround3` `isMLGWOW` `isNLGWOW` |

There is no getter for the EEC or NUCLEAR caution lamps.

### Blink bits: `getblinkBits()`

`isOuterMarkerBlinking` `isMiddleMarkerBlinking` `isProbeHeatBlinking` `isAuxSrchBlinking` `isLaunchBlinking` `isPriModeBlinking` `isUnkBlinking` `isElecFaultBlinking` `isOxyBrowBlinking` `isEPUOnBlinking` `isJFSOnSlowBlinking` `isJFSOnFastBlinking` `isECMOperBlinking`

The library's headers mark Elec Fault, Oxy Brow and EPU On blinking as not working in BMS yet.

### ECM: `getECMBits()`

`getECMStatus(i)` for program button `i`:

| Value | Button | Lit |
|---|---|---|
| 0 | not pressed | none |
| 1 | not pressed | all |
| 2 | pressed | none |
| 3 | pressed | Standby |
| 4 | pressed | Active |
| 5 | pressed | Transmit |
| 6 | pressed | Fail |
| 7 | pressed | all |

`i` is 0-4 in 0.6 and 0-3 in 0.5. When switching on this, give every `case` its own `break`. The `ECM_Lights_FastLED` example in 0.5.0 lacks one after `case 1`, so "all lit" shows as off.

### Panel lighting

| Request | Read | Values |
|---|---|---|
| `getInstrLight()` | `getInstrLightStatus()` | 0 off, 1 dim, 2 bright |
| `getFloodConsole()` | `getFloodConsoleStatus()` | 0-6 |

## Values

Call the request, then read the field. Units are those the PC app displays; rows marked † need checking, see below.

| Request | Field | Type | Unit |
|---|---|---|---|
| `getRPM()` | `rpm` | float | % |
| `getFTIT()` / `getFTIT2()` | `ftit` / `ftit2` | float | °C † |
| `getOilPressure()` / `getOilPressure2()` | `oilPress` / `oilPress2` | float | 0-100 |
| `getNozzlePos()` / `getNozzlePos2()` | `nozzlePos` / `nozzlePos2` | float | open fraction or % † |
| `getHYDPress()` | `hydPressA`, `hydPressB` | float | psi (2 requests) |
| `getFuelFlow()` | `fuelFlow` | float | lb/hr |
| `getinternalFuel()` | `internalFuel` | float | lb |
| `getexternalFuel()` | `externalFuel` | float | lb |
| `gettotalFuel()` | `totalFuel` | float | lb |
| `getfwd()` | `fwd` | float | lb † |
| `getaft()` | `aft` | float | lb † |
| `getEPUFuel()` | `epuFuel` | float | % |
| `getCabinAlt()` | `cabinAlt` | float | ft |
| `getKIAS()` | `kias` | float | knots |
| `getSpeedBrake()` | `speedBrake` | float | 0.0-1.0 |
| `getChaffFlareCount()` | `chaffCount`, `flareCount` | float | count (2 requests) |
| `getCMDSMode()` | `cmdsMode` | int32_t | 0 OFF, 1 STBY, 2 MAN, 3 SEMI, 4 AUTO, 5 BYP |
| `getuhfPreset()` | `uhfPreset` | int32_t | channel |
| `getuhfFreq()` | `uhfFreq` | int32_t | kHz: 251000 is 251.000 |
| `getIFFMode1Digit1()` / `getIFFMode1Digit2()` | `IFFMode1Digit1` / `IFFMode1Digit2` | int | digit |
| `getIFFMode3Digit1()` / `getIFFMode3Digit2()` | `IFFMode3Digit1` / `IFFMode3Digit2` | int | digit |
| `getdesiredCourse()` | `desiredCourse` | float | degrees |
| `getcourseDeviation()` | `courseDeviation` | float | degrees |
| `getdistanceToBeacon()` | **`distanceToBearing`** | float | nm |
| `getbearingToBeacon()` | **`bearingToBearing`** | float | degrees |

† The scale of these isn't confirmed, and could differ between BMS and DCS. Put the full-scale value in a named constant and ask the user to compare one reading with the cockpit gauge.

Before a signal's first reply its field is 0. Negative or oversized values can occur, so `constrain()` before driving hardware. On AVR, `snprintf` has no `%f`; use `dtostrf` or convert to an integer. `int` is 16-bit there, so use `long`/`%ld` for `uhfFreq` and fuel.

**Not available:** altitude, heading, pitch/roll, Mach, G, AOA angle, gear position, bingo fuel, TACAN channel and main (UFC) radio. If asked for one, say so instead of inventing a getter. Some appear as text on the DED.

## Text displays

| Request | Buffer |
|---|---|
| `getDED()` | `dedLines[5][27]` |
| `getPFL()` | `pflLines[5][27]` |

Five lines of 24 characters, null-terminated. The PC encodes inverse video as other characters: inverse letters arrive as lowercase, inverse symbols as codes above 127, and the selection arrows as `@`. So draw them with the library's fonts, which contain those glyphs. A stock font shows lowercase letters and gaps instead. Never use `toupper()` or trim the lines; it loses the inverse text or alignment.

## Inputs

Library **0.8+**, in its own header: `#include <FBAC_VJoy.h>`, then `FBAC_VJoy vjoy(bms);`.

| Call | Purpose |
|---|---|
| `setButton(button, pressed)` | Button 1-128. Call every loop with the current state; contact bounce is handled. |
| `pressButton(button)` | One timed press, for encoder clicks. Clicks are queued. Not for a button that also uses `setButton`. Not from an interrupt. |
| `setAxis(axis, value, max)` | `FBAC_AXIS_X` `_Y` `_Z` `_RX` `_RY` `_RZ` `_SLIDER1` `_SLIDER2`. `max` defaults to the `analogRead` maximum (1023, ESP32 4095). |
| `update()` | Sends changes. Every `loop()`, after `bms.update()`. |
| `isReady()` | The PC feeds vJoy with this board's inputs. |
| `status()` | Why not: `INPUTS_OFF` (no device picked in FBAC, or FBAC too old), `INPUTS_NO_VJOY`, `INPUTS_NO_DEVICE`. |

## Version differences

Check `version=` in the installed `library.properties`.

| | 0.5.0 | 0.6.0 |
|---|---|---|
| `setRequestTimeout`, `protocolVersion` | missing (compile error) | present |
| `checkAllLights()` | 5 requests | 1 request with a protocol v2 PC app |
| ECM programs | 4 | 5 |
| Silent PC | up to 3 s stall per request | 250 ms |
| `fwd`, `aft`, `totalFuel`, course and beacon values | sometimes corrupt | fixed |
| `isAllLampBitsOn()` | unreliable; use the lamps themselves | works |
| Idle link | drops after 3 s | kept alive |

The templates avoid 0.6-only calls, so they work with both.

Under DCS (F-16C only), the PFL and blink bits are not available, and weight-on-wheels, parking brake, autopilot, TFR standby, speed brake and LEF fault lamps stay dark.
