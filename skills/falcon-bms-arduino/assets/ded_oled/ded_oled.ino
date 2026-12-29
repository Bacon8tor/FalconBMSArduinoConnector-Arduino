// Falcon BMS DED (or PFL) on an OLED.
// Libraries: FalconBMSArduinoConnector, U8g2
#include <Arduino.h>
#include <U8g2lib.h>
#define FBAC_FONT_U8G2  // load the library's DED fonts; must come before its include
#include <FalconBMSArduinoConnector.h>

FalconBMSArduinoConnector bms;

// ---- Settings ----
#define SCREEN_256X64 0  // 0 = 128x64 I2C (SSD1306/SSD1309), 1 = 256x64 SPI (SSD1322)
#define SHOW_PFL 0       // 0 = DED, 1 = PFL

#if SCREEN_256X64
// Hardware SPI: SCK/MOSI are the board's SPI pins. Change CS, DC, RST to your wiring.
#if defined(ESP32)
U8G2_SSD1322_NHD_256X64_1_4W_HW_SPI oled(U8G2_R0, /*cs=*/5, /*dc=*/16, /*reset=*/17);
#else
U8G2_SSD1322_NHD_256X64_1_4W_HW_SPI oled(U8G2_R0, /*cs=*/10, /*dc=*/9, /*reset=*/8);
#endif
const uint8_t *const TEXT_FONT = FalconDED_wide;
const uint8_t LINE_HEIGHT = 12;
#else
// SSD1309 module: use U8G2_SSD1309_128X64_NONAME0_1_HW_I2C instead.
U8G2_SSD1306_128X64_NONAME_1_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
const uint8_t *const TEXT_FONT = u8g2_font_FBAC_DED_FONT_5x8_tf;
const uint8_t LINE_HEIGHT = 11;
#endif

const unsigned long POLL_MS = 100;

void drawLines(const char lines[5][27]) {
  // All lines are 24 fixed-width characters, so centre them as one block.
  int x = ((int)oled.getDisplayWidth() - (int)oled.getStrWidth(lines[0])) / 2;
  if (x < 0) x = 0;
  oled.firstPage();
  do {
    for (uint8_t i = 0; i < 5; i++) {
      oled.drawStr(x, (i + 1) * LINE_HEIGHT, lines[i]);
    }
  } while (oled.nextPage());
}

void drawMessage(const char *text) {
  oled.firstPage();
  do {
    oled.drawStr(0, LINE_HEIGHT, text);
  } while (oled.nextPage());
}

void setup() {
  oled.begin();
  oled.setFont(TEXT_FONT);
  drawMessage("NOT CONNECTED");
  Serial.begin(115200);  // must match the baud rate in the FBAC app
  bms.begin(Serial);
}

void loop() {
  bms.update();

  static bool wasConnected = false;
  static char shown[5][27];
  bool connected = bms.isConnected();

  if (!connected) {
    if (wasConnected) drawMessage("NOT CONNECTED");
    wasConnected = false;
    return;
  }

  static unsigned long lastPoll = 0;
  if (wasConnected && millis() - lastPoll < POLL_MS) return;
  lastPoll = millis();

#if SHOW_PFL
  bms.getPFL();
  const char(*lines)[27] = bms.pflLines;
#else
  bms.getDED();
  const char(*lines)[27] = bms.dedLines;
#endif

  // Redraw only when the text changed; drawing is the slow part.
  if (!wasConnected || memcmp(shown, lines, sizeof(shown)) != 0) {
    memcpy(shown, lines, sizeof(shown));
    drawLines(shown);
  }
  wasConnected = true;
}
