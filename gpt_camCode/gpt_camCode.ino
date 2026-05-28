#define OV5642_MINI_5MP_PLUS
#include <SPI.h>
#include <SdFat.h>
#include <ArduCAM.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <JPEGDEC.h>

// ===== Pin Definitions =====
// Hardware SPI — shared between camera and SD
#define PIN_SCK   13
#define PIN_MOSI  11
#define PIN_MISO  12
// Software SPI — TFT only
#define TFT_SCK    2
#define TFT_MISO   3
#define TFT_MOSI   4
// CS and control pins
#define CAM_CS    10
#define TFT_CS     9
#define TFT_DC     8
#define TFT_RST    7
#define SD_CS      6

// ===== Objects =====
SPIClass customSPI(HSPI);
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_MOSI, TFT_SCK, TFT_RST);
ArduCAM myCAM(OV5642, CAM_CS);
JPEGDEC jpeg;
SdExFat sd;

// ===== JPEG Buffer =====
#define JPEG_BUF_SIZE 40960
uint8_t jpegBuffer[JPEG_BUF_SIZE];
uint32_t jpegLength = 0;

// ===== File counter =====
uint16_t fileIndex = 0;

// ===== Forward declarations =====
void testCameraSPI();
void testCameraI2C();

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

  // Initialize hardware SPI with explicit pins
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);

  pinMode(CAM_CS, OUTPUT);
  digitalWrite(CAM_CS, HIGH);
  pinMode(TFT_CS, OUTPUT);
  digitalWrite(TFT_CS, HIGH);
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);

  // Initialize TFT (software SPI, fully independent from hardware SPI)
  tft.initR(INITR_144GREENTAB);
  tft.setRotation(0);
  tft.fillScreen(ST77XX_BLACK);

  // Initialize SD
  customSPI.begin(TFT_SCK, TFT_MISO, TFT_MOSI, SD_CS);
  SdSpiConfig spiConfig(SD_CS, SHARED_SPI, SD_SCK_MHZ(4), &customSPI);

  if (!sd.cardBegin(spiConfig)) {
    Serial.println("SD init failed! Check wiring and CS pin.");
    tft.setCursor(0, 0);
    tft.setTextColor(ST77XX_RED);
    tft.println("SD FAIL");
    tft.fillScreen(ST77XX_BLACK);
    tft.fillScreen(ST77XX_RED);
    delay(1000);
    tft.fillScreen(ST77XX_BLACK);
  } else {
    Serial.println("SD init OK");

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

    tft.fillScreen(ST77XX_BLACK);
    tft.fillScreen(ST77XX_RED);
    delay(5000);
    tft.fillScreen(ST77XX_BLACK);
  }

  // Force-reset the I2C bus by bit-banging SCL
  pinMode(47, OUTPUT);
  pinMode(48, OUTPUT);
  digitalWrite(47, HIGH);  // SDA high
  digitalWrite(48, HIGH);  // SCL high
  delay(10);

  for (int i = 0; i < 9; i++) {
    digitalWrite(48, LOW);
    delayMicroseconds(10);
    digitalWrite(48, HIGH);
    delayMicroseconds(10);
  }

  // Generate a STOP condition
  digitalWrite(47, LOW);
  delayMicroseconds(10);
  digitalWrite(48, HIGH);
  delayMicroseconds(10);
  digitalWrite(47, HIGH);
  delay(50);

  // Initialize Wire with explicit pins for ESP32-S3 Metro
  Wire.setPins(47, 48);  // SDA=47, SCL=48
  Wire.begin();
  Wire.setClock(50000);
  delay(100);

  // I2C scan
  Serial.println("Scanning I2C bus...");
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    uint8_t err = Wire.endTransmission();
    if (err == 0) {
      Serial.print("I2C device found at 0x");
      Serial.println(addr, HEX);
    }
  }
  Serial.println("I2C scan done.");

  // Initialize ArduCAM
  myCAM.set_format(JPEG);
  myCAM.InitCAM();
  delay(500);  // increase from original — give sensor time to fully initialize
  myCAM.wrSensorReg16_8(0x3008, 0x02);  // explicitly set normal operation mode
  delay(500);
  myCAM.OV5642_set_JPEG_size(OV5642_320x240);
  delay(500);

  myCAM.OV5642_set_JPEG_size(OV5642_320x240);
  delay(1000);

  // Run diagnostics
  testCameraI2C();
  testCameraSPI();

  Serial.println("Setup complete");
  Serial.print("TRIG before capture: 0x");
  Serial.println(myCAM.read_reg(ARDUCHIP_TRIG), HEX);
    // Re-assert hardware SPI pins at start of every loop
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);
  
  Serial.println("Capturing...");

  myCAM.wrSensorReg16_8(0x3008, 0x82);  // reset
  delay(100);
  myCAM.wrSensorReg16_8(0x3008, 0x02);  // normal operation
  delay(500);
  Serial.println("Sensor reset complete");

  // Verify camera SPI is still alive before attempting capture
  myCAM.write_reg(ARDUCHIP_TEST1, 0x55);
  uint8_t testVal = myCAM.read_reg(ARDUCHIP_TEST1);
  Serial.print("Pre-capture SPI check: 0x");
  Serial.println(testVal, HEX);  // must be 0x55 before proceeding

  myCAM.flush_fifo();
  Serial.print("After flush_fifo, FIFO reg: 0x");
  Serial.println(myCAM.read_reg(ARDUCHIP_FIFO), HEX);

  myCAM.clear_fifo_flag();
  Serial.print("After clear_fifo_flag, FIFO reg: 0x");
  Serial.println(myCAM.read_reg(ARDUCHIP_FIFO), HEX);

  myCAM.start_capture();
  Serial.print("After start_capture, FIFO reg: 0x");
  Serial.println(myCAM.read_reg(ARDUCHIP_FIFO), HEX);

  // Also check ARDUCHIP_TRIG immediately after start
  delay(100);
  Serial.print("TRIG reg 100ms after capture start: 0x");
  Serial.println(myCAM.read_reg(ARDUCHIP_TRIG), HEX);

  delay(500);
  Serial.print("TRIG reg 500ms after capture start: 0x");
  Serial.println(myCAM.read_reg(ARDUCHIP_TRIG), HEX);

  delay(1000);
  Serial.print("TRIG reg 1000ms after capture start: 0x");
  Serial.println(myCAM.read_reg(ARDUCHIP_TRIG), HEX);

  Serial.print("ARDUCHIP_FIFO: 0x");
  Serial.println(ARDUCHIP_FIFO, HEX);
  Serial.print("FIFO_START_MASK: 0x");
  Serial.println(FIFO_START_MASK, HEX);
  Serial.print("FIFO_CLEAR_MASK: 0x");
  Serial.println(FIFO_CLEAR_MASK, HEX);

  Serial.print("TRIG after capture: 0x");
  Serial.println(myCAM.read_reg(ARDUCHIP_TRIG), HEX);
  // Bit 0 of ARDUCHIP_TRIG is VSYNC — if sensor is running it should toggle

  // Check which register table was compiled
  #if defined(OV5642_MINI_5MP_PLUS)
    Serial.println("Compiled with OV5642_MINI_5MP_PLUS register table");
  #elif defined(OV5642_MINI_5MP)
    Serial.println("Compiled with OV5642_MINI_5MP register table");
  #elif defined(OV5642_CAM)
    Serial.println("Compiled with OV5642_CAM register table");
  #else
    Serial.println("WARNING: No OV5642 register table defined!");
  #endif

}

void loop() {
  return;
  // Re-assert hardware SPI pins at start of every loop
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);
  
  Serial.println("Capturing...");

  myCAM.flush_fifo();
  myCAM.clear_fifo_flag();

  // Verify FIFO was cleared
  uint32_t preCaptureLength = myCAM.read_fifo_length();
  Serial.print("FIFO length before capture: ");
  Serial.println(preCaptureLength);  // should be 0

  myCAM.start_capture();
  Serial.println("Capture started");

  // Poll with verbose output
  uint32_t captureStart = millis();
  while (true) {
    uint8_t trigReg = myCAM.read_reg(ARDUCHIP_TRIG);
    Serial.print("ARDUCHIP_TRIG: 0x");
    Serial.println(trigReg, HEX);

    if (trigReg & CAP_DONE_MASK) {
      Serial.println("Capture complete!");
      break;
    }
    if (millis() - captureStart > 500) {
      Serial.println("TIMEOUT");
      Serial.print("Final FIFO length: ");
      Serial.println(myCAM.read_fifo_length());
      return;
    }
    delay(100);
  }

  return;
  myCAM.start_capture();

  // Capture with timeout
  //uint32_t captureStart = millis();
  while (!myCAM.get_bit(ARDUCHIP_TRIG, CAP_DONE_MASK)) {
    if (millis() - captureStart > 5000) {
      Serial.println("TIMEOUT: Capture never completed.");
      tft.setCursor(0, 40);
      tft.setTextColor(ST77XX_YELLOW);
      tft.println("CAM TIMEOUT");
      return;
    }
  }
  Serial.println("Capture done!");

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
  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
  for (uint32_t i = 0; i < jpegLength; i++) {
    jpegBuffer[i] = SPI.transfer(0x00);
  }
  for (uint32_t i = jpegLength; i < length; i++) {
    SPI.transfer(0x00);
  }
  SPI.endTransaction();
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

void testCameraSPI() {
  Serial.println("=== ArduCAM Library SPI Test ===");

  digitalWrite(TFT_CS, HIGH);
  digitalWrite(SD_CS, HIGH);
  digitalWrite(CAM_CS, HIGH);
  delay(100);

  myCAM.write_reg(ARDUCHIP_TEST1, 0x55);
  uint8_t result = myCAM.read_reg(ARDUCHIP_TEST1);

  Serial.print("ArduCAM library readback: 0x");
  Serial.println(result, HEX);

  if (result == 0x55) {
    Serial.println("Library SPI OK!");

    uint8_t vid, pid;
    myCAM.wrSensorReg16_8(0xff, 0x01);
    myCAM.rdSensorReg16_8(0x300A, &vid);
    myCAM.rdSensorReg16_8(0x300B, &pid);
    Serial.print("Camera VID: 0x"); Serial.println(vid, HEX);  // expect 0x56
    Serial.print("Camera PID: 0x"); Serial.println(pid, HEX);  // expect 0x42
  } else {
    Serial.println("Library SPI FAILED");
  }
}

void testCameraI2C() {
  Serial.println("=== Manual I2C Chip ID Test ===");

  uint8_t addr = 0x3C;

  Wire.beginTransmission(addr);
  Wire.write(0x30);
  Wire.write(0x0A);
  uint8_t err = Wire.endTransmission(false);
  Serial.print("Write error: "); Serial.println(err);

  delay(10);

  Wire.requestFrom((uint8_t)addr, (uint8_t)4, (uint8_t)true);
  Serial.print("Raw bytes: ");
  while (Wire.available()) {
    Serial.print("0x");
    Serial.print(Wire.read(), HEX);
    Serial.print(" ");
  }
  Serial.println();
}