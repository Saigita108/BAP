#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PN532.h>
#include <esp_task_wdt.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include <esp_log.h>
#define SDA_PIN 8
#define SCL_PIN 9
#define PN532_IRQ 4
#define PN532_RESET 5
#define WATCHDOG_SECONDS 5
Adafruit_PN532 nfc(PN532_IRQ, PN532_RESET, &Wire);
uint8_t lastUid[7];
uint8_t lastUidLength = 0;

// Bluetooth (BLE): the phone connects to "Boektopia-Animals" and reads the counter.
// The counter characteristic holds the count as text (e.g. "12") and notifies
// the phone every time it changes.
#define BLE_NAME "Boektopia-Animals"
#define SERVICE_UUID "6f1c0001-3b5e-4a8e-9a43-b0e7c1a2d001"
#define COUNTER_UUID "6f1c0002-3b5e-4a8e-9a43-b0e7c1a2d001"
BLECharacteristic *counterChar = nullptr;
unsigned long animalScans = 0; // tags scanned that contained an animal

// The display page sends "busy" while an animal is on screen and "idle" when
// it's back to "Scan a tag...". Scans during "busy" are not counted, just like
// the display ignores them. Without the display connected, every scan counts.
#define DISPLAY_BUSY_MAX_MS 60000 // safety: forget "busy" if the display goes quiet
bool displayBusy = false;
unsigned long displayBusySince = 0;
String displayLine = "";

void readDisplay()
{
  while (Serial.available())
  {
    char c = Serial.read();
    if (c == '\n')
    {
      displayLine.trim();
      if (displayLine == "busy")
      {
        displayBusy = true;
        displayBusySince = millis();
      }
      else if (displayLine == "idle")
      {
        displayBusy = false;
      }
      displayLine = "";
    }
    else if (displayLine.length() < 16)
    {
      displayLine += c;
    }
  }
  if (displayBusy && millis() - displayBusySince > DISPLAY_BUSY_MAX_MS)
    displayBusy = false;
}

// Restart advertising when the phone disconnects, so it can connect again
class ServerCallbacks : public BLEServerCallbacks
{
  void onDisconnect(BLEServer *server) override
  {
    BLEDevice::startAdvertising();
  }
};

void startBluetooth()
{
  BLEDevice::init(BLE_NAME);
  BLEServer *server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());
  BLEService *service = server->createService(SERVICE_UUID);
  counterChar = service->createCharacteristic(
      COUNTER_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  counterChar->addDescriptor(new BLE2902()); // lets the phone turn on notifications
  counterChar->setValue("0");
  service->start();
  BLEAdvertising *advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(SERVICE_UUID);
  advertising->setScanResponse(true);
  BLEDevice::startAdvertising();
  Serial.println("Bluetooth started: " BLE_NAME);
}

// Send the new count to the phone
void sendCount()
{
  String value = String(animalScans);
  counterChar->setValue(value.c_str());
  counterChar->notify();
}

// Keep listening to the display while waiting
void waitAndListen(unsigned long ms)
{
  unsigned long start = millis();
  while (millis() - start < ms)
  {
    readDisplay();
    delay(2);
  }
}

// Hardware-reset the PN532 so it's in a clean state
void resetReader()
{
  nfc.begin(); // pulses the RESET pin
  nfc.SAMConfig();
}
void setup()
{
  Serial.begin(115200);
  esp_log_level_set("*", ESP_LOG_NONE); // no system messages on Serial
  delay(2000);

  Serial.println("Starting ESP32-S3...");

  startBluetooth();

  Wire.begin(SDA_PIN, SCL_PIN);
  // Watchdog: reboot the board if loop() ever stops running
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t wdtConfig = {
      .timeout_ms = WATCHDOG_SECONDS * 1000,
      .idle_core_mask = 0,
      .trigger_panic = true};
  esp_task_wdt_reconfigure(&wdtConfig);
#else
  esp_task_wdt_init(WATCHDOG_SECONDS, true);
#endif
  esp_task_wdt_add(NULL);
  resetReader();
  Serial.println("Scan NFC tag...");
}
void loop()
{
  esp_task_wdt_reset(); // tell the watchdog we're still alive
  readDisplay();
  uint8_t uid[7];
  uint8_t uidLength = 0;
  if (!nfc.readPassiveTargetID(
          PN532_MIFARE_ISO14443A,
          uid,
          &uidLength,
          500))
  {
    lastUidLength = 0;
    resetReader();
    return;
  }
  // Same tag still on the reader: don't print it again
  if (uidLength == lastUidLength &&
      memcmp(uid, lastUid, uidLength) == 0)
  {
    waitAndListen(300);
    return;
  }
  memcpy(lastUid, uid, uidLength);
  lastUidLength = uidLength;
  // Read NFC tag memory
  uint8_t memory[512] = {0};
  uint8_t pageData[4];
  int total = 0;
  for (int page = 4; page < 132; page++)
  {
    if (!nfc.ntag2xx_ReadPage(page, pageData))
      break;
    memcpy(memory + total, pageData, 4);
    total += 4;
    // 0xFE = end of NDEF data, no need to read further
    if (memchr(pageData, 0xFE, 4))
      break;
  }
  // Search for NDEF Text Record
  for (int i = 1; i < total - 7; i++)
  {
    if (memory[i] == 0x54)
    {
      // NDEF Text Record payload
      int payloadLength = memory[i - 1];
      int languageLength = memory[i + 1] & 0x3F;
      int textStart = i + 2 + languageLength;
      int textLength = payloadLength - 1 - languageLength;
      if (textLength <= 0 ||
          textStart + textLength > total)
      {
        continue;
      }
      String text = "";
      for (int j = 0; j < textLength; j++)
      {
        text += (char)memory[textStart + j];
      }
      Serial.print("ANIMAL:"); // marks the line as an animal for the display
      Serial.println(text);
      if (!displayBusy)
      {
        animalScans++; // a tag with an animal was scanned and shown
        sendCount();
      }
      break;
    }
  }
  waitAndListen(300);
}
