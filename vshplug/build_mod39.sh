#!/bin/bash
# Build Prism's XMB face (mod39: the module SETTINGS installs as /dev_hdd0/plugins/prism_xmb.sprx) from this repository's
# source. The published copy of this file is vshplug/build_mod39.sh (tools/export_repo.py puts it there).
# Run on Linux / WSL with PSL1GHT's ppu toolchain in $HOME/ps3dev/ps3dev (as app/build_app.sh) and python3:
#   bash vshplug/build_mod39.sh                  -> vshplug/build/mod39/mod39.prx (checked; its sha256 printed)
#   SCETOOL=/path/to/scetool bash vshplug/build_mod39.sh   ... and the signed vshplug/build/mod39/mod39.sprx
# The steps are the plugin gate's (vshplug gate.sh), in its order, but for its run stand-in, which needs files that are
# not published. Signing needs scetool and its key files, which are not part of this repository: the arguments are the
# ones webMAN MOD's own plugin makefiles use.
set -e -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE"
PY="${PYTHON:-python3}"
mkdir -p build/face build/mod39
# the face draws with the app's own code: its ui.c unchanged, and its font header split from the 512 KB atlas
cp ../app/src/ui.c build/face/ui.c
"$PY" tools/font_split.py ../app/src/font_ps3.h build/face > /dev/null
"$PY" stubgen.py src/mod39.imports build/mod39/imports.S
bash build.sh mod39 src/mod39.c src/halo.S build/face/ui.c ../app/src/screens.c ../app/src/icons.c ../app/src/titles.c \
	../app/src/art.c ../app/src/played.c face/face_shim.c face/minilibc.c face/minilibc2.c face/face_scale.c face/face_pad.c \
	face/face_reset.c face/face_app.c face/face_bar.c build/mod39/imports.S
"$PY" prxgen.py build/mod39/mod39.elf build/mod39/mod39.prx
"$PY" prxcheck.py build/mod39/mod39.prx --own --elf build/mod39/mod39.elf --quiet
"$PY" relink_check.py build/mod39/mod39.prx build/mod39/alt1.elf build/mod39/alt2.elf --quiet
"$PY" stubcheck.py build/mod39/mod39.prx --own --elf build/mod39/mod39.elf --spec src/mod39.imports --quiet
sha256sum build/mod39/mod39.prx build/face/font_cov.bin
if [ -n "$SCETOOL" ]; then
	(cd "$(dirname "$SCETOOL")" && "$SCETOOL" -0 SELF -1 TRUE -s FALSE -2 0A -3 1070000052000001 -4 01000002 -5 APP \
		-6 0003004000000000 -A 0001000000000000 -e "$HERE/build/mod39/mod39.prx" "$HERE/build/mod39/mod39.sprx")
	sha256sum build/mod39/mod39.sprx
fi
