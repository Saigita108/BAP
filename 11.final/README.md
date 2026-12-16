# Final code

This is the **final version** of the installation. We decided to change something to benefit the show moment. The phone now connects over **Bluetooth** instead of Wi-Fi and a **Raspberry Pi** starts everything by itself.

## What changed

1. **Bluetooth instead of Wi-Fi**: The ESP32 no longer makes its own Wi-Fi network (`Boektopia-Animals`). Instead it shows up as a Bluetooth device called **Boektopia**. We chose this because the Wi-Fi connection didn't stay consistent enough.
   - The ESP32 sends the state to the phone when something changes (counter, animal playing, win, error).
   - When the connection is lost, the phone keeps trying to reconnect by itself ("Verbinding kwijt... even geduld").
2. **New connect screen**: The phone page starts with "Welkom bij Boektopia!" and a **Verbinden** button. Tap it and choose "Boektopia" from the list. After that, the screens work the same as before.
   - Bluetooth in the browser works in **Chrome on Android**. On an **iPhone**, the page has to be opened in the **Bluefy** app.
3. **Phone page no longer inside the ESP32**: Because the ESP32 doesn't serve the page anymore, `build.py` and `phone_page.h` are removed. The [phone/](phone/) folder is now a normal website.
4. **Red light on error**: When the klep is closed without a magic book, the LEDs turn **red** while the error screen shows on the phone.
6. **Autostart on a Raspberry Pi**: [install-autostart-nieuw.sh](install-autostart-nieuw.sh) sets up a Raspberry Pi so the display starts by itself when the power goes on. The script:
   - runs a small local web server for the display (`http://localhost:8000`),
   - opens Chromium in full screen (kiosk mode) and restarts it if it ever crashes,
   - gives Chromium permission to talk to the ESP32 over USB, so **Connect board** is no longer needed,

## What it does

1. **Connect**: You open the phone page, taps **Verbinden** and chooses "Boektopia".
2. **Idle**: The idle animation loops on the hologram with background music. The LEDs are warm white and the phone says "Magisch boek? Hier in de klep!".
3. **Read the tag**: A book goes into the klep and the NFC reader reads the tag.
4. **Close the klep**: The gyroscope sees that the klep is closed and the board sends `ANIMAL:Kitsune` to the display.
5. **Show the animal**: The display plays the animal with the magic sound and the LEDs change colour. The phone shows "Jippie! Gevonden!" and then "Even wachten...".
6. **Wrong book**: Closing the klep without a magic book turns the LEDs red and shows "Oeps! Dit klopt niet..." on the phone.
7. **Win**: After the 5th book, the music fades into the win sound, the win animation plays and the phone shows "Hoera! Alle dieren zijn vrij!".
8. **Reset**: The physical button clears the scanned tags and the counter, so the game can start again.

## How to run

**ESP32**
1. Open `arduino/arduino.ino` in the Arduino IDE and install the **Adafruit PN532** and **Adafruit MPU6050** libraries. Upload the sketch.

**Display on the Raspberry Pi (once)**
1. Copy the `display` folder to `/home/<user>/boektopia` on the Raspberry Pi.
2. Plug the ESP32 into the Raspberry Pi with USB.
3. Run `bash install-autostart.sh` and restart with `sudo reboot`. From now on, everything starts by itself.

**Phone**
1. Open the phone page in Chrome (Android) or Bluefy (iPhone).
2. Tap **Verbinden** and choose "Boektopia".

To preview a phone screen without the ESP32, open `phone/index.html#active` (or `#idle`, `#waiting`, `#error-book`, `#win`) in Live Server.
