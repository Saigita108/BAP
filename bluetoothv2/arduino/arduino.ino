#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PN532.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <esp_task_wdt.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include <esp_log.h>
//trying to deploy....

#define SDA_PIN 8
#define SCL_PIN 9
#define PN532_IRQ 4
#define PN532_RESET 5
#define NFC_TIMEOUT_MS 100
#define WATCHDOG_SECONDS 5
#define BUTTON_PIN 10
#define BUTTON_DEBOUNCE_MS 1000
#define GYRO_SDA_PIN 13
#define GYRO_SCL_PIN 12
#define GYRO_CHECK_MS 50
#define OPEN_X 3.51
#define OPEN_Y 0.17
#define OPEN_Z 8.18
#define CLOSED_ANGLE 70
#define OPEN_ANGLE 35
#define KLEP_STABLE_MS 100
#define GYRO_RETRY_MS 3000
#define RED_PIN 39
#define GREEN_PIN 40
#define BLUE_PIN 41
#define BRIGHTNESS 50
#define ERROR_SHOW_MS 8000

Adafruit_PN532 nfc(PN532_IRQ, PN532_RESET, &Wire);
uint8_t lastUid[7];
uint8_t lastUidLength = 0;

Adafruit_MPU6050 mpu;
bool gyroOk = false;
unsigned long lastGyroCheck = 0;
unsigned long lastGyroRetry = 0;
float openX = OPEN_X, openY = OPEN_Y, openZ = OPEN_Z;
bool klepClosed = false;
unsigned long klepChangeSince = 0;

bool hasPending = false;
String pendingAnimal = "";
uint8_t pendingUid[7];
uint8_t pendingUidLength = 0;

// Bluetooth (BLE): the phone page connects to "Boektopia" and gets the state
// as text "count,busy,full,error", e.g. "3,1,0,0", every time it changes.
// These UUIDs must be the same in phone/script.js
#define BLE_NAME "Boektopia"
#define SERVICE_UUID "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define STATE_UUID "6e400003-b5a3-f393-e0a9-e50e24dcca9e"
BLECharacteristic *stateCharacteristic = nullptr;
String stateSent = "";
unsigned long animalScans = 0;

bool errorShowing = false;
unsigned long errorSince = 0;

#define MAX_TAGS 100
#define WIN_COUNT 5 // this many magic books found = win
uint8_t savedUids[MAX_TAGS][7];
uint8_t savedUidLengths[MAX_TAGS];
int savedCount = 0;

bool allAnimalsFree()
{
  return savedCount >= WIN_COUNT;
}

bool isSaved(uint8_t *uid, uint8_t uidLength)
{
  for (int i = 0; i < savedCount; i++)
    if (savedUidLengths[i] == uidLength && memcmp(savedUids[i], uid, uidLength) == 0)
      return true;
  return false;
}

void saveUid(uint8_t *uid, uint8_t uidLength)
{
  memcpy(savedUids[savedCount], uid, uidLength);
  savedUidLengths[savedCount] = uidLength;
  savedCount++;
}

#define DISPLAY_BUSY_MAX_MS 60000
bool displayBusy = false;
String currentAnimal = "";
unsigned long displayBusySince = 0;
String displayLine = "";

void resetInstallation()
{
  savedCount = 0;
  animalScans = 0;
  lastUidLength = 0;
  displayBusy = false;
  currentAnimal = "";
  hasPending = false;
  errorShowing = false;
}

void setPending(uint8_t *uid, uint8_t uidLength, String animal)
{
  pendingAnimal = animal;
  memcpy(pendingUid, uid, uidLength);
  pendingUidLength = uidLength;
  hasPending = true;
}

int showPending()
{
  if (!hasPending)
    return 0;
  hasPending = false;
  if (isSaved(pendingUid, pendingUidLength) || allAnimalsFree())
    return 0;
  saveUid(pendingUid, pendingUidLength);
  Serial.print("ANIMAL:");
  Serial.println(pendingAnimal);
  animalScans++;
  errorShowing = false;
  if (allAnimalsFree())
    Serial.println("WIN"); // the display plays the win animation after this animal
  return 1;
}

volatile bool buttonPressed = false;
volatile unsigned long lastButtonPress = 0;

void IRAM_ATTR onButton()
{
  unsigned long now = millis();
  if (now - lastButtonPress > BUTTON_DEBOUNCE_MS)
  {
    lastButtonPress = now;
    buttonPressed = true;
  }
}

void checkButton()
{
  if (!buttonPressed)
    return;
  buttonPressed = false;
  resetInstallation();
  Serial.println("RESET");
}

void readDisplay()
{
  while (Serial.available())
  {
    char c = Serial.read();
    if (c == '\n')
    {
      displayLine.trim();
      if (displayLine.startsWith("busy"))
      {
        displayBusy = true;
        displayBusySince = millis();
        currentAnimal = displayLine.length() > 5 ? displayLine.substring(5) : "";
        currentAnimal.toLowerCase();
      }
      else if (displayLine == "idle")
      {
        displayBusy = false;
      }
      else if (displayLine == "reset")
      {
        resetInstallation();
      }
      displayLine = "";
    }
    else if (displayLine.length() < 40)
    {
      displayLine += c;
    }
  }
  if (displayBusy && millis() - displayBusySince > DISPLAY_BUSY_MAX_MS)
    displayBusy = false;
}

float klepAngle(sensors_event_t &a)
{
  float x = a.acceleration.x, y = a.acceleration.y, z = a.acceleration.z;
  float length = sqrt(x * x + y * y + z * z) * sqrt(openX * openX + openY * openY + openZ * openZ);
  if (length < 0.01)
    return 0;
  float cosAngle = (x * openX + y * openY + z * openZ) / length;
  return acos(constrain(cosAngle, -1.0, 1.0)) * 180.0 / PI;
}

bool startGyro()
{
  if (!mpu.begin(MPU6050_I2CADDR_DEFAULT, &Wire1))
    return false;
  mpu.setAccelerometerRange(MPU6050_RANGE_4_G);
  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
  delay(100);
  klepClosed = false;
  klepChangeSince = 0;
  return true;
}

void checkGyro()
{
  if (!gyroOk)
  {
    if (millis() - lastGyroRetry < GYRO_RETRY_MS)
      return;
    lastGyroRetry = millis();
    gyroOk = startGyro();
    Serial.println(gyroOk ? "MPU6050 connected!"
                          : "MPU6050 not found! Check SDA=11, SCL=12, VCC and GND. No animals until it works.");
    return;
  }
  if (millis() - lastGyroCheck < GYRO_CHECK_MS)
    return;
  lastGyroCheck = millis();
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);
  float angle = klepAngle(a);
  bool closedNow = klepClosed ? angle > OPEN_ANGLE : angle > CLOSED_ANGLE;
  if (closedNow == klepClosed)
  {
    klepChangeSince = 0;
    return;
  }
  if (klepChangeSince == 0)
  {
    klepChangeSince = millis();
    return;
  }
  if (millis() - klepChangeSince < KLEP_STABLE_MS)
    return;
  klepChangeSince = 0;
  klepClosed = closedNow;
  Serial.print(klepClosed ? "KLEP:closed " : "KLEP:open ");
  Serial.print(angle, 0);
  Serial.println(" degrees");
  if (!klepClosed)
    return;
  if (showPending() == 0 && !allAnimalsFree())
  {
    errorShowing = true;
    errorSince = millis();
    Serial.println("Klep closed without a magic book");
  }
}

bool errorActive()
{
  if (errorShowing && millis() - errorSince > ERROR_SHOW_MS)
    errorShowing = false;
  return errorShowing;
}

void setColor(int red, int green, int blue)
{
  analogWrite(RED_PIN, red * BRIGHTNESS / 100);
  analogWrite(GREEN_PIN, green * BRIGHTNESS / 100);
  analogWrite(BLUE_PIN, blue * BRIGHTNESS / 100);
}

struct AnimalColor
{
  const char *name;
  int red, green, blue;
};
AnimalColor animalColors[] = {
    {"kitsune", 255, 20, 100},
    {"pegasus", 255, 70, 0},
    {"zeepaard", 0, 200, 150},
    {"jackalope", 0, 20, 170},
};
#define IDLE_COLOR 255, 140, 60
#define UNKNOWN_COLOR 255, 255, 255

String lightsShown = "-";
void updateLights()
{
  String want = displayBusy ? currentAnimal : "idle";
  if (want == lightsShown)
    return;
  lightsShown = want;
  if (!displayBusy)
  {
    setColor(IDLE_COLOR);
    return;
  }
  for (AnimalColor &c : animalColors)
  {
    if (currentAnimal == c.name)
    {
      setColor(c.red, c.green, c.blue);
      return;
    }
  }
  setColor(UNKNOWN_COLOR);
}

String currentState()
{
  return String(animalScans) +
         (displayBusy ? ",1" : ",0") +
         (allAnimalsFree() ? ",1" : ",0") +
         (errorActive() ? ",1" : ",0");
}

// Send the state to every connected phone, only when it changed
void sendState()
{
  if (!stateCharacteristic)
    return;
  String state = currentState();
  if (state == stateSent)
    return;
  stateSent = state;
  stateCharacteristic->setValue(state.c_str());
  stateCharacteristic->notify();
}

// Keep advertising, so more phones can connect and a phone can reconnect
class PhoneCallbacks : public BLEServerCallbacks
{
  void onConnect(BLEServer *server) override
  {
    Serial.println("Phone connected");
    BLEDevice::startAdvertising();
  }
  void onDisconnect(BLEServer *server) override
  {
    Serial.println("Phone disconnected");
    BLEDevice::startAdvertising();
  }
};

void startBluetooth()
{
  BLEDevice::init(BLE_NAME);
  BLEServer *bleServer = BLEDevice::createServer();
  bleServer->setCallbacks(new PhoneCallbacks());
  BLEService *service = bleServer->createService(SERVICE_UUID);
  stateCharacteristic = service->createCharacteristic(
      STATE_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  stateCharacteristic->addDescriptor(new BLE2902());
  stateSent = currentState();
  stateCharacteristic->setValue(stateSent.c_str());
  service->start();
  BLEAdvertising *advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(SERVICE_UUID);
  advertising->setScanResponse(true);
  BLEDevice::startAdvertising();
  Serial.println("Bluetooth started as \"" BLE_NAME "\"");
}

void waitAndServe(unsigned long ms)
{
  unsigned long start = millis();
  while (millis() - start < ms)
  {
    readDisplay();
    checkButton();
    checkGyro();
    updateLights();
    sendState();
    delay(2);
  }
}

void resetReader()
{
  nfc.begin();
  nfc.SAMConfig();
}

void setup()
{
  Serial.begin(115200);
  esp_log_level_set("*", ESP_LOG_NONE);
  delay(2000);

  Serial.println("Starting ESP32-S3...");

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), onButton, FALLING);

  pinMode(RED_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  pinMode(BLUE_PIN, OUTPUT);
  updateLights();

  startBluetooth();

  Wire.begin(SDA_PIN, SCL_PIN);

  Wire1.begin(GYRO_SDA_PIN, GYRO_SCL_PIN);
  Serial.println("Starting MPU6050...");
  gyroOk = startGyro();
  lastGyroRetry = millis();
  Serial.println(gyroOk ? "MPU6050 connected!"
                        : "MPU6050 not found! Check SDA=11, SCL=12, VCC and GND. No animals until it works.");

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
  esp_task_wdt_reset();
  readDisplay();
  checkButton();
  checkGyro();
  updateLights();
  sendState();
  uint8_t uid[7];
  uint8_t uidLength = 0;
  if (!nfc.readPassiveTargetID(
          PN532_MIFARE_ISO14443A,
          uid,
          &uidLength,
          NFC_TIMEOUT_MS))
  {
    lastUidLength = 0;
    resetReader();
    return;
  }
  if (uidLength == lastUidLength &&
      memcmp(uid, lastUid, uidLength) == 0)
  {
    waitAndServe(300);
    return;
  }
  memcpy(lastUid, uid, uidLength);
  lastUidLength = uidLength;
  if (isSaved(uid, uidLength) || allAnimalsFree())
  {
    waitAndServe(300);
    return;
  }
  uint8_t memory[512] = {0};
  uint8_t pageData[4];
  int total = 0;
  for (int page = 4; page < 132; page++)
  {
    if (!nfc.ntag2xx_ReadPage(page, pageData))
      break;
    memcpy(memory + total, pageData, 4);
    total += 4;
    if (memchr(pageData, 0xFE, 4))
      break;
  }
  for (int i = 1; i < total - 7; i++)
  {
    if (memory[i] == 0x54)
    {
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
      if (hasPending)
      {
        Serial.print("Dropped ");
        Serial.print(pendingAnimal);
        Serial.println(" (klep was not closed)");
      }
      setPending(uid, uidLength, text);
      Serial.print("Book scanned: ");
      Serial.print(text);
      Serial.println(", waiting for the klep to close");
      break;
    }
  }
  waitAndServe(300);
}
