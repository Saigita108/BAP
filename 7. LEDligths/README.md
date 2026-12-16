# LED lights

In this try-out we added an **RGB LED strip** to the installation. The lights follow the display: every animal has its **own colour**, and during the idle animation the lights glow white.

The gyroscope is not part of this try-out to make it easier for use to first make it work with the NFC-reader.

## What changed

1. **LED test**: [ligths.ino](ligths.ino) is a small test to check if the LED strip works.
2. **Merged sketch**: [arduino/arduino.ino](arduino/arduino.ino) combines the NFC reader with the LED strip in one sketch.
3. **Colour per animal**: The display tells the board which animal is playing (`busy:kitsune` instead of just `busy`), and the board picks the matching colour:

   | Animal | Colour |
   | --- | --- |
   | Kitsune | pink |
   | Pegasus | orange |
   | Zeepaard | green-blue |
   | Jackalope | dark blue |
   | Idle animation | white |
   | Animal without a colour | white |

## What it does

1. **Idle**: The idle animation loops on the screen with background music. The LEDs are warm white.
2. **Read the tag**: A book goes into the klep and the NFC reader reads the tag.
3. **Show the animal**: The board prints `ANIMAL:Kitsune` and the display plays the animal with the magic sound.
4. **Lights**: The display sends `busy:kitsune` to the board and the LEDs turn pink. When the animal is done, the display sends `idle` and the LEDs go back to warm white.
5. **Phone counter**: Connect to `Boektopia-Animals` and go to `http://192.168.4.1` to see how many animals are freed.
6. **Reset**: The physical button clears the scanned tags and the counter.

## How to run

1. Open `arduino/arduino.ino` in the Arduino IDE and install the **Adafruit PN532** library. Upload the sketch.
2. Run the display with `npm run display`.
3. Click once or press a key on the display so the music can start. Press `C` to connect the board (first time only).
4. Scan a book and watch the animal and the lights change colour.
