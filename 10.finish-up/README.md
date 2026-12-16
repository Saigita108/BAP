# Finishing up

This map is made ready for the final isntallation. The hardware, the klep, the LED lights and the phone screens work the same way. What's new is a **win moment** at the end, the game now ends after **5 books** instead of 100, and all videos are a lot more **compressed**.

## What changed

1. **Win after 5 books**: The installation now ends after **5 books** instead of 100 (`WIN_COUNT` in [arduino/arduino.ino](arduino/arduino.ino)). The phone screens count to 5 as well. We only created 5 books, so showing the win animation is difficult when it only shows after 100 books.
2. **Win animation on the hologram**: When the last book is found, the board sends `WIN` to the display. After the last animal is done, the display plays [display/animals/win.mp4](display/animals/win.mp4) with its own sound ([display/sounds/win.wav](display/sounds/win.wav)).

## What it does

1. **Idle**: The idle animation loops on the hologram with background music. The LEDs are warm white and the phone says "Magisch boek? Hier in de klep!".
2. **Read the tag**: A book goes into the klep and the NFC reader reads the tag.
3. **Close the klep**: The gyroscope sees that the klep is closed and the board sends `ANIMAL:Kitsune` to the display.
4. **Show the animal**: The display plays the animal with the magic sound and the LEDs change colour. The phone shows "Jippie! Gevonden!" and then "Even wachten...".
5. **Win**: After the 5th book, the win animation plays on the hologram and the phone shows "Hoera! Alle dieren zijn vrij!".
6. **Reset**: The physical button clears the scanned tags and the counter, so the game can start again.

## How to run

1. After changing anything in `phone/`, run `python3 build.py` in the `phone` folder to update `phone_page.h`.
2. Open `arduino/arduino.ino` in the Arduino IDE and install the **Adafruit PN532** and **Adafruit MPU6050** libraries. Upload the sketch.
3. Run the display with `npm run display`.
4. Click once or press a key on the display so the music can start.
5. Connect a phone to `Boektopia-Animals` and go to `http://192.168.4.1`.
6. Put a book in the klep, close it and watch the animal appear. After 5 books, watch the win animation.

To preview a phone screen without the ESP32, open `phone/index.html#active` (or `#idle`, `#waiting`, `#error-book`, `#win`) in Live Server.
