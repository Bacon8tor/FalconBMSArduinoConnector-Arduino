// Firmware for the FBAC web flasher. It has no hardware settings of its own:
// the page writes them into a settings block when it flashes the board.
//
// Settings block:  "FBACcfg1" [length:u16] [crc16:u16] records...
// Record:          [type:u8] [length:u8] data
//   1 LED       [pin] [1 = common anode] [lamp]
//   2 PCF8574   [address] [lamp for P0..P7]           (LEDs lit when LOW)
//   3 WS2812    [pin] [brightness] then per LED [lamp] [colour]
//   4 servo     [pin] [gauge] [angle at low] [angle at high] [low:f32] [high:f32]
//   5 screen    [address] [chip] [0 = DED, 1 = PFL]
// Lamps are 0x80 + their number in LAMPS below, 0x80 = not used.
#include <Arduino.h>
#include <Wire.h>
#ifndef NO_SCREEN
#include <U8g2lib.h>
#define FBAC_FONT_U8G2
#endif
#include <Adafruit_NeoPixel.h>
#ifdef ESP32
#include <ESP32Servo.h>
#include <esp_partition.h>
#else
#include <Servo.h>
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
static Servo servos[SERVO_LIMIT];
static Adafruit_NeoPixel *strips[STRIP_LIMIT];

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
  uint8_t strip = 0;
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
  }
}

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

#ifdef NO_SCREEN
static void message(const char *) {}
static void showScreen(bool) {}
#else
static U8G2 oled;
static bool hasScreen = false;
static uint8_t screenShow;

static void startScreen(uint8_t addr, uint8_t chip)
{
  u8g2_t *u = oled.getU8g2();
  if (chip == 0)
    u8g2_Setup_ssd1306_i2c_128x64_noname_1(u, U8G2_R0, u8x8_byte_arduino_hw_i2c, u8x8_gpio_and_delay_arduino);
  else if (chip == 1)
    u8g2_Setup_ssd1309_i2c_128x64_noname0_1(u, U8G2_R0, u8x8_byte_arduino_hw_i2c, u8x8_gpio_and_delay_arduino);
  else
    u8g2_Setup_sh1106_i2c_128x64_noname_1(u, U8G2_R0, u8x8_byte_arduino_hw_i2c, u8x8_gpio_and_delay_arduino);
  u8x8_SetPin_HW_I2C(oled.getU8x8(), U8X8_PIN_NONE, U8X8_PIN_NONE, U8X8_PIN_NONE);
  oled.setI2CAddress(addr << 1);
  oled.begin();
  oled.setFont(u8g2_font_FBAC_DED_FONT_5x8_tf);
  hasScreen = true;
}

static void message(const char *text)
{
  if (!hasScreen)
    return;
  oled.firstPage();
  do
  {
    oled.drawStr((128 - oled.getStrWidth(text)) / 2, 36, text);
  } while (oled.nextPage());
}

static void showScreen(bool force)
{
  static uint16_t last;
  if (!hasScreen)
    return;
  if (screenShow == 0)
    bms.getDED();
  else
    bms.getPFL();
  char(*lines)[27] = screenShow == 0 ? bms.dedLines : bms.pflLines;
  uint16_t sum = 1;
  for (uint8_t i = 0; i < 5; i++)
    for (uint8_t k = 0; k < 24; k++)
      sum = sum * 31 + (uint8_t)lines[i][k];
  if (sum == last && !force)
    return;
  last = sum;
  oled.firstPage();
  do
  {
    for (uint8_t i = 0; i < 5; i++)
      oled.drawStr((128 - oled.getStrWidth(lines[i])) / 2, (i + 1) * 11, lines[i]);
  } while (oled.nextPage());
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

  uint8_t strip = 0, servo = 0;
  for (uint16_t i = CFG_DATA; i < cfgEnd; i += 2 + cfg(i + 1))
  {
    const uint16_t d = i + 2;
    switch (cfg(i))
    {
    case 1:
      digitalWrite(cfg(d), cfg(d + 1) == 1); // off level first, so it doesn't flash
      pinMode(cfg(d), OUTPUT);
      break;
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
#ifndef NO_SCREEN
    case 5:
      screenShow = cfg(d + 2);
      startScreen(cfg(d), cfg(d + 1));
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
    showScreen(!was);
  }
  else if (was)
  {
    showLamps(ALL_OFF);
    message("WAITING FOR PC");
  }
  was = now;
}
