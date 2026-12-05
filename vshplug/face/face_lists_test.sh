#!/bin/bash
# PC test of the face's round 2 (face_lists_test.c): the app's lists beside webMAN's, the hand-off type, four tiles.
# From WSL (distro PSBBN):  bash face/face_lists_test.sh [extra cflags]
# The app's files and the face's are compiled UNCHANGED, as face_host.sh compiles them (build/face's ui.c copy first).
set -e -o pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
APP="$HERE/../app/src"
B="$HOME/prism_face_lists"
mkdir -p "$B"
[ -f "$HERE/build/face/font_ps3.h" ] || { echo "run tools/font_split.py first"; exit 1; }
cp "$APP/ui.c" "$HERE/build/face/ui.c"
cmp -s "$APP/ui.c" "$HERE/build/face/ui.c" || { echo "the copy of ui.c differs from the app's"; exit 1; }
SRC_SHIM="${FACE_SHIM:-$HERE/face/face_shim.c}"
SRC_APP="${FACE_APP:-$HERE/face/face_app.c}"
SRC_SCREENS="${APP_SCREENS:-$APP/screens.c}"
gcc -O1 -Wall -Wno-unused-function -Wno-format-truncation -Wno-format-extra-args $1 \
	-I"$HERE/build/face" -I"$HERE/../app/host/stub" -I"$HERE/face" -I"$APP" \
	"$HERE/build/face/ui.c" "$SRC_SCREENS" "$APP/icons.c" "$APP/titles.c" "$APP/art.c" "$APP/played.c" \
	"$SRC_SHIM" "$HERE/face/face_scale.c" "$SRC_APP" "$HERE/face/face_lists_test.c" -lm -o "$B/face_lists_test"
"$B/face_lists_test"
