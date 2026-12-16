# Everything merged

In this map, all try-outs come together in **one installation**: the [gyroscope](../6.%20gyroscope/), the [LED lights](../7.%20LEDligths/) and the [phone designs](../8.%20phone-designs/) are all added since the testing moment with the teachers.

One ESP32 now runs the NFC reader, the klep, the LED strip and the phone screens at the same time.

## What changed

1. **One sketch for everything**: [arduino/arduino.ino](arduino/arduino.ino) combines the NFC reader, the gyroscope, the LED strip, the reset button and the phone page.
2. **Phone screens are live**: The designs of map 8 are now one page ([phone/](phone/)) that the ESP32 serves at `http://192.168.4.1`. Every half second the phone asks the ESP32 what is happening (`/state`) and shows the right screen.
3. **Phone page inside the ESP32**: [phone/build.py](phone/build.py) packs the HTML, CSS, JavaScript, all pictures and the font into one compressed file: [arduino/phone_page.h](arduino/phone_page.h).
4. **Klep**:
   - Only **one book** waits for the klep. Scanning a new book replaces the one that was waiting.
   - Closing the klep **without a new magic book** shows the error screen on the phone.
5. **LED lights**: Same colours per animal as the previous try-out, but at **50% brightness** (`BRIGHTNESS`).
6. **Display**:
   - New animal: **griffin**.
   - New idle animation and background music (`background.wav`).
   - Animations can be moved sideways with `--shift` in `style.css` (now 0.5 cm), so they line up with the hologram.

## What it does

1. **Idle**: The idle animation loops on the hologram with background music. The LEDs are warm white and the phone says "Magisch boek? Hier in de klep!".
2. **Read the tag**: A book goes into the klep and the NFC reader reads the tag.
3. **Close the klep**: The gyroscope sees that the klep is closed and the board sends `ANIMAL:Kitsune` to the display.
4. **Show the animal**: The display plays the animal with the magic sound and the LEDs turn pink. The phone shows "Jippie! Gevonden!" and then "Even wachten...".
5. **Back to idle**: When the animal is done, everything goes back to idle.
6. **Win**: When all 100 animals are free, the phone shows "Hoera! Alle dieren zijn vrij!".
7. **Reset**: The physical button clears the scanned tags and the counter.

## How to run

1. After changing anything in `phone/`, run `python3 build.py` in the `phone` folder to update `phone_page.h`.
2. Open `arduino/arduino.ino` in the Arduino IDE and install the **Adafruit PN532** and **Adafruit MPU6050** libraries. Upload the sketch.
3. Run the display with `npm run display`.
4. Click once or press a key on the display so the music can start.
5. Connect a phone to `Boektopia-Animals` and go to `http://192.168.4.1`.
6. Put a book in the klep, close it and watch the animal appear.

To preview a phone screen without the ESP32, open `phone/index.html#active` (or `#idle`, `#waiting`, `#error-book`, `#win`) in Live Server.
