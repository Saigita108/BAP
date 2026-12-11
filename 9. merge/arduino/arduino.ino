#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PN532.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <esp_task_wdt.h>
#include <WiFi.h>
#include <WebServer.h>
#include <esp_log.h>
#include "phone_page.h" // the phone screens (made by phone/build.py)

// NFC reader
#define SDA_PIN 8
#define SCL_PIN 9
#define PN532_IRQ 4
#define PN532_RESET 5
#define NFC_TIMEOUT_MS 100 // short, so the klep (gyroscope) is checked often
#define WATCHDOG_SECONDS 5
// Reset button: one leg on GPIO 10, the other leg on GND (internal pull-up is used)
#define BUTTON_PIN 10
#define BUTTON_DEBOUNCE_MS 1000 // ignore extra presses within 1 second
// Gyroscope (MPU6050) on the klep, on its own I2C bus
#define GYRO_SDA_PIN 13
#define GYRO_SCL_PIN 12
#define GYRO_CHECK_MS 50
// Any big movement of the klep counts, in any direction:
#define MOVE_ANGLE 25     // tilted more than this (degrees) away from where it was resting...
#define MOVE_SPEED 120    // ...or turned faster than this (degrees per second)
#define STILL_SPEED 15    // slower than this = the klep is not moving
#define SETTLE_MS 500     // still this long = the klep is resting in its new position
#define NO_ERROR_AFTER_ANIMAL_MS 15000 // movements right after an animal (e.g. opening the klep again) give no error
#define GYRO_RETRY_MS 3000 // gyroscope not found: try again this often
// RGB LED strip pins
#define RED_PIN 39
#define GREEN_PIN 40
#define BLUE_PIN 41
// Phone: how long "Oeps! Dit klopt niet..." stays when the klep closed without a book
#define ERROR_SHOW_MS 8000

Adafruit_PN532 nfc(PN532_IRQ, PN532_RESET, &Wire);
uint8_t lastUid[7];
uint8_t lastUidLength = 0;

Adafruit_MPU6050 mpu;
bool gyroOk = false;
unsigned long lastGyroCheck = 0;
unsigned long lastGyroRetry = 0;
float restX, restY, restZ; // direction of gravity while the klep is resting
bool klepMoving = false;
unsigned long stillSince = 0;
unsigned long lastAnimalShown = 0;

// The last book scanned while the klep is open: its animal is shown once the klep closes.
// Scanning another book before closing replaces it, so only the LAST book counts.
bool hasPending = false;
String pendingAnimal = "";
uint8_t pendingUid[7];
uint8_t pendingUidLength = 0;

// Wi-Fi network made by the ESP32 (phone connects to it, open http://192.168.4.1)
const char *wifiName = "Boektopia-Animals";
const char *wifiPassword = "Boektopia2026";
WebServer server(80);
unsigned long animalScans = 0; // tags scanned that contained an animal

// Klep closed but no new book was scanned: phone shows the error screen
bool errorShowing = false;
unsigned long errorSince = 0;

// UIDs of tags that already showed their animal. Each tag shows only once.
// The list lives in memory, so restarting the ESP32 clears it.
#define MAX_TAGS 100
uint8_t savedUids[MAX_TAGS][7];
uint8_t savedUidLengths[MAX_TAGS];
int savedCount = 0;

bool allAnimalsFree() // list is full: no more animals are shown
{
  return savedCount >= MAX_TAGS;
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

// The display page sends "busy:kitsune" while an animal is on screen and "idle"
// when it's back to the idle animation. The LEDs and the phone follow this.
#define DISPLAY_BUSY_MAX_MS 60000 // safety: forget "busy" if the display goes quiet
bool displayBusy = false;
String currentAnimal = ""; // the animal on screen
unsigned long displayBusySince = 0;
String displayLine = "";

// Start over: forget all scanned tags and set the counter back to 0.
// Works at any moment, also before all 100 animals are free.
void resetInstallation()
{
  savedCount = 0;
  animalScans = 0;
  lastUidLength = 0; // a tag still on the reader is read again
  displayBusy = false;
  currentAnimal = "";
  hasPending = false;
  errorShowing = false;
}

// Remember this book as the one to show; it replaces any book scanned before it
void setPending(uint8_t *uid, uint8_t uidLength, String animal)
{
  pendingAnimal = animal;
  memcpy(pendingUid, uid, uidLength);
  pendingUidLength = uidLength;
  hasPending = true;
}

// Send the waiting animal to the display and count it.
// Returns how many animals were really shown (0 or 1).
int showPending()
{
  if (!hasPending)
    return 0;
  hasPending = false;
  if (isSaved(pendingUid, pendingUidLength) || allAnimalsFree())
    return 0;
  saveUid(pendingUid, pendingUidLength);
  Serial.print("ANIMAL:"); // marks the line as an animal for the display
  Serial.println(pendingAnimal);
  animalScans++;
  errorShowing = false; // a real animal: no error
  return 1;
}

// The button is caught with an interrupt, so a press is never missed,
// even while the reader is busy waiting for a tag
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
  Serial.println("RESET"); // tells the display to empty its queue too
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
        // "busy:kitsune" = an animal is playing, and which one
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
        // Reset on the display: forget all scanned tags, counter back to 0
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

// ---------- Gyroscope: is the klep open or closed? ----------

// Angle between gravity now and gravity while the klep was resting (any direction)
float klepAngle(sensors_event_t &a)
{
  float x = a.acceleration.x, y = a.acceleration.y, z = a.acceleration.z;
  float length = sqrt(x * x + y * y + z * z) * sqrt(restX * restX + restY * restY + restZ * restZ);
  if (length < 0.01)
    return 0;
  float cosAngle = (x * restX + y * restY + z * restZ) / length;
  return acos(constrain(cosAngle, -1.0, 1.0)) * 180.0 / PI;
}

// How fast the klep is turning, in degrees per second (any axis)
float klepSpeed(sensors_event_t &g)
{
  float x = g.gyro.x, y = g.gyro.y, z = g.gyro.z;
  return sqrt(x * x + y * y + z * z) * 180.0 / PI;
}

// Remember the position the klep is resting in now
void calibrateRest()
{
  restX = restY = restZ = 0;
  for (int i = 0; i < 20; i++)
  {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);
    restX += a.acceleration.x;
    restY += a.acceleration.y;
    restZ += a.acceleration.z;
    delay(10);
  }
  restX /= 20;
  restY /= 20;
  restZ /= 20;
}

// Connect to the gyroscope and remember the open position of the klep
bool startGyro()
{
  if (!mpu.begin(MPU6050_I2CADDR_DEFAULT, &Wire1))
    return false;
  mpu.setAccelerometerRange(MPU6050_RANGE_4_G);
  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
  delay(100);
  calibrateRest();
  klepMoving = false;
  stillSince = 0;
  return true;
}

void checkGyro()
{
  // No gyroscope: keep trying. Animals are NOT shown until it works,
  // because only closing the klep may show an animal.
  if (!gyroOk)
  {
    if (millis() - lastGyroRetry < GYRO_RETRY_MS)
      return;
    lastGyroRetry = millis();
    gyroOk = startGyro();
    Serial.println(gyroOk ? "MPU6050 connected! Klep resting position saved."
                          : "MPU6050 not found! Check SDA=11, SCL=12, VCC and GND. No animals until it works.");
    return;
  }
  if (millis() - lastGyroCheck < GYRO_CHECK_MS)
    return;
  lastGyroCheck = millis();
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);
  float angle = klepAngle(a);
  float speed = klepSpeed(g);

  if (klepMoving)
  {
    // Wait until the klep is still again, then remember its new resting position
    if (speed > STILL_SPEED)
    {
      stillSince = 0;
      return;
    }
    if (stillSince == 0)
      stillSince = millis();
    if (millis() - stillSince < SETTLE_MS)
      return;
    restX = a.acceleration.x;
    restY = a.acceleration.y;
    restZ = a.acceleration.z;
    klepMoving = false;
    Serial.println("KLEP:still");
    return;
  }

  // Not a big movement: nothing happens
  if (angle < MOVE_ANGLE && speed < MOVE_SPEED)
    return;

  // Big movement (any direction): show the animal of the last book that was scanned
  klepMoving = true;
  stillSince = 0;
  Serial.print("KLEP:moved ");
  Serial.print(angle, 0);
  Serial.print(" degrees, ");
  Serial.print(speed, 0);
  Serial.println(" degrees/s");
  if (showPending() == 1)
  {
    lastAnimalShown = millis();
    return;
  }
  // No (new) magic book scanned? Then the phone shows the error screen,
  // unless an animal was just shown (e.g. the klep is being opened again).
  if (!allAnimalsFree() &&
      (lastAnimalShown == 0 || millis() - lastAnimalShown > NO_ERROR_AFTER_ANIMAL_MS))
  {
    errorShowing = true;
    errorSince = millis();
    Serial.println("Klep moved without a magic book");
  }
}

bool errorActive()
{
  if (errorShowing && millis() - errorSince > ERROR_SHOW_MS)
    errorShowing = false;
  return errorShowing;
}

// ---------- LED strip ----------

// Set the LED strip to a colour (0-255 per colour)
void setColor(int red, int green, int blue)
{
  analogWrite(RED_PIN, red);
  analogWrite(GREEN_PIN, green);
  analogWrite(BLUE_PIN, blue);
}

// Lights follow the display: each animal has its own colour
struct AnimalColor
{
  const char *name;
  int red, green, blue;
};
AnimalColor animalColors[] = {
    {"kitsune", 255, 20, 100}, // pink
    {"pegasus", 255, 70, 0},   // orange
    {"zeepaard", 0, 200, 150}, // green-blue
    {"jackalope", 0, 20, 170}, // darker, saturated blue
};
#define IDLE_COLOR 255, 140, 60     // idle animation: warm white
#define UNKNOWN_COLOR 255, 255, 255 // an animal without its own colour: white

String lightsShown = "-"; // what the LEDs show now ("-" = nothing yet)
void updateLights()
{
  String want = displayBusy ? currentAnimal : "idle";
  if (want == lightsShown)
    return; // only change the LEDs when something changed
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

// ---------- Phone ----------

// The phone page asks this every half second.
// Answer looks like "12,1,0,0": count, animal playing, all 100 free, error
void sendState()
{
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain",
              String(animalScans) +
                  (displayBusy ? ",1" : ",0") +
                  (allAnimalsFree() ? ",1" : ",0") +
                  (errorActive() ? ",1" : ",0"));
}

// The whole phone page (screens, pictures and font) is one file,
// so the phone only has to ask once
void sendPhonePage()
{
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html", (const char *)PHONE_PAGE, PHONE_PAGE_LEN);
}

void setupPhonePages()
{
  server.on("/", sendPhonePage);
  server.on("/state", sendState);
  server.onNotFound(sendPhonePage); // any other address on the ESP also opens the page
}

// Answer the phone while waiting, so the page stays responsive
void waitAndServe(unsigned long ms)
{
  unsigned long start = millis();
  while (millis() - start < ms)
  {
    server.handleClient();
    readDisplay();
    checkButton();
    checkGyro();
    updateLights();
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
  esp_log_level_set("*", ESP_LOG_NONE); // no Wi-Fi/system messages on Serial
  delay(2000);

  Serial.println("Starting ESP32-S3...");

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), onButton, FALLING);

  // LED strip: start with the idle colour
  pinMode(RED_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  pinMode(BLUE_PIN, OUTPUT);
  updateLights();

  WiFi.mode(WIFI_AP);
  if (WiFi.softAP(wifiName, wifiPassword))
  {
    Serial.println("Wi-Fi started!");
    Serial.print("IP address: ");
    Serial.println(WiFi.softAPIP());
  }
  else
  {
    Serial.println("Wi-Fi failed!");
  }
  setupPhonePages();
  server.begin();

  Wire.begin(SDA_PIN, SCL_PIN);

  Wire1.begin(GYRO_SDA_PIN, GYRO_SCL_PIN);
  Serial.println("Starting MPU6050...");
  gyroOk = startGyro();
  lastGyroRetry = millis();
  Serial.println(gyroOk ? "MPU6050 connected! Klep resting position saved."
                        : "MPU6050 not found! Check SDA=11, SCL=12, VCC and GND. No animals until it works.");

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
  server.handleClient();
  readDisplay();
  checkButton();
  checkGyro();
  updateLights();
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
  // Same tag still on the reader: don't read it again
  if (uidLength == lastUidLength &&
      memcmp(uid, lastUid, uidLength) == 0)
  {
    waitAndServe(300);
    return;
  }
  memcpy(lastUid, uid, uidLength);
  lastUidLength = uidLength;
  // Already shown before, or all 100 animals are free: show nothing, don't count
  if (isSaved(uid, uidLength) || allAnimalsFree())
  {
    waitAndServe(300);
    return;
  }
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
      // The animal is NOT sent to the display yet: it waits until the gyroscope
      // senses the klep closing. A book scanned earlier but not followed by
      // closing the klep is dropped, so only the last book counts.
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
