// Firmware for the FBAC web flasher. It has no hardware settings of its own:
// the page writes them into a settings block when it flashes the board.
//
// Settings block:  "FBACcfg1" [length:u16] [crc16:u16] records...
// Record:          [type:u8] [length:u8] data
//   1 LED       [pin] [1 = common anode] [lamp]
//   2 PCF8574   [address] [lamp for P0..P7]           (LEDs lit when LOW)
//   3 WS2812    [pin] [brightness] then per LED [lamp] [colour]
//   4 servo     [pin] [gauge] [angle at low] [angle at high] [low:f32] [high:f32]
//   5 I2C screen [address] [chip] [0 = DED, 1 = PFL]
//   6 SPI screen [0 = SSD1322 256x64, 1 = SSD1306, 2 = SH1106] [0 = DED, 1 = PFL,
//                2 = fuel flow] [select] [A0/DC] [reset, 255 = none] [1 = upside down]
//                [clock] [data]                 (clock and data are for ESP32)
// Lamps are 0x80 + their number in LAMPS below, 0x80 = not used.
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#ifndef NO_SCREEN
#include <U8g2lib.h>
#define FBAC_FONT_U8G2
#endif
#ifndef NO_SERVO_OR_STRIP
#include <Adafruit_NeoPixel.h>
#ifdef ESP32
#include <ESP32Servo.h>
#else
#include <Servo.h>
#endif
#endif
#ifdef ESP32
#include <esp_partition.h>
#endif
#include <FalconBMSArduinoConnector.h>

#if defined(ESP32)
const uint16_t CFG_SIZE = 2048;
const uint8_t SERVO_LIMIT = 6, STRIP_LIMIT = 2;
#elif defined(__AVR_ATmega2560__)
const uint16_t CFG_SIZE = 1536;
const uint8_t SERVO_LIMIT = 12, STRIP_LIMIT = 4;
#else
const uint16_t CFG_SIZE = 512;
const uint8_t SERVO_LIMIT = 6, STRIP_LIMIT = 1;
#endif
#ifdef NO_I2C_SCREEN
const uint8_t SCREEN_LIMIT = 3;
#elif defined(NO_SPI_SCREEN)
const uint8_t SCREEN_LIMIT = 1;
#else
const uint8_t SCREEN_LIMIT = 4;
#endif
const uint8_t CFG_DATA = 12;

#ifdef ESP32
static uint8_t settings[CFG_SIZE];
static uint8_t cfg(uint16_t i) { return settings[i]; }
static void loadSettings()
{
  const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)0x40, "fbac");
  if (p)
    esp_partition_read(p, 0, settings, CFG_SIZE);
}
#else
extern const uint8_t settings[CFG_SIZE] PROGMEM;
const uint8_t settings[CFG_SIZE] PROGMEM __attribute__((used)) = {'F', 'B', 'A', 'C', 'c', 'f', 'g', '1'};
static uint8_t cfg(uint16_t i) { return pgm_read_byte(&settings[i]); }
static void loadSettings() {}
#endif

typedef FalconBMSArduinoConnector Bms;
typedef bool (Bms::*Getter)();
Bms bms;

// Same order as LAMPS in ../index.html. test/check.mjs compares the names.
const Getter LAMPS[] PROGMEM = {
    &Bms::isMasterCaution,   // Master Caution
    &Bms::isEngFire,         // Engine Fire
    &Bms::isHyd,             // HYD/Oil Press
    &Bms::isFlcs,            // FLCS
    &Bms::isCan,             // Canopy
    &Bms::isTLConfig,        // T/O Landing Config
    &Bms::isOxyBrow,         // Oxy Low (brow)
    &Bms::isTF,              // TF Fail
    &Bms::isFltControlSys,   // FLT Control Sys
    &Bms::isElecFault,       // Elec Sys
    &Bms::isProbeHeat,       // Probe Heat
    &Bms::isCadc,            // CADC
    &Bms::isConfig,          // Stores Config
    &Bms::isATFNotEngaged,   // ATF Not Engaged
    &Bms::isFwdFuelLow,      // Fwd Fuel Low
    &Bms::isAftFuelLow,      // Aft Fuel Low
    &Bms::isEngineFault,     // Engine Fault
    &Bms::isSEC,             // SEC
    &Bms::isFuelOilHot,      // Fuel Oil Hot
    &Bms::isInletIcing,      // Inlet Icing
    &Bms::isOverheat,        // Overheat
    &Bms::isBUC,             // BUC
    &Bms::isAvionics,        // Avionics Fault
    &Bms::isEquipHot,        // Equip Hot
    &Bms::isRadarAlt,        // Radar Alt
    &Bms::isIFF,             // IFF
    &Bms::isSeatArm,         // Seat Not Armed
    &Bms::isNWSFail,         // NWS Fail
    &Bms::isAntiSkid,        // Anti Skid
    &Bms::isHook,            // Hook
    &Bms::isOxyLow,          // Oxy Low
    &Bms::isCabinPress,      // Cabin Press
    &Bms::isAOAAbove,        // AOA Above
    &Bms::isAOAOn,           // AOA On Speed
    &Bms::isAOABelow,        // AOA Below
    &Bms::isRefuelRDY,       // Refuel RDY
    &Bms::isRefuelAR,        // Refuel AR/NWS
    &Bms::isRefuelDSC,       // Refuel DISC
    &Bms::isHandOff,         // Handoff
    &Bms::isLaunch,          // Missile Launch
    &Bms::isPriMode,         // Priority Mode
    &Bms::isNaval,           // Naval
    &Bms::isUnk,             // Unknown
    &Bms::isTgtSep,          // Target Sep
    &Bms::isAuxSrch,         // Aux Search
    &Bms::isAuxAct,          // Aux Activity
    &Bms::isAuxLow,          // Aux Low
    &Bms::isAuxPwr,          // Aux Power
    &Bms::isGo,              // CMDS Go
    &Bms::isNoGo,            // CMDS No Go
    &Bms::isRdy,             // Dispense Ready
    &Bms::isDegr,            // Auto Degraded
    &Bms::isChaffLo,         // Chaff Low
    &Bms::isFlareLo,         // Flare Low
    &Bms::isNoseGearDown,    // Nose Gear Down
    &Bms::isLeftGearDown,    // Left Gear Down
    &Bms::isRightGearDown,   // Right Gear Down
    &Bms::isGearHandle,      // Gear Handle
    &Bms::isFlcsPmg,         // FLCS PMG
    &Bms::isMainGen,         // Main Gen
    &Bms::isStbyGen,         // Standby Gen
    &Bms::isEpuGen,          // EPU Gen
    &Bms::isEpuPmg,          // EPU PMG
    &Bms::isToFlcs,          // To FLCS
    &Bms::isFlcsRly,         // FLCS Relay
    &Bms::isBatFail,         // Battery Fail
    &Bms::isEPUOn,           // EPU Run
    &Bms::isJFSOn,           // JFS Run
    &Bms::isHydrazine,       // Hydrazine
    &Bms::isAir,             // Air
};
const uint8_t LAMP_COUNT = sizeof(LAMPS) / sizeof(LAMPS[0]);

// BMS says when a lamp flashes; the panel does the flashing.
struct Blink
{
  Getter lamp, blinking;
  uint16_t halfPeriod;
};
const Blink BLINKS[] PROGMEM = {
    {&Bms::isProbeHeat, &Bms::isProbeHeatBlinking, 250},
    {&Bms::isAuxSrch, &Bms::isAuxSrchBlinking, 250},
    {&Bms::isLaunch, &Bms::isLaunchBlinking, 250},
    {&Bms::isPriMode, &Bms::isPriModeBlinking, 250},
    {&Bms::isUnk, &Bms::isUnkBlinking, 250},
    {&Bms::isElecFault, &Bms::isElecFaultBlinking, 250},
    {&Bms::isOxyBrow, &Bms::isOxyBrowBlinking, 250},
    {&Bms::isEPUOn, &Bms::isEPUOnBlinking, 250},
    {&Bms::isJFSOn, &Bms::isJFSOnFastBlinking, 125},
    {&Bms::isJFSOn, &Bms::isJFSOnSlowBlinking, 500},
};

const uint8_t COLOURS[][3] PROGMEM = {{255, 140, 0}, {255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};

enum Mode : uint8_t
{
  ALL_OFF,
  ALL_ON, // light test at power-up
  LIVE
};

static bool ready = false;
static uint16_t cfgEnd;
#ifndef NO_SERVO_OR_STRIP
static Servo servos[SERVO_LIMIT];
static Adafruit_NeoPixel *strips[STRIP_LIMIT];
#endif

static bool settingsOk()
{
  const uint16_t len = cfg(8) | cfg(9) << 8;
  if (cfg(0) != 'F' || cfg(7) != '1' || len == 0 || len > CFG_SIZE - CFG_DATA)
    return false;
  uint16_t crc = 0xFFFF; // CRC-16/CCITT-FALSE
  for (uint16_t i = 0; i < len; i++)
  {
    crc ^= (uint16_t)cfg(CFG_DATA + i) << 8;
    for (uint8_t b = 0; b < 8; b++)
      crc = crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1;
  }
  cfgEnd = CFG_DATA + len;
  return crc == (uint16_t)(cfg(10) | cfg(11) << 8);
}

static bool lampLit(uint8_t code, Mode mode)
{
  const uint8_t n = code & 0x7F;
  if (n == 0 || n > LAMP_COUNT || mode == ALL_OFF)
    return false;
  if (mode == ALL_ON)
    return true;
  Getter lamp;
  memcpy_P(&lamp, &LAMPS[n - 1], sizeof(lamp));
  if (!(bms.*lamp)())
    return false;
  for (uint8_t i = 0; i < sizeof(BLINKS) / sizeof(BLINKS[0]); i++)
  {
    Blink b;
    memcpy_P(&b, &BLINKS[i], sizeof(b));
    if (b.lamp == lamp && (bms.*b.blinking)())
      return (millis() / b.halfPeriod) % 2 == 0;
  }
  return true;
}

static void writeExpander(uint8_t addr, uint8_t value)
{
  Wire.beginTransmission(addr);
  Wire.write(value);
  Wire.endTransmission();
}

static void showLamps(Mode mode)
{
#ifndef NO_SERVO_OR_STRIP
  uint8_t strip = 0;
#endif
  for (uint16_t i = CFG_DATA; i < cfgEnd; i += 2 + cfg(i + 1))
  {
    const uint16_t d = i + 2;
    if (cfg(i) == 1)
      digitalWrite(cfg(d), lampLit(cfg(d + 2), mode) != (cfg(d + 1) == 1));
    else if (cfg(i) == 2)
    {
      uint8_t v = 0xFF;
      for (uint8_t p = 0; p < 8; p++)
        if (lampLit(cfg(d + 1 + p), mode))
          v &= ~(1 << p);
      writeExpander(cfg(d), v);
    }
#ifndef NO_SERVO_OR_STRIP
    else if (cfg(i) == 3 && strip < STRIP_LIMIT)
    {
      Adafruit_NeoPixel *s = strips[strip++];
      bool changed = false;
      for (uint8_t n = 0; n < s->numPixels(); n++)
      {
        uint32_t c = 0;
        if (lampLit(cfg(d + 2 + 2 * n), mode))
        {
          const uint8_t *rgb = COLOURS[cfg(d + 3 + 2 * n) % 5];
          const uint8_t bright = cfg(d + 1);
          for (uint8_t k = 0; k < 3; k++)
            c = c << 8 | (uint8_t)((uint16_t)pgm_read_byte(rgb + k) * bright / 255);
        }
        if (s->getPixelColor(n) != c)
        {
          s->setPixelColor(n, c);
          changed = true;
        }
      }
      if (changed) // sending blocks interrupts on AVR, so only when needed
        s->show();
    }
#endif
  }
}

#ifdef NO_SERVO_OR_STRIP
static void moveServos(uint8_t) {}
#else
static float readGauge(uint8_t g)
{
  switch (g)
  {
  case 0: bms.getRPM(); return bms.rpm;
  case 1: bms.getFTIT(); return bms.ftit;
  case 2: bms.getOilPressure(); return bms.oilPress;
  case 3: bms.getNozzlePos(); return bms.nozzlePos;
  case 4: bms.getFuelFlow(); return bms.fuelFlow;
  case 5: bms.getHYDPress(); return bms.hydPressA;
  case 6: bms.getHYDPress(); return bms.hydPressB;
  case 7: bms.getEPUFuel(); return bms.epuFuel;
  case 8: bms.getCabinAlt(); return bms.cabinAlt;
  case 9: bms.getKIAS(); return bms.kias;
  case 10: bms.getSpeedBrake(); return bms.speedBrake;
  }
  return 0;
}

static float cfgFloat(uint16_t i)
{
  float f;
  for (uint8_t k = 0; k < 4; k++)
    ((uint8_t *)&f)[k] = cfg(i + k);
  return f;
}

// at: 0 = low end, 1 = high end, 2 = live value
static void moveServos(uint8_t at)
{
  uint8_t n = 0;
  for (uint16_t i = CFG_DATA; i < cfgEnd && n < SERVO_LIMIT; i += 2 + cfg(i + 1))
  {
    if (cfg(i) != 4)
      continue;
    const uint16_t d = i + 2;
    float f = at;
    if (at == 2)
    {
      const float lo = cfgFloat(d + 4), hi = cfgFloat(d + 8);
      const float value = readGauge(cfg(d + 1));
      if (!bms.isConnected())
        return; // keep the last position
      f = hi == lo ? 0 : constrain((value - lo) / (hi - lo), 0.0f, 1.0f);
    }
    const int a0 = cfg(d + 2), a1 = cfg(d + 3);
    // Microseconds, so the needle moves in finer steps than 1 degree
    servos[n++].writeMicroseconds(544 + (int)((a0 + f * (a1 - a0)) * (2400 - 544) / 180));
  }
}
#endif

#ifdef NO_SCREEN
static void message(const char *) {}
static void showScreens(bool) {}
#else
// One display object and one page buffer serve every screen, to save memory.
// useScreen() points them at a screen; that sends nothing to it.
enum Show : uint8_t
{
  DED,
  PFL,
  FUEL_FLOW
};
struct Screen
{
  uint16_t at; // its settings
  uint16_t last; // what it shows now, to redraw only on change
};
static U8G2 oled;
static Screen screens[SCREEN_LIMIT];
static uint8_t screenCount = 0;
#ifdef NO_SPI_SCREEN
static uint8_t page[128];
#else
static uint8_t page[256];
#endif

static bool isSpi(const Screen &s) { return cfg(s.at - 2) == 6; }
static uint8_t shows(const Screen &s) { return cfg(s.at + (isSpi(s) ? 1 : 2)); }
static bool isWide(const Screen &s) { return isSpi(s) && cfg(s.at) == 0; }

static void useScreen(const Screen &s)
{
  u8g2_t *u = oled.getU8g2();
  u8x8_t *x = oled.getU8x8();
  const uint8_t chip = cfg(s.at + (isSpi(s) ? 0 : 1));
  (void)chip;
#ifndef NO_SPI_SCREEN
  if (isSpi(s))
  {
    if (chip == 0)
      u8g2_SetupDisplay(u, u8x8_d_ssd1322_nhd_256x64, u8x8_cad_011, u8x8_byte_arduino_hw_spi, u8x8_gpio_and_delay_arduino);
    else
      u8g2_SetupDisplay(u, chip == 1 ? u8x8_d_ssd1306_128x64_noname : u8x8_d_sh1106_128x64_noname, u8x8_cad_001, u8x8_byte_arduino_hw_spi, u8x8_gpio_and_delay_arduino);
    u8x8_SetPin_4Wire_HW_SPI(x, cfg(s.at + 2), cfg(s.at + 3), cfg(s.at + 4)); // reset 255 = not connected
    x->bus_clock = x->display_info->sck_clock_hz;
    u8g2_SetupBuffer(u, page, 1, u8g2_ll_hvline_vertical_top_lsb, cfg(s.at + 5) ? U8G2_R2 : U8G2_R0);
  }
#endif
#ifndef NO_I2C_SCREEN
  if (!isSpi(s))
  {
    u8g2_SetupDisplay(u, chip == 0 ? u8x8_d_ssd1306_128x64_noname : chip == 1 ? u8x8_d_ssd1309_128x64_noname0 : u8x8_d_sh1106_128x64_noname,
                      u8x8_cad_ssd13xx_fast_i2c, u8x8_byte_arduino_hw_i2c, u8x8_gpio_and_delay_arduino);
    u8x8_SetPin_HW_I2C(x, U8X8_PIN_NONE, U8X8_PIN_NONE, U8X8_PIN_NONE);
    x->bus_clock = x->display_info->i2c_bus_clock_100kHz * 100000UL;
    oled.setI2CAddress(cfg(s.at) << 1);
    u8g2_SetupBuffer(u, page, 1, u8g2_ll_hvline_vertical_top_lsb, U8G2_R0);
  }
#endif
#ifndef NO_SPI_SCREEN
  if (isWide(s))
    oled.setFont(FalconDED_wide);
  else
#endif
    oled.setFont(u8g2_font_FBAC_DED_FONT_5x8_tf);
}

static void addScreen(uint16_t at)
{
  if (screenCount >= SCREEN_LIMIT)
    return;
  Screen &s = screens[screenCount++];
  s.at = at;
  useScreen(s);
  oled.begin();
}

static void message(const char *text)
{
  for (uint8_t n = 0; n < screenCount; n++)
  {
    useScreen(screens[n]);
    const uint8_t x = (oled.getDisplayWidth() - oled.getStrWidth(text)) / 2;
    oled.firstPage();
    do
    {
      oled.drawStr(x, 36, text);
    } while (oled.nextPage());
  }
}

#ifndef NO_SPI_SCREEN
// Five digits like the real gauge: the hundreds roll, the last two stay 0.
static void drawFuelFlow(uint16_t tens)
{
  const uint8_t H = 31, MID = 32;
  const uint8_t hundreds = tens / 10 % 10;
  const int16_t roll = tens % 10 * 30 / 10;
  oled.setFont(fuelflow_u8g2);
  oled.setFontPosCenter();
  oled.firstPage();
  do
  {
    oled.drawGlyph(15, MID, '0' + tens / 1000 % 10);
    oled.drawGlyph(36, MID, '0' + tens / 100 % 10);
    for (int8_t k = -1; k <= 2; k++)
      oled.drawGlyph(57, MID - k * H + roll, '0' + (hundreds + 10 + k) % 10);
    oled.drawGlyph(78, MID, '0');
    oled.drawGlyph(99, MID, '0');
  } while (oled.nextPage());
}
#endif

static void showText(Screen &s, bool force)
{
  if (shows(s) == DED)
    bms.getDED();
  else
    bms.getPFL();
  char(*lines)[27] = shows(s) == DED ? bms.dedLines : bms.pflLines;
  uint16_t sum = 1;
  for (uint8_t i = 0; i < 5; i++)
    for (uint8_t k = 0; k < 24; k++)
      sum = sum * 31 + (uint8_t)lines[i][k];
  if (sum == s.last && !force)
    return;
  s.last = sum;
  useScreen(s);
  const bool wide = isWide(s);
  oled.firstPage();
  do
  {
    for (uint8_t i = 0; i < 5; i++)
      if (wide) // 24 characters of 10 pixels, centred on 256
        oled.drawStr(8, i * 12 + 12, lines[i]);
      else
        oled.drawStr((128 - oled.getStrWidth(lines[i])) / 2, (i + 1) * 11, lines[i]);
  } while (oled.nextPage());
}

static void showScreens(bool force)
{
  for (uint8_t n = 0; n < screenCount; n++)
  {
    Screen &s = screens[n];
#ifndef NO_SPI_SCREEN
    if (shows(s) == FUEL_FLOW)
    {
      bms.getFuelFlow();
      const uint16_t tens = constrain(bms.fuelFlow, 0.0f, 99990.0f) / 10;
      if (tens == s.last && !force)
        continue;
      s.last = tens;
      useScreen(s);
      drawFuelFlow(tens);
      continue;
    }
#endif
    showText(s, force);
  }
}
#endif

void setup()
{
  Serial.begin(115200);
  loadSettings();
  ready = settingsOk();
  if (!ready)
    return;

  bool i2c = false;
  for (uint16_t i = CFG_DATA; i < cfgEnd; i += 2 + cfg(i + 1))
    i2c |= cfg(i) == 2 || cfg(i) == 5;
  if (i2c)
  {
    Wire.begin();
#ifdef WIRE_HAS_TIMEOUT
    Wire.setWireTimeout(3000, true); // a badly wired part must not hang the panel
#endif
  }

#if !defined(NO_SCREEN) && !defined(NO_SPI_SCREEN)
  // Before the other pins: on AVR it takes over 10 to 13 (Mega: 50 to 53)
  for (uint16_t i = CFG_DATA; i < cfgEnd; i += 2 + cfg(i + 1))
    if (cfg(i) == 6)
    {
#ifdef ESP32
      SPI.begin(cfg(i + 8), -1, cfg(i + 9));
#else
      SPI.begin();
#endif
      break;
    }
  // Every screen off the bus before the first one is set up
  for (uint16_t i = CFG_DATA; i < cfgEnd; i += 2 + cfg(i + 1))
    if (cfg(i) == 6)
    {
      digitalWrite(cfg(i + 4), HIGH);
      pinMode(cfg(i + 4), OUTPUT);
    }
#endif
#ifndef NO_SERVO_OR_STRIP
  uint8_t strip = 0, servo = 0;
#endif
  for (uint16_t i = CFG_DATA; i < cfgEnd; i += 2 + cfg(i + 1))
  {
    const uint16_t d = i + 2;
    switch (cfg(i))
    {
    case 1:
      digitalWrite(cfg(d), cfg(d + 1) == 1); // off level first, so it doesn't flash
      pinMode(cfg(d), OUTPUT);
      break;
#ifndef NO_SERVO_OR_STRIP
    case 3:
      if (strip < STRIP_LIMIT)
      {
        strips[strip] = new Adafruit_NeoPixel((cfg(i + 1) - 2) / 2, cfg(d), NEO_GRB + NEO_KHZ800);
        strips[strip++]->begin();
      }
      break;
    case 4:
      if (servo < SERVO_LIMIT)
        servos[servo++].attach(cfg(d), 544, 2400);
      break;
#endif
#ifndef NO_SCREEN
#ifndef NO_I2C_SCREEN
    case 5:
#endif
#ifndef NO_SPI_SCREEN
    case 6:
#endif
      addScreen(d);
      break;
#endif
    }
  }

  // Light test, so wiring can be checked without BMS running
  message("LIGHT TEST");
  showLamps(ALL_ON);
  moveServos(1);
  delay(1500);
  showLamps(ALL_OFF);
  moveServos(0);
  message("WAITING FOR PC");
  bms.begin(Serial);
}

void loop()
{
  // Without good settings the board stays silent, so the page can tell.
  if (!ready)
    return;
  static bool was = false;
  bms.update();
  const bool now = bms.isConnected();
  if (now)
  {
    bms.checkAllLights();
    showLamps(LIVE);
    moveServos(2);
    showScreens(!was);
  }
  else if (was)
  {
    showLamps(ALL_OFF);
    message("WAITING FOR PC");
  }
  was = now;
}
