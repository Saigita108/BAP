# NFC with reset button

After the [Bluetooth tryout](../2.%20bluetooth-tryout/) we went back to Wi-Fi. This project is the same as our [first flow](../1.%20arduino-build/), but with a **physical reset button**. At Boektopia, it needs to be quick and easy to reset the system. This needs to be done when the 100 animals are reached. The idea stays the exact same: when a magic book with an NFC tag goes into the slot, an NFC reader reads the tag and a screen shows the matching magical animal. A phone can connect via Wi-Fi of the ESP32 and shows how many animals have been freed.

## What it does

1. **Read the tag**: An NFC reader reads an NFC tag sticking to the book. The tag holds a text record with the animal's name, for example `Kitsune`.
2. **Send it to the display**: The board prints `ANIMAL:Kitsune` over USB serial.
3. **Show the animal**: [display/index.html](display/index.html) looks for `animals/Kitsune.mp4` and plays it on the screen. After that it fades back to the default screen.
4. **Phone counter**: The ESP32 creates its own Wi-Fi network (`Boektopia-Animals`). At `http://192.168.4.1`, the screen shows how many animals are freed.
5. **Reset**: Pressing the button once clears the list of scanned tags and sets the counter back to 0, so every animal can be freed again. This is basically a fresh start of the installation.

## Add-ons

**EXTRA logic on the board**
- **Reset button**: This simple button clears the saved values. It will be placed at a reachable spot in the installation so the employees of Boektopia can easily press it.
- **Interrupt**: The button is an interrupt, so a press immediatly stoppes what is happening on both screens and everything returns to default.
- **`resetInstallation()`**: The button connected to ESP32 and the digital reset button on the display screen now use the same function. Later we will remove the one on the screen.

## How to run

2. Open `nfc_reader.ino` in the Arduino IDE and install the **Adafruit PN532** library. Upload the sketch.
3. Run the display with `npm run display`.
4. Optional: connect a phone to the Wi-Fi network `Boektopia-Animals` and go to `http://192.168.4.1`.
5. Scan a tag and see the animation. Press the reset button to start from default.
