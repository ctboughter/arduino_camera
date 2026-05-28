#include <SPI.h>
#include <SdFat.h>

#define PIN_SCK   13
#define PIN_MOSI  11
#define PIN_MISO  12
#define SD_CS      5

SdFat sd;

void setup() {
  Serial.begin(115200);
  delay(2000);

  pinMode(5,  OUTPUT); digitalWrite(5,  HIGH);  // SD_CS
  pinMode(9,  OUTPUT); digitalWrite(9,  HIGH);  // TFT_CS
  pinMode(10, OUTPUT); digitalWrite(10, HIGH);  // CAM_CS

  Serial.println("Initializing SD card...");

  SPIClass customSPI(FSPI);
  customSPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, SD_CS);

  SdSpiConfig spiConfig(SD_CS, SHARED_SPI, SD_SCK_MHZ(1), &customSPI);

  if (!sd.cardBegin(spiConfig)) {
    Serial.println("FAIL: Card not detected.");
    sd.initErrorPrint(&Serial);
    return;
  }

  Serial.println("OK: Card detected!");

  //if (!sd.fsBegin()) {
  //  Serial.println("FAIL: Filesystem could not be mounted.");
  //  return;
  //}

  Serial.println("OK: Filesystem mounted!");
}

void loop() {}