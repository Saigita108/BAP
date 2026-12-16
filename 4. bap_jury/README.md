# BAP jury version

This is the version of the [NFC reset project](../3.%20nfc_reset/) that we showed to the jury. The hardware and the ESP32 code stay **exactly the same**: a magic book with an NFC tag goes into the slot, the NFC reader reads the tag, and the screen shows the matching magical animal. The physical reset button and the phone counter also still work the same way. What changed is the **display** of the hologram screen.

## What changed compared to the previous try-out

1. **Idle animation**: Instead of on the screen, the idle animation ([display/idle/idle.mp4](display/idle/idle.mp4)) now plays full screen when nobody is scanning a book.
2. **Soft crossfade**: When a tag is scanned, the animal video fades in over the idle animation. After the animal is done, it fades out again and the idle animation appears again.
3. **No buttons on the screen**: The digital reset button is removed from the display.
For testing there are keyboard shortcuts:
   - `R`: reset (asks for confirmation first)
   - `C`: connect the board over Web Serial (only needed the first time)
4. **Compressed videos**: The animal animations sizes are updated from 33 MB to 5 MB each.

## What it does

1. **Idle**: The idle animation loops on the screen.
2. **Read the tag**: The NFC reader reads the tag in the book, for example `Kitsune`.
3. **Send it to the display**: The board prints `ANIMAL:Kitsune` over USB serial.
4. **Show the animal**: [display/index.html](display/index.html) plays `animals/kitsune.mp4` with a crossfade over the idle animation, then fades back to idle.
5. **Phone counter**: Connect to the Wi-Fi network `Boektopia-Animals` and go to `http://192.168.4.1` to see how many animals are freed.
6. **Reset**: The physical button clears the scanned tags and sets the counter back to 0.

## How to run

1. Open `nfc_reader/nfc_reader.ino` in the Arduino IDE and install the **Adafruit PN532** library. Upload the sketch.
2. Run the display with `npm run display`.
3. Press `C` on the display to connect the board (first time only).
4. Optional: connect a phone to `Boektopia-Animals` and go to `http://192.168.4.1`.
5. Scan a tag and watch the animal fade in. Press the reset button to start over.
