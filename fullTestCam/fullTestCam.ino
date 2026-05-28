/*
 * ArduCAM OV5642 Mini 5MP Plus — Full Diagnostic Sketch
 * Target: Adafruit Metro ESP32-S3
 *
 * Tests (in order):
 *   1. SPI raw communication
 *   2. ArduCAM library SPI (write_reg/read_reg)
 *   3. I2C bus scan
 *   4. OV5642 chip ID via raw I2C
 *   5. OV5642 chip ID via ArduCAM library
 *   6. InitCAM() register write verification
 *   7. FIFO/capture trigger test
 *   8. Full capture attempt with FIFO readout
 *   9. JPEG header validation
 *
 * Patches required in ArduCAM.cpp:
 *   - CS_HIGH/CS_LOW use digitalWrite(B_CS, ...)
 *   - bus_write/bus_read use digitalWrite(B_CS, ...) + SPI.beginTransaction/endTransaction
 *   - bus_read does NOT apply bit rotation
 *   - wrSensorReg16_8 uses sensor_addr (0x3C for OV5642)
 *   - ArduCAM constructor uses digitalWrite(B_CS, HIGH) not sbi()
 */

#define OV5642_MINI_5MP_PLUS  // Must be before ArduCAM include

#include <SPI.h>
#include <Wire.h>
#include <ArduCAM.h>

// ===== Pin Definitions =====
// Hardware SPI — camera only
#define PIN_SCK   13
#define PIN_MOSI  11
#define PIN_MISO  12
#define CAM_CS    10

// Dummy high CS pins to keep other devices off the bus
#define TFT_CS     9
#define SD_CS      6

// I2C pins for ESP32-S3 Metro
#define SDA_PIN   47
#define SCL_PIN   48

// ===== Objects =====
ArduCAM myCAM(OV5642, CAM_CS);

// ===== JPEG buffer =====
#define JPEG_BUF_SIZE 81920  // 80KB — large enough for 320x240 JPEG
uint8_t jpegBuffer[JPEG_BUF_SIZE];
uint32_t jpegLength = 0;

// ===== Utility: print a divider =====
void printDivider(const char* title) {
  Serial.println();
  Serial.println("========================================");
  Serial.print("  TEST: ");
  Serial.println(title);
  Serial.println("========================================");
}

void printPass(const char* msg) {
  Serial.print("[PASS] ");
  Serial.println(msg);
}

void printFail(const char* msg) {
  Serial.print("[FAIL] ");
  Serial.println(msg);
}

void printInfo(const char* msg, uint32_t val, int base = DEC) {
  Serial.print("[INFO] ");
  Serial.print(msg);
  if (base == HEX) { Serial.print("0x"); }
  Serial.println(val, base);
}

// ========================================
// TEST 1: Raw SPI communication
// Bypasses ArduCAM library entirely
// ========================================
bool test1_RawSPI() {
  printDivider("1 — Raw SPI Communication");

  digitalWrite(TFT_CS, HIGH);
  digitalWrite(SD_CS, HIGH);
  digitalWrite(CAM_CS, HIGH);
  delay(10);

  // Write 0x55 to test register
  digitalWrite(CAM_CS, LOW);
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  SPI.transfer(ARDUCHIP_TEST1 | 0x80);  // write flag
  SPI.transfer(0x55);
  SPI.endTransaction();
  digitalWrite(CAM_CS, HIGH);
  delay(5);

  // Read back
  digitalWrite(CAM_CS, LOW);
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  SPI.transfer(ARDUCHIP_TEST1 & 0x7F);  // read flag
  uint8_t val = SPI.transfer(0x00);
  SPI.endTransaction();
  digitalWrite(CAM_CS, HIGH);

  printInfo("Raw SPI readback: ", val, HEX);

  if (val == 0x55) {
    printPass("Raw SPI OK");
    return true;
  } else if (val == 0x00) {
    printFail("Got 0x00 — MISO floating or CAM_CS wrong pin");
    return false;
  } else if (val == 0xFF) {
    printFail("Got 0xFF — MISO pulled high, check wiring");
    return false;
  } else if (val == 0xAA) {
    printFail("Got 0xAA — bit rotation applied, check bus_read patch");
    return false;
  } else {
    printFail("Unexpected value — SPI mode or wiring issue");
    return false;
  }
}

// ========================================
// TEST 2: ArduCAM library SPI
// Tests patched write_reg/read_reg
// ========================================
bool test2_LibrarySPI() {
  printDivider("2 — ArduCAM Library SPI");

  digitalWrite(TFT_CS, HIGH);
  digitalWrite(SD_CS, HIGH);
  digitalWrite(CAM_CS, HIGH);
  delay(10);

  myCAM.write_reg(ARDUCHIP_TEST1, 0x55);
  uint8_t val = myCAM.read_reg(ARDUCHIP_TEST1);
  printInfo("Library SPI readback: ", val, HEX);

  if (val == 0x55) {
    printPass("Library SPI OK");
    return true;
  } else if (val == 0xAA) {
    printFail("Got 0xAA — bit rotation in bus_read, remove it");
    return false;
  } else {
    printFail("Library SPI failed — check ArduCAM.cpp patches");
    return false;
  }
}

// ========================================
// TEST 3: I2C bus scan
// ========================================
bool test3_I2CScan() {
  printDivider("3 — I2C Bus Scan");

  bool foundCamera = false;
  uint8_t deviceCount = 0;

  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    uint8_t err = Wire.endTransmission();
    if (err == 0) {
      Serial.print("[INFO] Device found at 0x");
      Serial.println(addr, HEX);
      deviceCount++;
      if (addr == 0x3C) foundCamera = true;
    }
  }

  printInfo("Total I2C devices found: ", deviceCount);

  if (foundCamera) {
    printPass("OV5642 found at 0x3C");
    return true;
  } else if (deviceCount == 0) {
    printFail("No I2C devices found — check SDA/SCL wiring to pins 47/48");
    return false;
  } else {
    printFail("Devices found but not at 0x3C — camera may be at wrong address");
    return false;
  }
}

// ========================================
// TEST 4: Raw I2C chip ID
// Reads OV5642 VID/PID directly via Wire
// ========================================
bool test4_RawI2CChipID() {
  printDivider("4 — Raw I2C Chip ID");

  uint8_t addr = 0x3C;

  // Read VID (register 0x300A)
  Wire.beginTransmission(addr);
  Wire.write(0x30);
  Wire.write(0x0A);
  uint8_t err = Wire.endTransmission(false);
  delay(5);
  Wire.requestFrom((uint8_t)addr, (uint8_t)2, (uint8_t)true);
  uint8_t vid = Wire.available() ? Wire.read() : 0xFF;
  uint8_t pid = Wire.available() ? Wire.read() : 0xFF;

  printInfo("I2C write error code: ", err);
  printInfo("VID: ", vid, HEX);
  printInfo("PID: ", pid, HEX);

  if (vid == 0x56 && pid == 0x42) {
    printPass("Chip ID correct: VID=0x56 PID=0x42");
    return true;
  } else if (vid == 0xFF && pid == 0xFF) {
    printFail("All 0xFF — I2C not reaching sensor, check SDA/SCL");
    return false;
  } else if (vid == 0x00 && pid == 0x00) {
    printFail("All 0x00 — I2C bus stuck or wrong address");
    return false;
  } else {
    printFail("Wrong chip ID — unexpected sensor response");
    return false;
  }
}

// ========================================
// TEST 5: ArduCAM library chip ID
// Tests wrSensorReg16_8/rdSensorReg16_8
// ========================================
bool test5_LibraryChipID() {
  printDivider("5 — ArduCAM Library Chip ID");

  uint8_t vid = 0, pid = 0;
  myCAM.wrSensorReg16_8(0xff, 0x01);
  myCAM.rdSensorReg16_8(0x300A, &vid);
  myCAM.rdSensorReg16_8(0x300B, &pid);

  printInfo("VID: ", vid, HEX);
  printInfo("PID: ", pid, HEX);

  if (vid == 0x56 && pid == 0x42) {
    printPass("Library chip ID correct");
    return true;
  } else {
    printFail("Library chip ID wrong — check sensor_addr and rdSensorReg16_8 patch");
    return false;
  }
}

// ========================================
// TEST 6: InitCAM register verification
// Writes init sequence and spot-checks
// key registers to confirm they stuck
// ========================================
bool test6_InitCAM() {
  printDivider("6 — InitCAM Register Verification");

  Serial.println("[INFO] Running InitCAM...");
  myCAM.set_format(JPEG);
  myCAM.InitCAM();
  delay(1000);  // give sensor more time to fully initialize

  // Explicitly configure JPEG output
  myCAM.wrSensorReg16_8(0x3818, 0xa8);
  myCAM.wrSensorReg16_8(0x3621, 0x10);
  myCAM.wrSensorReg16_8(0x3801, 0xb0);
  myCAM.wrSensorReg16_8(0x4407, 0x08);  // JPEG QS for MINI_5MP_PLUS
  myCAM.wrSensorReg16_8(0x5888, 0x00);
  myCAM.wrSensorReg16_8(0x5000, 0xFF);
  delay(100);

  myCAM.OV5642_set_JPEG_size(OV5642_320x240);
  delay(1000);  // give sensor time to reconfigure

  // Verify JPEG size register
  uint8_t reg = 0;
  myCAM.rdSensorReg16_8(0x4407, &reg);
  Serial.print("[INFO] 0x4407 after size set: 0x");
  Serial.println(reg, HEX);  // should be 0x08
  delay(500);

  // Check register 0x3008 — should be 0x02 (normal operation)
  uint8_t reg3008 = 0;
  myCAM.rdSensorReg16_8(0x3008, &reg3008);
  printInfo("Reg 0x3008 (power): ", reg3008, HEX);

  // Check register 0x4407 — should be 0x08 for MINI_5MP_PLUS
  uint8_t reg4407 = 0;
  myCAM.rdSensorReg16_8(0x4407, &reg4407);
  printInfo("Reg 0x4407 (JPEG QS): ", reg4407, HEX);

  // Check register 0x5000 — should be 0xFF
  uint8_t reg5000 = 0;
  myCAM.rdSensorReg16_8(0x5000, &reg5000);
  printInfo("Reg 0x5000 (ISP ctrl): ", reg5000, HEX);

  bool pass = true;

  if (reg3008 == 0x02) {
    printPass("Sensor in normal operation mode");
  } else if (reg3008 == 0x82) {
    printFail("Sensor still in reset state — InitCAM may have failed");
    pass = false;
  } else {
    printFail("Unexpected value for reg 0x3008");
    pass = false;
  }

  if (reg4407 == 0x08) {
    printPass("MINI_5MP_PLUS register table confirmed");
  } else {
    printFail("Wrong value for 0x4407 — wrong register table may be loaded");
    pass = false;
  }

  return pass;
}

// ========================================
// TEST 7: VSYNC and capture trigger
// Checks if sensor is outputting sync
// signals and FIFO fills after capture
// ========================================
bool test7_CaptureTriger() {
  printDivider("7 — VSYNC and Capture Trigger");

  // Check VSYNC before capture — bit 0 of ARDUCHIP_TRIG
  uint8_t trigBefore = myCAM.read_reg(ARDUCHIP_TRIG);
  printInfo("TRIG before capture: ", trigBefore, HEX);

  myCAM.flush_fifo();
  myCAM.clear_fifo_flag();
  delay(100);

  uint32_t fifoBeforeCapture = myCAM.read_fifo_length();
  printInfo("FIFO length before capture: ", fifoBeforeCapture);

  myCAM.start_capture();
  Serial.println("[INFO] Capture started, polling TRIG...");

  uint32_t captureStart = millis();
  bool captureDone = false;
  uint8_t lastTrig = 0xFF;

  while (millis() - captureStart < 5000) {
    uint8_t trig = myCAM.read_reg(ARDUCHIP_TRIG);
    if (trig != lastTrig) {
      Serial.print("[INFO] TRIG changed: 0x");
      Serial.print(lastTrig, HEX);
      Serial.print(" -> 0x");
      Serial.println(trig, HEX);
      lastTrig = trig;
    }
    if (trig & CAP_DONE_MASK) {
      captureDone = true;
      Serial.print("[INFO] Capture done after ");
      Serial.print(millis() - captureStart);
      Serial.println("ms");
      break;
    }
    delay(50);
  }

  uint32_t fifoAfterCapture = myCAM.read_fifo_length();
  printInfo("FIFO length after capture: ", fifoAfterCapture);

  if (captureDone && fifoAfterCapture > 0) {
    printPass("Capture triggered and FIFO filled");
    return true;
  } else if (!captureDone && fifoAfterCapture == 0) {
    printFail("Capture never completed — sensor not outputting frames");
    printFail("Check: XCLK supply, power supply, InitCAM register table");
    return false;
  } else if (captureDone && fifoAfterCapture == 0) {
    printFail("Capture done flag set but FIFO empty — FIFO chip issue");
    return false;
  } else {
    printFail("FIFO has data but capture done never set — timing issue");
    return false;
  }
}

// ========================================
// TEST 8: Full FIFO readout
// Reads image data from FIFO into buffer
// ========================================
bool test8_FIFOReadout() {
  printDivider("8 — FIFO Readout");

  uint32_t length = myCAM.read_fifo_length();
  printInfo("FIFO length: ", length);

  if (length == 0) {
    printFail("FIFO empty — run after successful test 7");
    return false;
  }
  if (length >= MAX_FIFO_SIZE) {
    printFail("FIFO length invalid (>= MAX_FIFO_SIZE)");
    return false;
  }

  jpegLength = (length > JPEG_BUF_SIZE) ? JPEG_BUF_SIZE : length;
  if (length > JPEG_BUF_SIZE) {
    Serial.println("[WARN] Image truncated — increase JPEG_BUF_SIZE");
  }

  // Add this before the burst read loop
  Serial.print("[INFO] FIFO length just before burst read: ");
  Serial.println(myCAM.read_fifo_length());

  myCAM.CS_LOW();
  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
  myCAM.set_fifo_burst();

  // Read first 16 bytes raw with no rotation and print them
  Serial.print("[INFO] Raw first 16 bytes: ");
  for (int i = 0; i < 16; i++) {
    uint8_t byte = SPI.transfer(0x00);
    jpegBuffer[i] = byte;
    Serial.print("0x");
    if (byte < 0x10) Serial.print("0");
    Serial.print(byte, HEX);
    Serial.print(" ");
  }
  Serial.println();

  // Continue reading the rest
  for (uint32_t i = 16; i < jpegLength; i++) {
    jpegBuffer[i] = SPI.transfer(0x00);
  }
  for (uint32_t i = jpegLength; i < length; i++) {
    SPI.transfer(0x00);
  }
  SPI.endTransaction();
  myCAM.CS_HIGH();

  printInfo("Bytes read into buffer: ", jpegLength);
  printPass("FIFO readout complete");
  return true;
}

// ========================================
// TEST 9: JPEG header validation
// Checks buffer for valid JPEG markers
// ========================================
bool test9_JPEGValidation() {
  printDivider("9 — JPEG Header Validation");

  if (jpegLength < 4) {
    printFail("Buffer too small to validate");
    return false;
  }

  // Print first 16 bytes for inspection
  Serial.print("[INFO] First 16 bytes: ");
  for (int i = 0; i < 16 && i < (int)jpegLength; i++) {
    Serial.print("0x");
    if (jpegBuffer[i] < 0x10) Serial.print("0");
    Serial.print(jpegBuffer[i], HEX);
    Serial.print(" ");
  }
  Serial.println();

  // Print last 4 bytes
  Serial.print("[INFO] Last 4 bytes:   ");
  for (int i = jpegLength - 4; i < (int)jpegLength; i++) {
    Serial.print("0x");
    if (jpegBuffer[i] < 0x10) Serial.print("0");
    Serial.print(jpegBuffer[i], HEX);
    Serial.print(" ");
  }
  Serial.println();

  // Check JPEG SOI marker (0xFF 0xD8) at start
  bool validStart = (jpegBuffer[0] == 0xFF && jpegBuffer[1] == 0xD8);
  // Check JPEG EOI marker (0xFF 0xD9) at end
  bool validEnd = (jpegBuffer[jpegLength-2] == 0xFF && jpegBuffer[jpegLength-1] == 0xD9);

  if (validStart) {
    printPass("Valid JPEG SOI marker (0xFF 0xD8) found at start");
  } else {
    printFail("No JPEG SOI marker — image data corrupt or bit rotation needed");
  }

  if (validEnd) {
    printPass("Valid JPEG EOI marker (0xFF 0xD9) found at end");
  } else {
    printFail("No JPEG EOI marker — image may be truncated, increase JPEG_BUF_SIZE");
  }

  return validStart && validEnd;
}

// ========================================
// SETUP
// ========================================
void setup() {
  Serial.begin(115200);
  delay(2000);

  Serial.println();
  Serial.println("########################################");
  Serial.println("  ArduCAM OV5642 Mini 5MP Plus");
  Serial.println("  Full Diagnostic Sketch");
  Serial.println("  Adafruit Metro ESP32-S3");
  Serial.println("########################################");

  // Confirm register table
  #if defined(OV5642_MINI_5MP_PLUS)
    Serial.println("[INFO] Compiled with OV5642_MINI_5MP_PLUS register table");
  #elif defined(OV5642_MINI_5MP)
    Serial.println("[WARN] Compiled with OV5642_MINI_5MP — may be wrong table");
  #else
    Serial.println("[FAIL] No OV5642 register table defined!");
  #endif

  // Initialize hardware SPI
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);

  // Deassert all CS pins
  pinMode(CAM_CS, OUTPUT); digitalWrite(CAM_CS, HIGH);
  pinMode(TFT_CS, OUTPUT); digitalWrite(TFT_CS, HIGH);
  pinMode(SD_CS,  OUTPUT); digitalWrite(SD_CS,  HIGH);

  // Force-reset I2C bus by bit-banging
  pinMode(SDA_PIN, OUTPUT);
  pinMode(SCL_PIN, OUTPUT);
  digitalWrite(SDA_PIN, HIGH);
  digitalWrite(SCL_PIN, HIGH);
  delay(10);
  for (int i = 0; i < 9; i++) {
    digitalWrite(SCL_PIN, LOW);  delayMicroseconds(10);
    digitalWrite(SCL_PIN, HIGH); delayMicroseconds(10);
  }
  // STOP condition
  digitalWrite(SDA_PIN, LOW);  delayMicroseconds(10);
  digitalWrite(SCL_PIN, HIGH); delayMicroseconds(10);
  digitalWrite(SDA_PIN, HIGH);
  delay(50);

  // Initialize Wire
  Wire.setPins(SDA_PIN, SCL_PIN);
  Wire.begin();
  Wire.setClock(50000);
  delay(100);

  // Run all tests
  bool results[9];
  results[0] = test1_RawSPI();
  results[1] = test2_LibrarySPI();
  results[2] = test3_I2CScan();
  results[3] = test4_RawI2CChipID();
  results[4] = test5_LibraryChipID();
  results[5] = test6_InitCAM();
  results[6] = test7_CaptureTriger();

  // Only run readout and validation if capture succeeded
  if (results[6]) {
    results[7] = test8_FIFOReadout();
    results[8] = results[7] ? test9_JPEGValidation() : false;
  } else {
    results[7] = false;
    results[8] = false;
  }

  // Summary
  Serial.println();
  Serial.println("========================================");
  Serial.println("  DIAGNOSTIC SUMMARY");
  Serial.println("========================================");
  const char* testNames[] = {
    "1  Raw SPI",
    "2  Library SPI",
    "3  I2C Scan",
    "4  Raw I2C Chip ID",
    "5  Library Chip ID",
    "6  InitCAM registers",
    "7  Capture trigger",
    "8  FIFO readout",
    "9  JPEG validation"
  };
  for (int i = 0; i < 9; i++) {
    Serial.print(results[i] ? "[PASS] " : "[FAIL] ");
    Serial.println(testNames[i]);
  }
  Serial.println("========================================");
}

void loop() {
  // All tests run once in setup
  // Nothing to do in loop
}