#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PN532.h>
#include <esp_task_wdt.h>
#include <WiFi.h>
#include <WebServer.h>
#include <esp_log.h>
#define SDA_PIN 8
#define SCL_PIN 9
#define PN532_IRQ 4
#define PN532_RESET 5
#define WATCHDOG_SECONDS 5
// Reset button: one leg on GPIO 10, the other leg on GND (internal pull-up is used)
#define BUTTON_PIN 10
#define BUTTON_DEBOUNCE_MS 1000 // ignore extra presses within 1 second
// RGB LED strip pins
#define RED_PIN 39
#define GREEN_PIN 40
#define BLUE_PIN 41
Adafruit_PN532 nfc(PN532_IRQ, PN532_RESET, &Wire);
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
String currentAnimal = ""; // the animal on screen, sent by the display as "busy:kitsune"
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
        // Reset button on the display: forget all scanned tags, counter back to 0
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
    {"kitsune", 255, 20, 100},  // pink
    {"pegasus", 255, 70, 0},    // orange
    {"zeepaard", 0, 200, 150},  // green-blue
    {"jackalope", 0, 20, 170},  // darker, saturated blue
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

  server.on("/", []()
            { server.send_P(200, "text/html", PAGE); });
  server.on("/count", []()
            { server.send(200, "text/plain", String(animalScans) + (displayBusy ? ",1" : ",0") + (allAnimalsFree() ? ",1" : ",0")); });
  server.begin();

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
  server.handleClient();
  readDisplay();
  checkButton();
  updateLights();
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
      saveUid(uid, uidLength); // this tag won't show again
      Serial.print("ANIMAL:"); // marks the line as an animal for the display
      Serial.println(text);
      animalScans++; // every animal is shown now (queued if one is playing), so count it
      break;
    }
  }
  waitAndServe(300);
}
