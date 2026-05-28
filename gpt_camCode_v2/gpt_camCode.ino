// Claude code suggests arducam library is the issue (unsurprising)
// Wants me to patch the library. Will do so, then re-run
// the "minimal SPI test" that was written. Hopefully new error
// current error is "SPI readback: 0x55". Raw SPI ok - ArduCam library
// CS management is the issue
// NOTE: ArduCAM.cpp was patched heavily to change functions,
// in the hope of making it compatible for my setup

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
#define TFT_SCK    2  
#define TFT_MOSI   4
#define TFT_MISO   3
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
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_MOSI, TFT_SCK, TFT_RST);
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

  // specifically define our SPI pins
  //SPI.begin();
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI); 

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

  // Here down for the rest of SETUP is all claude
  // Force-reset the I2C bus by bit-banging SCL
  pinMode(47, OUTPUT);
  pinMode(48, OUTPUT);
  digitalWrite(47, HIGH);  // SDA high
  digitalWrite(48, HIGH);  // SCL high
  delay(10);

  // Clock out any stuck transaction (9 pulses clears most lockups)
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
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);  // re-assert SPI pins after InitCAM
  myCAM.OV5642_set_JPEG_size(OV5642_320x240);
  delay(1000);

  //// Initialize ArduCAM
  //Wire.begin();
  //myCAM.set_format(JPEG);
  //myCAM.InitCAM();
  //myCAM.OV5642_set_JPEG_size(OV5642_320x240);
  //delay(1000);

  testCameraI2C();

  // Check ArduCAM SPI and I2C communication
  Serial.println("Testing ArduCAM...");
  SPI.end();
  delay(50);
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);
  delay(50);

  // Write a test value to ArduCAM's SPI test register
  digitalWrite(TFT_CS, HIGH);
  digitalWrite(SD_CS, HIGH);
  digitalWrite(CAM_CS, HIGH);
  delay(10);
  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
  SPI.endTransaction();  // just to reset any stuck transaction state
  delay(10);

  myCAM.write_reg(ARDUCHIP_TEST1, 0x55);
  uint8_t testVal = myCAM.read_reg(ARDUCHIP_TEST1);
  if (testVal != 0x55) {
    Serial.print("SPI test FAILED. Got: 0x");
    Serial.println(testVal, HEX);
  } else {
    Serial.println("SPI test OK");
  }
  // Code from Claude to check communication with camera
  // prognosis seems to be that the camera is there and working
  // BUT, there is an SPI conflict, similar to what was going on
  // with the camera. Wonder if NOT sharing SPI is smarter...

  // Check OV5642 chip ID via I2C
  uint8_t vid, pid;
  myCAM.wrSensorReg16_8(0xff, 0x01);
  myCAM.rdSensorReg16_8(0x300A, &vid);  // OV5642 chip ID high byte
  myCAM.rdSensorReg16_8(0x300B, &pid);  // OV5642 chip ID low byte
  Serial.print("Camera VID: 0x"); Serial.println(vid, HEX);  // expect 0x56
  Serial.print("Camera PID: 0x"); Serial.println(pid, HEX);  // expect 0x42

  Serial.println("Scanning I2C bus...");
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.print("I2C device found at 0x");
      Serial.println(addr, HEX);
    }
  }
  Serial.println("I2C scan done.");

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

void testCameraSPI() {
  Serial.println("=== ArduCAM Library SPI Test ===");
  
  digitalWrite(TFT_CS, HIGH);
  digitalWrite(SD_CS, HIGH);
  digitalWrite(CAM_CS, HIGH);
  delay(100);

  // Now use the library calls instead of raw SPI
  myCAM.write_reg(ARDUCHIP_TEST1, 0x55);
  uint8_t result = myCAM.read_reg(ARDUCHIP_TEST1);
  
  Serial.print("ArduCAM library readback: 0x");
  Serial.println(result, HEX);  // expect 0x55

  if (result == 0x55) {
    Serial.println("Library SPI OK!");
    
    // Now check chip ID
    uint8_t vid, pid;
    myCAM.wrSensorReg16_8(0xff, 0x01);
    myCAM.rdSensorReg16_8(0x300A, &vid);
    myCAM.rdSensorReg16_8(0x300B, &pid);
    Serial.print("Camera VID: 0x"); Serial.println(vid, HEX);  // expect 0x56
    Serial.print("Camera PID: 0x"); Serial.println(pid, HEX);  // expect 0x42
  } else {
    Serial.println("Library SPI FAILED — patches may not have taken effect");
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
  
  delay(10);  // give camera time to prepare the register value

  Wire.requestFrom((uint8_t)addr, (uint8_t)4, (uint8_t)true);
  Serial.print("Raw bytes: ");
  while (Wire.available()) {
    Serial.print("0x");
    Serial.print(Wire.read(), HEX);
    Serial.print(" ");
  }
  Serial.println();

  uint8_t bytesReceived = Wire.requestFrom((uint8_t)addr, (uint8_t)1, (uint8_t)true);
  Serial.print("Bytes received: "); Serial.println(bytesReceived);  // should be 1
  Serial.print("Wire.available: "); Serial.println(Wire.available());
  
  uint8_t vid = Wire.available() ? Wire.read() : 0xFF;
  Serial.print("VID: 0x"); Serial.println(vid, HEX);
}

//void testCameraSPI() {
//  Serial.println("=== Minimal ArduCAM SPI Test ===");
//  
//  // Ensure all other CS pins are deasserted
//  digitalWrite(TFT_CS, HIGH);
//  digitalWrite(SD_CS, HIGH);
//  digitalWrite(CAM_CS, HIGH);
//  delay(100);
//
//  // Manually assert camera CS
//  digitalWrite(CAM_CS, LOW);
//  delay(10);
//
//  // Manually write test register via raw SPI (no ArduCAM library)
//  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
//  SPI.transfer(ARDUCHIP_TEST1 | 0x80);  // write flag
//  SPI.transfer(0x55);                    // test value
//  digitalWrite(CAM_CS, HIGH);
//  delay(10);
//
//  // Manually read back
//  digitalWrite(CAM_CS, LOW);
//  SPI.transfer(ARDUCHIP_TEST1 & 0x7F);  // read flag
//  uint8_t result = SPI.transfer(0x00);
//  digitalWrite(CAM_CS, HIGH);
//  SPI.endTransaction();
//
//  Serial.print("Raw SPI readback: 0x");
//  Serial.println(result, HEX);  // expect 0x55
//
//  if (result == 0x55) {
//    Serial.println("Raw SPI OK — ArduCAM library CS management is the problem");
//  } else if (result == 0x00) {
//    Serial.println("Got 0x00 — MISO may be floating or wiring issue");
//  } else if (result == 0xFF) {
//    Serial.println("Got 0xFF — MISO pulled high, check wiring");
//  } else {
//    Serial.println("Unexpected value — possible SPI mode or bit order mismatch");
//  }
//}