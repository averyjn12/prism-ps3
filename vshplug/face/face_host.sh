#!/bin/bash
# PC build and run of the face's drawing path (PLAN_APP_LOOK.md phase 2). From WSL (distro PSBBN):
#   bash face/face_host.sh <slist.bin> <art file> [out dir]
# The app's files are compiled UNCHANGED; build/face (tools/font_split.py) comes first on the include path, so its
# font_ps3.h (no atlas) replaces the app's.
set -e -o pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
APP="$HERE/../app/src"
B="$HOME/prism_face_host"
OUT="${3:-$B/out}"
mkdir -p "$B" "$OUT"
[ -f "$HERE/build/face/font_ps3.h" ] && [ -f "$HERE/build/face/font_cov.bin" ] || { echo "run tools/font_split.py first"; exit 1; }
# ui.c includes "font_ps3.h" in quotes, and gcc looks first in the INCLUDING file's own folder: compiled from lr/app/src
# it would get the app's header (atlas inside) whatever -I says. So a byte-identical copy of ui.c is compiled from
# build/face, next to the split header (2026-11-27: the first PC run had used the app's header without anyone seeing).
cp "$APP/ui.c" "$HERE/build/face/ui.c"
cmp -s "$APP/ui.c" "$HERE/build/face/ui.c" || { echo "the copy of ui.c differs from the app's"; exit 1; }
gcc -O2 -Wall -Wno-unused-function -Wno-format-truncation \
	-I"$HERE/build/face" -I"$HERE/../app/host/stub" -I"$HERE/face" -I"$APP" \
	"$HERE/build/face/ui.c" "$APP/screens.c" "$APP/icons.c" "$APP/titles.c" "$APP/art.c" "$APP/played.c" \
	"$HERE/face/face_shim.c" "$HERE/face/face_scale.c" "$HERE/face/face_bar.c" "$HERE/face/face_host.c" -lm -o "$B/face_host"
# the split header was used: the program holds no 512 KB atlas of its own and reads face_font_cov
# (nm's output goes to a file first: "nm | grep -q" under pipefail fails whenever grep stops early)
nm "$B/face_host" > "$B/nm.txt"
grep -q " font_cov$" "$B/nm.txt" && { echo "the app's font_ps3.h was compiled in (font_cov is in the program)"; exit 1; }
grep -q " face_font_cov$" "$B/nm.txt" || { echo "face_font_cov is not in the program"; exit 1; }
"$B/face_host" "$1" "$2" "$HERE/build/face/font_cov.bin" "$OUT"
python3 "$HERE/../app/host/ppm2png.py" "$OUT" > /dev/null
ls "$OUT"/*.png | wc -l
