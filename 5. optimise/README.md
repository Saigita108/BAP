# Optimise

The hardware, the ESP32 code and the animal animations stay **exactly the same**. In this map we cleaned up the code of the display and added **sound** and a **mirrored screen** for the hologram.

## What changed compared to the jury version

1. **Separate files**: The display used to be one big `index.html` with the styling and javascript inside. It is now split into three files:
   - [display/index.html](display/index.html): only the structure of the page
   - [display/style.css](display/style.css): the styling
   - [display/script.js](display/script.js): all the logic (reading tags, showing animals, reset, ...)
2. **Mirrored screen**: The whole page is flipped horizontally (`--mirror: -1` in `style.css`). The hologram shows the screen through a reflection.
3. **Sound**:
   - **Background music** ([display/sounds/background.mp3](display/sounds/background.mp3)) loops all the time.
   - **Magic sound effect** ([display/sounds/magic-SE.mp3](display/sounds/magic-SE.mp3)) plays every time a new animal appears.
