# Gyroscope

In this try-out we added a **gyroscope (MPU6050)** to the klep of the installation. The animal now only appears **when the klep is closed**, instead of right away when the book is scanned.

## What changed

1. **Gyroscope test**: [gyroscope.ino](gyroscope.ino) is a small test to check if the gyroscope works.
2. **Merged sketch**: [arduino/arduino.ino](arduino/arduino.ino) combines the NFC reader with the gyroscope in one sketch. This is the one that is uploaded to the ESP32.
   - At startup, the board saves the **open position** of the klep. The klep is **open** open by default.
   - The klep counts as **closed** when it tilts more than 30° from the open position.
3. **Animal waits for the klep**: When a book is scanned, the animal is not shown yet. As soon as the klep closes, the waiting animal is sent to the display and counted.
6. **Display**: When several animals are waiting, the display now goes straight to the next animal, without showing the idle animation in between.

## What it does

1. **Idle**: The idle animation loops on the screen with background music.
2. **Read the tag**: A book goes into the klep and the NFC reader reads the tag.
3. **Close the klep**: The gyroscope sees that the klep is closed.
4. **Show the animal**: The board prints `ANIMAL:Kitsune` and the display plays the animal with the magic sound.
5. **Phone counter**: Connect to `Boektopia-Animals` and go to `http://192.168.4.1` to see how many animals are freed.
6. **Reset**: The physical button clears the scanned tags, the waiting list and the counter.

## How to run

1. Open `arduino/arduino.ino` in the Arduino IDE and install the **Adafruit PN532** and **Adafruit MPU6050** libraries. Upload the sketch.
2. Make sure the klep is **open** when the ESP32 starts.
3. Run the display with `npm run display`.
4. Click once or press a key on the display so the music can start. Press `C` to connect the board (first time only).
5. Put a book in the klep, close it and watch the animal appear.
