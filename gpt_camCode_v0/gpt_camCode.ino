#undef swap

#include <SPI.h>
#include <SdFat.h>
#include <ArduCAM.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
//#include <JPEGDecoder.h>

// ===== Pin Definitions =====
#define PIN_SCK   13
#define PIN_MOSI  11
#define PIN_MISO  12

#define CAM_CS    10
#define TFT_CS     9
#define TFT_DC     8
#define TFT_RST    7

// ===== Create objects =====
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);
ArduCAM myCAM(OV5642, CAM_CS);

// Buffer for JPEG read
#define JPEG_BUF_SIZE 1024
uint8_t jpegBuffer[JPEG_BUF_SIZE];

void setup() {
  Serial.begin(115200);
  delay(2000);

  // Start SPI
  // First artifact maybe screwed up by 
  //SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);
  SPI.begin();

  pinMode(CAM_CS, OUTPUT);
  digitalWrite(CAM_CS, HIGH);

  pinMode(TFT_CS, OUTPUT);
  digitalWrite(TFT_CS, HIGH);

  // Initialize TFT
  tft.initR(INITR_144GREENTAB);
  tft.setRotation(0);
  tft.fillScreen(ST77XX_BLACK);

  // Initialize Arducam
  Wire.begin();

  myCAM.set_format(JPEG);
  myCAM.InitCAM();
  myCAM.OV5642_set_JPEG_size(OV5642_320x240);
  delay(1000);

  Serial.println("Setup complete");
}

void loop() {

  Serial.println("Capturing...");

  myCAM.flush_fifo();
  myCAM.clear_fifo_flag();
  myCAM.start_capture();

  while (!myCAM.get_bit(ARDUCHIP_TRIG, CAP_DONE_MASK));

  uint32_t length = myCAM.read_fifo_length();
  if (length >= MAX_FIFO_SIZE || length == 0) {
    Serial.println("Invalid length");
    return;
  }

  Serial.print("Image size: ");
  Serial.println(length);

  myCAM.CS_LOW();
  myCAM.set_fifo_burst();

  int index = 0;

  while (length--) {
    jpegBuffer[index++] = SPI.transfer(0x00);

    //if (index >= JPEG_BUF_SIZE) {
    //  JpegDec.decodeArray(jpegBuffer, index);
    //  drawJPEG(0, 0);
    //  index = 0;
    //}
  }

  myCAM.CS_HIGH();
  delay(5000);  // capture every 5 seconds
}

// ===== Draw JPEG to TFT =====
void drawJPEG(int xpos, int ypos) {

  //while (JpegDec.read()) {

  //  uint16_t *pImg = JpegDec.pImage;
  //  int mcu_x = JpegDec.MCUx * JpegDec.MCUWidth + xpos;
  //  int mcu_y = JpegDec.MCUy * JpegDec.MCUHeight + ypos;

  //  if (mcu_x < tft.width() && mcu_y < tft.height()) {
  //    tft.drawRGBBitmap(
  //      mcu_x,
  //      mcu_y,
  //      pImg,
  //      JpegDec.MCUWidth,
  //      JpegDec.MCUHeight
  //    );
  //  }
  //}
}
