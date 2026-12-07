#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PN532.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <esp_task_wdt.h>
#include <WiFi.h>
#include <WebServer.h>
#include <esp_log.h>
// NFC reader (PN532) on the first I2C bus
#define SDA_PIN 8
#define SCL_PIN 9
#define PN532_IRQ 4
#define PN532_RESET 5
#define WATCHDOG_SECONDS 5
// How long one tag search may take. Short, because the klep can't be checked meanwhile
#define NFC_TIMEOUT_MS 100
// Reset button: one leg on GPIO 10, the other leg on GND (internal pull-up is used)
#define BUTTON_PIN 10
#define BUTTON_DEBOUNCE_MS 1000 // ignore extra presses within 1 second
// Gyroscope (MPU6050) on its own, second I2C bus, so it doesn't share pins with the NFC reader
#define GYRO_SDA_PIN 11
#define GYRO_SCL_PIN 12
#define GYRO_CHECK_MS 50 // how often the gyroscope is checked
// Klep (flap) position. At start-up the klep must be OPEN: that position is measured
// and remembered. Tilted further than CLOSED_ANGLE from it = closed.
#define CLOSED_ANGLE 30   // degrees away from the open position = closed
#define OPEN_ANGLE 15     // back under this = open again (the gap stops flickering)
#define KLEP_STABLE_MS 100 // a new position must hold this long before it counts
Adafruit_PN532 nfc(PN532_IRQ, PN532_RESET, &Wire);
Adafruit_MPU6050 mpu;
bool gyroOk = false; // false if the MPU6050 wasn't found: animals then show right away
unsigned long lastGyroCheck = 0;
float openX, openY, openZ; // direction of gravity when the klep is open
bool klepClosed = false;
unsigned long klepChangeSince = 0; // when a different position was first seen (0 = none)

// Books scanned while the klep is open: all shown, in order, once the klep closes
#define MAX_PENDING 10
String pendingAnimals[MAX_PENDING];
uint8_t pendingUids[MAX_PENDING][7];
uint8_t pendingUidLengths[MAX_PENDING];
int pendingCount = 0;
uint8_t lastUid[7];
uint8_t lastUidLength = 0;

// Wi-Fi network made by the ESP32 (phone connects to it, open http://192.168.4.1)
const char *wifiName = "Boektopia-Animals";
const char *wifiPassword = "Boektopia2026";
WebServer server(80);
unsigned long animalScans = 0; // tags scanned that contained an animal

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

// The display page sends "busy" while an animal is on screen and "idle" when
// it's back to "Scan a tag...". The phone page uses this to show
// "Wacht tot de klep vrij is."
#define DISPLAY_BUSY_MAX_MS 60000 // safety: forget "busy" if the display goes quiet
bool displayBusy = false;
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
  pendingCount = 0; // forget books that were waiting for the klep to close
}

bool isPending(uint8_t *uid, uint8_t uidLength)
{
  for (int i = 0; i < pendingCount; i++)
    if (pendingUidLengths[i] == uidLength && memcmp(pendingUids[i], uid, uidLength) == 0)
      return true;
  return false;
}

// Add a scanned book to the waiting list (once per tag)
void addPending(uint8_t *uid, uint8_t uidLength, String animal)
{
  if (isPending(uid, uidLength) || pendingCount >= MAX_PENDING)
    return;
  pendingAnimals[pendingCount] = animal;
  memcpy(pendingUids[pendingCount], uid, uidLength);
  pendingUidLengths[pendingCount] = uidLength;
  pendingCount++;
}

// Show every waiting animal: send them to the display (it plays them one
// after another) and count them
void showPending()
{
  for (int i = 0; i < pendingCount; i++)
  {
    if (isSaved(pendingUids[i], pendingUidLengths[i]) || allAnimalsFree())
      continue;
    saveUid(pendingUids[i], pendingUidLengths[i]); // this tag won't show again
    Serial.print("ANIMAL:"); // marks the line as an animal for the display
    Serial.println(pendingAnimals[i]);
    animalScans++; // every animal is shown now (queued if one is playing), so count it
  }
  pendingCount = 0;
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
      if (displayLine == "busy")
      {
        displayBusy = true;
        displayBusySince = millis();
      }
      else if (displayLine == "idle")
      {
        displayBusy = false;
      }
      else if (displayLine == "reset")
      {
        // Reset button on the display: forget all scanned tags, counter back to 0
        resetInstallation();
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

// How far (in degrees) the klep is tilted away from its open position
float klepAngle(sensors_event_t &a)
{
  float x = a.acceleration.x, y = a.acceleration.y, z = a.acceleration.z;
  float length = sqrt(x * x + y * y + z * z) * sqrt(openX * openX + openY * openY + openZ * openZ);
  if (length < 0.01)
    return 0;
  float cosAngle = (x * openX + y * openY + z * openZ) / length;
  return acos(constrain(cosAngle, -1.0, 1.0)) * 180.0 / PI;
}

// Measure the open position: average of 20 readings (klep must be open and still)
void calibrateOpen()
{
  openX = openY = openZ = 0;
  for (int i = 0; i < 20; i++)
  {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);
    openX += a.acceleration.x;
    openY += a.acceleration.y;
    openZ += a.acceleration.z;
    delay(10);
  }
  openX /= 20;
  openY /= 20;
  openZ /= 20;
}

// Check the klep position (at most every GYRO_CHECK_MS, never blocks).
// When it closes, the waiting animal is shown.
void checkGyro()
{
  if (!gyroOk || millis() - lastGyroCheck < GYRO_CHECK_MS)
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
  // New position: only accept it once it has held for KLEP_STABLE_MS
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
  if (klepClosed)
    showPending();
}

// Small page for the phone: shows the count and refreshes it every second
const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Boektopia</title>
<style>
  body { margin:0; min-height:100vh; display:flex; flex-direction:column;
         align-items:center; justify-content:center; gap:12px;
         background:#0d1730; color:#f4ead5; font-family:-apple-system, Helvetica, Arial, sans-serif; }
  h1 { margin:0; color:#d9b45a; letter-spacing:.3em; font-size:26px; }
  .card { background:#16234a; border-radius:22px; padding:32px 48px; text-align:center; }
  .label { text-transform:uppercase; letter-spacing:.12em; font-size:14px; color:#d9b45a; }
  #count { font-size:96px; font-weight:700; margin-top:10px; }
  #message { max-width:320px; padding:0 16px; text-align:center; font-size:20px; line-height:1.4; color:#d9b45a; }
</style>
</head><body>
  <h1>Abra Boekabra</h1>
  <div class="card">
    <div class="label">Magische dieren bevrijd</div>
    <div id="count">0</div>
  </div>
  <div id="message">Plaats een magisch boek in de klep.</div>
<script>
  async function update() {
    try {
      const res = await fetch('/count', { cache: 'no-store' });
      // Answer looks like "12,1,0": count, 1 if an animation is playing,
      // 1 if all 100 animals are free (list full)
      const [count, busy, full] = (await res.text()).split(',');
      document.getElementById('count').textContent = count;
      document.getElementById('message').textContent =
        full === '1' ? 'Alle dieren zijn vrij!'
        : busy === '1' ? 'Wacht tot de klep vrij is.'
        : 'Plaats een magisch boek in de klep.';
    } catch (e) {}
  }
  setInterval(update, 1000);
  update();
</script>
</body></html>
)HTML";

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

  server.on("/", []()
            { server.send_P(200, "text/html", PAGE); });
  server.on("/count", []()
            { server.send(200, "text/plain", String(animalScans) + (displayBusy ? ",1" : ",0") + (allAnimalsFree() ? ",1" : ",0")); });
  server.begin();

  Wire.begin(SDA_PIN, SCL_PIN);

  // Gyroscope: if it's missing, say so and carry on without it
  Wire1.begin(GYRO_SDA_PIN, GYRO_SCL_PIN);
  Serial.println("Starting MPU6050...");
  gyroOk = mpu.begin(MPU6050_I2CADDR_DEFAULT, &Wire1);
  if (gyroOk)
  {
    Serial.println("MPU6050 connected!");
    mpu.setAccelerometerRange(MPU6050_RANGE_4_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
    delay(100); // let the filter settle
    calibrateOpen();
    Serial.println("Klep open position saved.");
  }
  else
  {
    Serial.println("MPU6050 not found! Check SDA=11, SCL=12, VCC and GND.");
    Serial.println("Animals will show right away, without waiting for the klep.");
  }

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
  // Same tag still on the reader: don't print it again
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
      // Remember the animal; it's shown once the klep closes
      // (every book scanned before closing is shown)
      addPending(uid, uidLength, text);
      if (!gyroOk)
        showPending(); // no gyroscope: show right away, like before
      else
      {
        Serial.print("Book scanned: ");
        Serial.print(text);
        Serial.println(", waiting for the klep to close");
      }
      break;
    }
  }
  waitAndServe(300);
}
