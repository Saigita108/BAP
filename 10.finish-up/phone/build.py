"""Pack the phone page into the ESP32 sketch.

Run after changing anything in this phone/ folder:
    python3 build.py

It puts index.html + style.css + script.js + every picture and the font in
assets/ together in ONE page, and writes it to ../arduino/phone_page.h.
One file means the phone only has to ask the ESP32 once, so nothing goes missing.
"""
import base64
import gzip
from pathlib import Path

HERE = Path(__file__).parent
OUT = HERE.parent / "arduino" / "phone_page.h"
TYPES = {
    ".png": "image/png",
    ".jpg": "image/jpeg",
    ".jpeg": "image/jpeg",
    ".svg": "image/svg+xml",
    ".woff2": "font/woff2",
}

html = (HERE / "index.html").read_text(encoding="utf-8")
css = (HERE / "style.css").read_text(encoding="utf-8")
js = (HERE / "script.js").read_text(encoding="utf-8")
html = html.replace('<link rel="stylesheet" href="style.css">', f"<style>\n{css}\n</style>")
html = html.replace('<script src="script.js"></script>', f"<script>\n{js}\n</script>")

# Put every file from assets/ right inside the page
used = 0
for f in sorted((HERE / "assets").iterdir()):
    kind = TYPES.get(f.suffix.lower())
    ref = f"assets/{f.name}"
    if not kind or ref not in html:
        continue
    data = base64.b64encode(f.read_bytes()).decode("ascii")
    html = html.replace(ref, f"data:{kind};base64,{data}")
    used += 1

missing = sorted(set(part.split('"')[0].split(")")[0] for part in html.split("assets/")[1:]))
if missing:
    raise SystemExit(f"Not found in assets/: {', '.join(missing)}")

page = gzip.compress(html.encode("utf-8"), 9)
rows = [", ".join(f"0x{b:02x}" for b in page[i:i + 20]) for i in range(0, len(page), 20)]
OUT.write_text(
    "// Made by phone/build.py: don't edit by hand, change the phone/ folder and run it again.\n"
    "#pragma once\n#include <Arduino.h>\n\n"
    "const uint8_t PHONE_PAGE[] PROGMEM = {\n  " + ",\n  ".join(rows) + "\n};\n"
    f"const size_t PHONE_PAGE_LEN = {len(page)};\n",
    encoding="utf-8",
)
print(f"Wrote {OUT.relative_to(HERE.parent)}: one page with {used} pictures/fonts, {len(page) // 1024} KB")
