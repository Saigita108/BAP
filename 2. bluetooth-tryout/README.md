# Bluetooth tryout

Here we tried to replace the Wi-Fi counter with **Bluetooth (BLE)**. Sometimes, the Wi-Fi has a little delay, so we thought 'Why not use bluetooth'. The idea stays the exact same: when a magic book with an NFC tag goes into the slot, an NFC reader reads the tag and a screen shows the matching magical animal. A feedback screen connects to the ESP32 over Bluetooth to see how many animals have been freed. In the end this didn't work the way we wanted, see [Why it didn't work](#why-it-didnt-work).

## What it does

1. **Read the tag**: An NFC reader reads an NFC tag sticking to the book. The tag holds a text record with the animal's name, for example `Kitsune`.
2. **Send it to the display**: The board prints `ANIMAL:Kitsune` over USB serial.
3. **Show the animal**: [display/index.html](display/index.html) looks for `animals/Kitsune.mp4` and plays it on the screen. After that it fades back to the default screen.
4. **Phone counter**: The ESP32 shows up as a Bluetooth device called `Boektopia-Animals`. A phone that connects to it can read the number of freed animals.

## Add-ons

**EXTRA libraries on the ESP32**
- **BLEDevice / BLEServer / BLE2902**: These replace the WiFi and WebServer libraries. The board shows as `Boektopia-Animals` and has one counter value. It notifies the phone every time it changes.


## Why it didn't work

- **iPhones can't open it**: There's no web page anymore, only a Bluetooth value. We want it to be a real display that gives a number and feedback in a browser, but we can't do that via bluetooth. You need a separate app (like nRF Connect) to see the number.
- **No real feedback screen**: The feedback screen would only get a number. With Wi-Fi the ESP32 could send a whole page with a design, which is way more appealing.
- **Short range**: Bluetooth only reaches a few meters, Wi-Fi reaches further across the space.

Because of this, we went back to Wi-Fi in the next build ([nfc_reset](../3.%20nfc_reset/)).
