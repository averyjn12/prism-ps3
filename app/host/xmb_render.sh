#!/bin/bash
# Prism's face over the XMB at start-up (12-04): the PC renderer (render.c, XMB_RENDER) built against this tree's src (or
# the tree given as $1), for the Settings screen's face row in each state. Output: $2 (default ~/prism_app_host/xmb_render).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
S="${1:-$HERE/../src}"
O="${2:-$HOME/prism_app_host/xmb_render}"
B="$HOME/prism_app_host/xmb_render_bin"
mkdir -p "$B" "$O"
gcc -O2 -Wall -Wno-unused-function -DXMB_RENDER -I"$HERE/stub" -I"$HERE/stub_ne" -I"$S" "$HERE/render.c" "$S/ui.c" "$S/screens.c" \
	"$S/mcard.c" "$S/art.c" "$S/vmc.c" "$S/vmcw.c" "$S/vmcnew.c" "$S/settings.c" "$S/help.c" "$S/icons.c" "$S/intro.c" \
	"$S/titles.c" "$S/played.c" "$S/xmb_face.c" "$S/sha256.c" "$S/ne_gate.c" "$HERE/stub_v15.c" "$HERE/stub_v61.c" "$HERE/stub_v65.c" \
	"$HERE/stub_v67.c" "$HERE/stub_ne_render.c" "$HERE/stub_xmb_render.c" -lm -o "$B/render"
"$B/render" "$HERE/prism_art_console.dat" "$O" xmb
