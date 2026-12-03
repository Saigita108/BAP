# NFC animal reader

This is our first working build of the Boektopia installation, linking arduino with VScode. All steps we did with arduino, before we got to this, can be found in our blog. When a "magic book" with an NFC tag goes into the slot, an NFC reader reads the tag and a screen shows the matching magical animal. A phone can connect via Wi-Fi of the ESP32 and shows how many animals have been freed.

## What it does

1. **Read the tag**: An NFC reader reads an NFC tag sticking to the book. The tag holds a text record with the animal's name, for example `Kitsune`.
2. **Send it to the display**: The board prints `ANIMAL:Kitsune` over USB serial.
3. **Show the animal**: [display/index.html](display/index.html) looks for `animals/Kitsune.mp4` (or `.png`, `.jpg`, … this will later onlt be .mp4) and plays it on the screen. After that it fades back to the default screen.
4. **Phone counter**: The ESP32 creates its own Wi-Fi network (`Boektopia-Animals`). At `http://192.168.4.1`, the screen shows how many animals are freed.

## Add-ons

**Libraries on the ESP32**
- **Adafruit_PN532**: This is the only way the NFC reader works, it's like it's driver. It reads the tag's memory pages to get the animal name.
- **WiFi**: The board creates its own Wi-Fi network, so the feedback screen can connect straight to it. No router or internet is needed at Boektopia.
- **WebServer**: This turns the feedback screen into a tiny website at `http://192.168.4.1`. It sends the counter page, which asks the board for `/count` every second to get the latest number of freed animals.
- **esp_task_wdt (watchdog)**: If the ESP32 board freezes or conenction seems lost for 5 seconds, the board reboots itself. This keeps an installation that runs unattended from getting stuck.

**Logic on the board**
- **Each tag counts once**: UIDs of scanned tags are stored in an array (max 100). For each book, the animal can only be freed once when scanned. Restarting the board clears the list.
- **Hold detection**: A tag that stays on the reader is not read again and again.
- **`waitAndServe()`**: Instead of `delay()`, the board keeps answering the phone while it waits, so the web page stays responsive.

**Two-way serial protocol (board ↔ display)**
- Board → display: `ANIMAL:<name>`.
- Display → board: `busy`, `idle` or `reset`. The feedback screen page uses this to show the correct feedback while an animal is playing. The reset button on the screen clears the UID list and the counter.

## How to run

1. Open `nfc_reader.ino` in the Arduino IDE and install the **Adafruit PN532** library. Upload the sketch.
2. Run the VScode with `npm run dev`.
3. Optional: connect a phone to the Wi-Fi network `Boektopia-Animals` and go to `http://192.168.4.1`.
4. Scan a tag and see the animation
