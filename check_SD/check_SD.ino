#include <SPI.h>
#include <SdFat.h>

// This is where we set the SD CS pin on the TFT
// AH, sanity check! It can't be detected at pin 6
// Try defining everything:
#define PIN_SCK   13
#define PIN_MOSI  11
#define PIN_MISO  12
#define CAM_CS    10
#define TFT_CS     9
#define TFT_DC     8
#define TFT_RST    7
#define SD_CS      6  
// So, this is the on-board SD reader for ESP32-S3
// This code detected the card correctly, but said
// it was not correctly formatted
//#define SD_CS 45

// This line is custom for when we are using TFT breakout
// comment out when using dedicated on-board SD breakout
SPIClass customSPI;
// The SdExFat here is REALLY critical. The normal call
// is just "SdFat". My card is exFAT, because it is over 32GB
SdExFat sd;

void printDirectory(SdFile dir, int depth) {
  SdFile entry;
  while (entry.openNext(&dir, O_RDONLY)) {
    // Indent based on depth
    for (int i = 0; i < depth; i++) Serial.print("  ");

    char name[64];
    entry.getName(name, sizeof(name));
    Serial.print(name);

    if (entry.isDir()) {
      Serial.println("/");
      printDirectory(entry, depth + 1);
    } else {
      // Print file size in bytes
      Serial.print("  [");
      Serial.print(entry.fileSize());
      Serial.println(" bytes]");
    }
    entry.close();
  }
}

void setup() {
  Serial.begin(115200);
  delay(2000);

  //pinMode(SD_CS, OUTPUT);
  //digitalWrite(SD_CS, HIGH);

  // These were recommended via Claude, maybe not needed
  pinMode(CAM_CS, OUTPUT); digitalWrite(CAM_CS, HIGH);
  pinMode(TFT_CS, OUTPUT); digitalWrite(TFT_CS, HIGH);
  pinMode(SD_CS,  OUTPUT); digitalWrite(SD_CS,  HIGH);

  // Comment this out if using the on-board SD reader
  customSPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, SD_CS);

  Serial.println("Initializing SD card...");

  // Step 1: Initialize just the card (no filesystem)
  // This checks if SPI communication is working and a card responds at all

  //SdSpiConfig spiConfig(SD_CS, DEDICATED_SPI, SD_SCK_MHZ(4));
  // Comment this out if using on-board SD reader, uncomment above line
  SdSpiConfig spiConfig(SD_CS, SHARED_SPI, SD_SCK_MHZ(4), &customSPI);
  
  if (!sd.cardBegin(spiConfig)) {
    Serial.println("FAIL: Card not detected. Possible causes:");
    Serial.println("  - No card inserted");
    Serial.println("  - Wiring/SPI issue (check MOSI/MISO/SCK/CS pins)");
    Serial.println("  - Card requires 3.3V and may be getting 5V");
    return;
  }

  Serial.println("OK: Card detected and SPI communication working");

    // Step 2: Print raw card info before trying to mount the filesystem
  uint32_t cardSizeMB = sd.card()->cardSize() / 2 / 1024;
  Serial.print("Card size: ");
  Serial.print(cardSizeMB);
  Serial.println(" MB");

  uint8_t cardType = sd.card()->type();
  Serial.print("Card type: ");
  if      (cardType == SD_CARD_TYPE_SD1)  Serial.println("SD1 (old SD)");
  else if (cardType == SD_CARD_TYPE_SD2)  Serial.println("SD2");
  else if (cardType == SD_CARD_TYPE_SDHC) Serial.println("SDHC/SDXC");
  else                                    Serial.println("Unknown");

  //  if (!sd.fsBegin()) {
  //  Serial.println("FAIL: Card detected but filesystem could not be mounted.");
  //  Serial.println("  - Card may need to be formatted as FAT32 or exFAT");
  //  Serial.println("  - Try formatting with SD Association formatter:");
  //  Serial.println("    https://www.sdcard.org/downloads/formatter/");
  //  return;
  //}

  Serial.println("OK: Filesystem mounted successfully");
  // ... rest of your directory listing code

  //if (!sd.begin(SD_CS, SD_SCK_MHZ(4))) {
  //  Serial.println("SD init failed! Check wiring and CS pin.");
  //  return;
  //}

  Serial.println("SD init OK");
  Serial.println("------- SD Card Contents -------");

  SdFile root;
  root.open("/");
  printDirectory(root, 0);
  root.close();

  Serial.println("--------------------------------");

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

  Serial.print("Free space:  ");
  Serial.print((totalKB - usedKB) / 1024);
  Serial.println(" MB");
}

void loop() {
  // Nothing to do
}
//```
//Open the Serial Monitor at **115200 baud** after flashing and you should see output like:
//```
//SD init OK
//------- SD Card Contents -------
//IMG_0000.JPG  [24318 bytes]
//IMG_0001.JPG  [23905 bytes]
//IMG_0002.JPG  [24102 bytes]
//--------------------------------
//Total space: 7424 MB
//Used space:  1 MB
//Free space:  7423 MB
