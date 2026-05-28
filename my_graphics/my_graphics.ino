/**************************************************************************
  This is a library for several Adafruit displays based on ST77* drivers.

  Alright so now lets add some edits from me, Chris Boughter.
  We're hoping to deconstruct this so that we can learn more
  about how things actually work, and how I can get things to pass
  on over between the screen, the SD card, and eventually the camera

  Written by Limor Fried/Ladyada for Adafruit Industries.
  MIT license, all text above must be included in any redistribution
 **************************************************************************/

#include <Adafruit_GFX.h>    // Core graphics library
#include <Adafruit_ST7735.h> // Hardware-specific library for ST7735
//#include <Adafruit_ST7789.h> // Hardware-specific library for ST7789
#include <SPI.h>

//#if defined(ARDUINO_FEATHER_ESP32) // Feather Huzzah32
//  #define TFT_CS         14
//  #define TFT_RST        15
//  #define TFT_DC         32

//#elif defined(ESP8266)
//  #define TFT_CS         4
//  #define TFT_RST        16                                            
//  #define TFT_DC         5

//#else
  // For the breakout board, you can use any 2 or 3 pins.
  // These pins will also work for the 1.8" TFT shield.
#define TFT_CS        9
#define TFT_RST       7 // Or set to -1 and connect to Arduino RESET pin
#define TFT_DC        8
// ONLY USE THESE FOR ADAFRUIT ESP32-S3
#define PIN_SCK   13
#define PIN_MOSI  11
//#define PIN_MISO  12
//#endif

// OPTION 1 (recommended) is to use the HARDWARE SPI pins, which are unique
// to each board and not reassignable. For Arduino Uno: MOSI = pin 11 and
// SCLK = pin 13. This is the fastest mode of operation and is required if
// using the breakout board's microSD card.

// For 1.44" and 1.8" TFT with ST7735 use:
//Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, PIN_MOSI, PIN_SCK, TFT_RST);


float p = 3.1415926;

void setup(void) {
  Serial.begin(9600);
  Serial.print(F("Hello! ST77xx TFT Test"));

  // OR use this initializer (uncomment) if using a 1.44" TFT:
  tft.initR(INITR_144GREENTAB); // Init ST7735R chip, green tab
  
  // SPI speed defaults to SPI_DEFAULT_FREQ defined in the library, you can override it here
  // Note that speed allowable depends on chip and quality of wiring, if you go too fast, you
  // may end up with a black screen some times, or all the time.
  //tft.setSPISpeed(4000000);

  Serial.println(F("Initialized"));

  uint16_t time = millis();
  tft.fillScreen(ST77XX_BLACK);
  time = millis() - time;

  Serial.println(time, DEC);
  delay(500);

  // large block of text
  tft.fillScreen(ST77XX_BLACK);
  testdrawtext("Hello Furman L. Templeton! Let's learn some science wooooo", ST77XX_WHITE);
  delay(5000);

  // You cant use the testdrawtext function to write multiple
  // things on one screen, because it explicitly sets the cursor
  // to 0,0. It seems like otherwise the thing is fairly smart
  // in terms of how things are arranged on screen.

  // So this is now taking stuff from the "testText" script
  // and putting it directly into the body of the script.
  // see if this works fine.
  //tft.setTextWrap(true);
  //tft.fillScreen(ST77XX_BLACK);
  //tft.setCursor(0, 30);
  //tft.setTextColor(ST77XX_RED);
  //tft.setTextSize(1);
  //tft.println("Hello World!");
  //tft.setTextColor(ST77XX_YELLOW);
  //tft.setTextSize(2);
  //tft.println("Hello World!");
  //tft.setTextColor(ST77XX_GREEN);
  //delay(5000);

  // Colors seem to be defined straightforward
  // ST77XX_ORANGE , ST77XX_BLUE, GREEN, RED, etc.
  // Colors get more varied too. MAGENTA, others...
  // PINK isnt there for some reason?

  tft.fillScreen(ST77XX_BLACK);
  tft.setCursor(0, 30);
  tft.setTextWrap(true);
  tft.setTextColor(ST77XX_GREEN);
  tft.setTextSize(3);
  //tft.println("HELLO FURMAN!");
  //REMINDER FOR CHRIS
  //SHOW THE ABOVE, PROBLEM SOLVE,
  // GET THEM TO TRY TO DO "HELLO FURMAN"
  // ON TWO SEPARATE LINES.... OR CHANGE COLOR
  tft.println("Test");
  tft.println("JP2026");
  Serial.println("done");
  delay(1000);
} 

// void loop needs to be defined in order for this to work.
void loop() {
  tft.invertDisplay(true);
  delay(500);
  tft.invertDisplay(false);
  delay(500);
}


void testdrawtext(char *text, uint16_t color) {
  tft.setCursor(0, 0);
  tft.setTextColor(color);
  tft.setTextWrap(true);
  tft.print(text);
}


void tftPrintTest() {
  tft.setTextWrap(false);
  tft.fillScreen(ST77XX_BLACK);
  tft.setCursor(0, 30);
  tft.setTextColor(ST77XX_RED);
  tft.setTextSize(1);
  tft.println("Hello World!");
  tft.setTextColor(ST77XX_YELLOW);
  tft.setTextSize(2);
  tft.println("Hello World!");
  tft.setTextColor(ST77XX_GREEN);
  tft.setTextSize(3);
  tft.println("Hello World!");
  tft.setTextColor(ST77XX_BLUE);
  tft.setTextSize(4);
  tft.print(1234.567);
  delay(1500);
  tft.setCursor(0, 0);
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(0);
  tft.println("Hello World!");
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_GREEN);
  tft.print(p, 6);
  tft.println(" Want pi?");
  tft.println(" ");
  tft.print(8675309, HEX); // print 8,675,309 out in HEX!
  tft.println(" Print HEX!");
  tft.println(" ");
  tft.setTextColor(ST77XX_WHITE);
  tft.println("Sketch has been");
  tft.println("running for: ");
  tft.setTextColor(ST77XX_MAGENTA);
  tft.print(millis() / 1000);
  tft.setTextColor(ST77XX_WHITE);
  tft.print(" seconds.");
}
