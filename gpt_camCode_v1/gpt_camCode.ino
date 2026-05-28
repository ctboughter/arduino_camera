#include <SPI.h>
#include <SdFat.h>
#include <ArduCAM.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <JPEGDEC.h>

// ===== Pin Definitions =====
#define PIN_SCK   13
#define PIN_MOSI  11
#define PIN_MISO  12
#define CAM_CS    10
#define TFT_CS     9
#define TFT_DC     8
#define TFT_RST    7
#define SD_CS      6  

// Steal this from check_SD, which now works
SPIClass customSPI;

// ===== Objects =====
// So, as a note, this is not working because we are using non-standard
// MOSI and SCK. Wonder where else there are potential issues...
//Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);
// Here is the new code that worked with "graphicsTest"
// And, as a note, it also flashes red from the code I added (good)
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, PIN_MOSI, PIN_SCK, TFT_RST);
ArduCAM myCAM(OV5642, CAM_CS);
JPEGDEC jpeg;
// This needs to be SdExFat because we have a large SD card
SdExFat sd;

// ===== JPEG Buffer =====
#define JPEG_BUF_SIZE 40960
uint8_t jpegBuffer[JPEG_BUF_SIZE];
uint32_t jpegLength = 0;

// ===== File counter (persists in RAM across captures) =====
uint16_t fileIndex = 0;

// ===== JPEGDEC draw callback =====
int jpegDrawCallback(JPEGDRAW *pDraw) {
  tft.drawRGBBitmap(
    pDraw->x,
    pDraw->y,
    pDraw->pPixels,
    pDraw->iWidth,
    pDraw->iHeight
  );
  return 1;
}

// ===== Find next available file index on SD =====
// Scans for existing IMG_XXXX.jpg files so we never overwrite on reboot
uint16_t findNextFileIndex() {
  uint16_t idx = 0;
  char filename[16];
  while (idx < 9999) {
    snprintf(filename, sizeof(filename), "IMG_%04d.JPG", idx);
    if (!sd.exists(filename)) break;
    idx++;
  }
  return idx;
}

void setup() {
  Serial.begin(115200);
  delay(2000);

  SPI.begin();

  pinMode(CAM_CS, OUTPUT);
  digitalWrite(CAM_CS, HIGH);
  pinMode(TFT_CS, OUTPUT);
  digitalWrite(TFT_CS, HIGH);
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);

  // Initialize TFT
  tft.initR(INITR_144GREENTAB);
  tft.setRotation(0);
  tft.fillScreen(ST77XX_BLACK);

  // Initialize SD
  // SdFat needs explicit CS and SPI speed — 4MHz is safe for shared SPI bus
  customSPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, SD_CS);
  SdSpiConfig spiConfig(SD_CS, SHARED_SPI, SD_SCK_MHZ(4), &customSPI);

  if (!sd.cardBegin(spiConfig)) {
    //if (!sd.begin(spiConfig)) {
    Serial.println("SD init failed! Check wiring and CS pin.");
    tft.setCursor(0, 0);
    tft.setTextColor(ST77XX_RED);
    tft.println("SD FAIL");

    //First thing here, we dont see the screen color changing
    //So, clearly something is not right...
    tft.fillScreen(ST77XX_BLACK);
    tft.fillScreen(ST77XX_RED);
    delay(1000);
    tft.fillScreen(ST77XX_BLACK);
    // Don't halt — TFT display will still work without SD
  } else {
    Serial.println("SD init OK");

      // Also print total and free space
    uint32_t totalKB = sd.card()->cardSize() / 2;
    uint32_t usedKB  = (sd.vol()->clusterCount() - sd.vol()->freeClusterCount())
                     * sd.vol()->sectorsPerCluster() / 2;

    Serial.print("Total space: ");
    Serial.print(totalKB / 1024);
    Serial.println(" MB");

    Serial.print("Used space:  ");
    Serial.print(usedKB / 1024);
    Serial.println(" MB");

    fileIndex = findNextFileIndex();
    Serial.print("Starting at file index: ");
    Serial.println(fileIndex);

    // Do this again as a screen test:
    tft.fillScreen(ST77XX_BLACK);
    tft.fillScreen(ST77XX_RED);
    delay(5000);
    tft.fillScreen(ST77XX_BLACK);

  }

  // Initialize ArduCAM
  Wire.begin();
  myCAM.set_format(JPEG);
  myCAM.InitCAM();
  myCAM.OV5642_set_JPEG_size(OV5642_320x240);
  delay(1000);

  Serial.println("Setup complete");
}

void loop() {
  //temporarily break code:
  return;
  Serial.println("Capturing...");

  myCAM.flush_fifo();
  myCAM.clear_fifo_flag();
  myCAM.start_capture();

  while (!myCAM.get_bit(ARDUCHIP_TRIG, CAP_DONE_MASK));

  uint32_t length = myCAM.read_fifo_length();
  if (length >= MAX_FIFO_SIZE || length == 0) {
    Serial.println("Invalid FIFO length");
    return;
  }

  Serial.print("Image size: ");
  Serial.println(length);

  jpegLength = (length > JPEG_BUF_SIZE) ? JPEG_BUF_SIZE : length;
  if (length > JPEG_BUF_SIZE) {
    Serial.println("WARNING: Image truncated, increase JPEG_BUF_SIZE");
  }

  // Read FIFO into buffer
  myCAM.CS_LOW();
  myCAM.set_fifo_burst();
  for (uint32_t i = 0; i < jpegLength; i++) {
    jpegBuffer[i] = SPI.transfer(0x00);
  }
  // Drain any truncated remainder
  for (uint32_t i = jpegLength; i < length; i++) {
    SPI.transfer(0x00);
  }
  myCAM.CS_HIGH();

  // ===== Save to SD =====
  char filename[16];
  snprintf(filename, sizeof(filename), "IMG_%04d.JPG", fileIndex);

  SdFile outFile;
  if (outFile.open(filename, O_WRITE | O_CREAT | O_TRUNC)) {
    outFile.write(jpegBuffer, jpegLength);
    outFile.close();
    Serial.print("Saved: ");
    Serial.println(filename);
    fileIndex++;
  } else {
    Serial.println("SD write failed");
  }

  // ===== Decode and draw to TFT =====
  tft.fillScreen(ST77XX_BLACK);

  if (jpeg.openRAM(jpegBuffer, jpegLength, jpegDrawCallback)) {
    jpeg.setPixelType(RGB565_BIG_ENDIAN);
    jpeg.decode(0, 0, 0);
    jpeg.close();
  } else {
    Serial.println("JPEG decode failed");
  }

  delay(5000);
}