# FBAC web flasher

A web page that puts a ready-made panel program on an Arduino or ESP32: pick the
board, add the hardware, choose the pins, click **Flash board**. It is separate
from the Arduino library; nothing here changes how you write your own sketches.

It's online at https://bacon8tor.github.io/FalconBMSArduinoConnector-Arduino/, and
updates when a change here reaches `main` (`.github/workflows/web-flasher.yml`).

## Try it on your computer

```
node serve.mjs
```

Open http://localhost:8080 in Chrome or Edge on a computer. Flashing needs a web
address, so opening `index.html` as a file only shows the pin picker.

## DEDuino

**Set up for DEDuino** fills in the parts of [DEDuino](https://github.com/uriba107/deduino):
its 256x64 SSD1322 DED, fuel flow screen and I2C indexer board. On an Uno the pins
match the DEDuino shield. This is the FBAC program running on DEDuino's hardware, so
it needs the FBAC PC app, not the DEDuino one. DEDuino's Micro and Due boards, caution
panel, glareshield and older SPI lights aren't supported.

## What's here

| File | What it does |
|---|---|
| `index.html` | The page |
| `flash.js` | Packs the settings and writes them to the board with the firmware |
| `firmware/` | The panel program (PlatformIO). The settings format is described in `src/main.cpp` |
| `bin/` | Built firmware the page loads |
| `vendor/` | [esptool-js](https://github.com/espressif/esptool-js) 0.8.1, Apache 2.0 |
| `test/` | Tests that flash and run simulated boards |

Adding a light or gauge means adding it to `index.html` and `firmware/src/main.cpp`
in the same order. Then rebuild and test:

```
pio run -d firmware
npm install --no-save avr8js
node test/check.mjs
```
