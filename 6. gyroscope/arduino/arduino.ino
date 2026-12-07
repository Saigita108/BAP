#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PN532.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <esp_task_wdt.h>
#include <WiFi.h>
#include <WebServer.h>
#include <esp_log.h>
#define SDA_PIN 8
#define SCL_PIN 9
#define PN532_IRQ 4
#define PN532_RESET 5
#define WATCHDOG_SECONDS 5
#define NFC_TIMEOUT_MS 100
#define BUTTON_PIN 10
#define BUTTON_DEBOUNCE_MS 1000
#define GYRO_SDA_PIN 11
#define GYRO_SCL_PIN 12
#define GYRO_CHECK_MS 50
#define CLOSED_ANGLE 30
#define OPEN_ANGLE 15
#define KLEP_STABLE_MS 100
Adafruit_PN532 nfc(PN532_IRQ, PN532_RESET, &Wire);
Adafruit_MPU6050 mpu;
bool gyroOk = false;
unsigned long lastGyroCheck = 0;
float openX, openY, openZ;
bool klepClosed = false;
unsigned long klepChangeSince = 0;

#define MAX_PENDING 10
String pendingAnimals[MAX_PENDING];
uint8_t pendingUids[MAX_PENDING][7];
uint8_t pendingUidLengths[MAX_PENDING];
int pendingCount = 0;
uint8_t lastUid[7];
uint8_t lastUidLength = 0;

const char *wifiName = "Boektopia-Animals";
const char *wifiPassword = "Boektopia2026";
WebServer server(80);
unsigned long animalScans = 0;

#define MAX_TAGS 100
uint8_t savedUids[MAX_TAGS][7];
uint8_t savedUidLengths[MAX_TAGS];
int savedCount = 0;

bool allAnimalsFree()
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

#define DISPLAY_BUSY_MAX_MS 60000
bool displayBusy = false;
unsigned long displayBusySince = 0;
String displayLine = "";

void resetInstallation()
{
  savedCount = 0;
  animalScans = 0;
  lastUidLength = 0;
  displayBusy = false;
  pendingCount = 0;
}

bool isPending(uint8_t *uid, uint8_t uidLength)
{
  for (int i = 0; i < pendingCount; i++)
    if (pendingUidLengths[i] == uidLength && memcmp(pendingUids[i], uid, uidLength) == 0)
      return true;
  return false;
}

void addPending(uint8_t *uid, uint8_t uidLength, String animal)
{
  if (isPending(uid, uidLength) || pendingCount >= MAX_PENDING)
    return;
  pendingAnimals[pendingCount] = animal;
  memcpy(pendingUids[pendingCount], uid, uidLength);
  pendingUidLengths[pendingCount] = uidLength;
  pendingCount++;
}

void showPending()
{
  for (int i = 0; i < pendingCount; i++)
  {
    if (isSaved(pendingUids[i], pendingUidLengths[i]) || allAnimalsFree())
      continue;
    saveUid(pendingUids[i], pendingUidLengths[i]);
    Serial.print("ANIMAL:");
    Serial.println(pendingAnimals[i]);
    animalScans++;
  }
  pendingCount = 0;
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

float klepAngle(sensors_event_t &a)
{
  float x = a.acceleration.x, y = a.acceleration.y, z = a.acceleration.z;
  float length = sqrt(x * x + y * y + z * z) * sqrt(openX * openX + openY * openY + openZ * openZ);
  if (length < 0.01)
    return 0;
  float cosAngle = (x * openX + y * openY + z * openZ) / length;
  return acos(constrain(cosAngle, -1.0, 1.0)) * 180.0 / PI;
}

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

  Wire1.begin(GYRO_SDA_PIN, GYRO_SCL_PIN);
  Serial.println("Starting MPU6050...");
  gyroOk = mpu.begin(MPU6050_I2CADDR_DEFAULT, &Wire1);
  if (gyroOk)
  {
    Serial.println("MPU6050 connected!");
    mpu.setAccelerometerRange(MPU6050_RANGE_4_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
    delay(100);
    calibrateOpen();
    Serial.println("Klep open position saved.");
  }
  else
  {
    Serial.println("MPU6050 not found! Check SDA=11, SCL=12, VCC and GND.");
    Serial.println("Animals will show right away, without waiting for the klep.");
  }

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
      addPending(uid, uidLength, text);
      if (!gyroOk)
        showPending();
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
