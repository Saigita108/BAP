#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PN532.h>
#include <esp_task_wdt.h>
#define SDA_PIN 8
#define SCL_PIN 9
#define PN532_IRQ 4
#define PN532_RESET 5
#define WATCHDOG_SECONDS 5
Adafruit_PN532 nfc(PN532_IRQ, PN532_RESET, &Wire);
uint8_t lastUid[7];
uint8_t lastUidLength = 0;
// Hardware-reset the PN532 so it's in a clean state
void resetReader()
{
  nfc.begin(); // pulses the RESET pin
  nfc.SAMConfig();
}
void setup()
{
  Serial.begin(115200);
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
    delay(300);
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
      Serial.println(text);
      break;
    }
  }
  delay(300);
}
