#define FBAC_PFL_1309

#include <Arduino.h>

#include <FalconBMSArduinoConnector.h>

// The library does not create this display, so declare it here to match your module.
// Page mode ("_1_") keeps RAM use low enough for an Uno/Nano.
// For a true SSD1309 you can use U8G2_SSD1309_128X64_NONAME0_1_HW_I2C instead.
U8G2_SSD1306_128X64_NONAME_1_HW_I2C u8g2_PFL(U8G2_R0, /* reset=*/ U8X8_PIN_NONE);

FalconBMSArduinoConnector bms;


#if defined(ESP32)
const int ledPin = 2;
#else
const int ledPin = 13;
#endif

void setup() {
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);

  Serial.begin(115200);

  bms.begin(Serial);


  u8g2_PFL.setI2CAddress(0x3C << 1);
  u8g2_PFL.begin();

  u8g2_PFL.setFont(u8g2_font_5x7_tr); 
  u8g2_PFL.firstPage();
  do {
    u8g2_PFL.drawStr(0, 10, "Starting...");
  } while (u8g2_PFL.nextPage());

  delay(1000);


}

void printPFL(){
  u8g2_PFL.firstPage();
  do {
    for (int i = 0; i < 5; i++) {
      int x = (128 - u8g2_PFL.getStrWidth(bms.pflLines[i])) / 2;
      u8g2_PFL.drawStr(x, (i + 1) * 11, bms.pflLines[i]);
    }
  } while (u8g2_PFL.nextPage());
}

void loop() {
  bms.update();
  
  if (bms.isConnected()) {
    digitalWrite(ledPin, HIGH); //is connected and recievign data
    bms.getPFL();
    printPFL();
    
  }
  else {
    digitalWrite(ledPin, LOW);
    u8g2_PFL.firstPage();
    do {
      u8g2_PFL.drawStr(0, 15, "Not Connected....");
    } while (u8g2_PFL.nextPage());
  }

 
}
