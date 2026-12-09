"""Pack the phone page into the ESP32 sketch.

Run after changing anything in this phone/ folder:
    python3 build.py

It puts index.html + style.css + script.js together in one page, and writes it
with every file in assets/ to ../arduino/phone_page.h (the ESP32 serves them).
"""
import gzip
import re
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


def c_array(name, data):
    rows = [", ".join(f"0x{b:02x}" for b in data[i:i + 20]) for i in range(0, len(data), 20)]
    return f"const uint8_t {name}[] PROGMEM = {{\n  " + ",\n  ".join(rows) + "\n};\n"


html = (HERE / "index.html").read_text(encoding="utf-8")
css = (HERE / "style.css").read_text(encoding="utf-8")
js = (HERE / "script.js").read_text(encoding="utf-8")
html = html.replace('<link rel="stylesheet" href="style.css">', f"<style>\n{css}\n</style>")
html = html.replace('<script src="script.js"></script>', f"<script>\n{js}\n</script>")
page = gzip.compress(html.encode("utf-8"), 9)

parts = [
    "// Made by phone/build.py: don't edit by hand, change the phone/ folder and run it again.\n",
    "#pragma once\n#include <Arduino.h>\n\n",
    c_array("PHONE_PAGE", page),
    f"const size_t PHONE_PAGE_LEN = {len(page)};\n\n",
]
entries = []
total = len(page)
for i, f in enumerate(sorted((HERE / "assets").iterdir())):
    if f.suffix.lower() not in TYPES:
        continue
    data = f.read_bytes()
    total += len(data)
    var = "ASSET_" + re.sub(r"\W", "_", f.stem).upper()
    parts.append(c_array(var, data))
    entries.append(f'  {{"/assets/{f.name}", "{TYPES[f.suffix.lower()]}", {var}, {len(data)}}},')

parts.append(
    "\nstruct PhoneAsset\n{\n  const char *path;\n  const char *type;\n"
    "  const uint8_t *data;\n  size_t length;\n};\n\n"
    "const PhoneAsset PHONE_ASSETS[] = {\n" + "\n".join(entries) + "\n};\n"
)
OUT.write_text("".join(parts), encoding="utf-8")
print(f"Wrote {OUT.relative_to(HERE.parent)}: page + {len(entries)} files, {total // 1024} KB")
