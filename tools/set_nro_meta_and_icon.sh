#!/usr/bin/env bash
set -euo pipefail

CMAKE_FILE="/home/kevin/nfsmw-nx2/app/CMakeLists.txt"
ICON_DST="/home/kevin/nfsmw-nx2/tools/switch/icono/nfsmw_icono.jpg"
SRC_IMG="${1:-/home/kevin/nfsmw-nx2/extras/banner.png}"

cp -a "$CMAKE_FILE" "${CMAKE_FILE}.bak"
python3 - "$CMAKE_FILE" << 'PY'
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    text = f.read()

new_text = text.replace('AUTHOR "StevensND"', 'AUTHOR "Pyro1992"')
with open(path, "w", encoding="utf-8") as f:
    f.write(new_text)
PY

mkdir -p "$(dirname "$ICON_DST")"

if [ ! -f "$SRC_IMG" ]; then
  echo "Hinweis: Quellbild '$SRC_IMG' nicht gefunden – Icon nicht erzeugt." >&2
  exit 1
fi

if command -v convert >/dev/null 2>&1; then
  convert "$SRC_IMG" -resize 256x256^ -gravity center -extent 256x256 -background black -flatten -quality 90 "JPEG:${ICON_DST}"
elif command -v magick >/dev/null 2>&1; then
  magick "$SRC_IMG" -resize 256x256^ -gravity center -extent 256x256 -background black -flatten -quality 90 "JPEG:${ICON_DST}"
else
  python3 - "$SRC_IMG" "$ICON_DST" << 'PY'
import sys
from PIL import Image, ImageOps

src, dst = sys.argv[1], sys.argv[2]
im = Image.open(src).convert("RGBA")
fitted = ImageOps.pad(im, (256, 256), color=(0, 0, 0, 255), centering=(0.5, 0.5))
fitted.convert("RGB").save(dst, format="JPEG", quality=90)
PY
fi

echo "CMake aktualisiert (Backup: ${CMAKE_FILE}.bak) und Icon erstellt: $ICON_DST"
file "$ICON_DST"
grep -n 'AUTHOR "Pyro1992"' "$CMAKE_FILE" || true
