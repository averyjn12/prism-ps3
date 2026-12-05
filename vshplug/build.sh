#!/bin/bash
# Build one module to an ELF that prxgen.py can convert. Runs in WSL (distro PSBBN).
#   bash build.sh <name> <source.c> [more .c/.S ...]
# Output: build/<name>/<name>.elf (linked at 0, relocations kept) and two more links of the same
# objects at other addresses (alt1.elf, alt2.elf) for relink_check.py.
set -e -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
export PS3DEV="$HOME/ps3dev/ps3dev"
export PATH="$PS3DEV/ppu/bin:$PS3DEV/bin:$PATH"

NAME="$1"; shift
[ -n "$NAME" ] && [ $# -ge 1 ] || { echo "usage: build.sh <name> <source> [...]"; exit 2; }
OUT="$HERE/build/$NAME"
mkdir -p "$OUT"
cd "$HERE"                          # so that -Isrc below needs no path with a space in it

# -mno-altivec: no vector instructions. At -O2 this compiler turns some struct copies and clears into them
# (lvx, vxor); no plugin Cobra loads on this console uses any, and the run stand-in does not model them.
CFLAGS="-mcpu=cell -mno-altivec -O2 -std=gnu99 -Wall -Wextra -ffreestanding -fno-builtin -nostdlib -Isrc \
 -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-exceptions"

# src/<name>.cflags, when there: more flags for this module only (2026-11-27, the face built from the Prism app's
# drawing code: its include paths and -fno-tree-loop-distribute-patterns for its own C library). Paths in it are
# relative to this folder.
if [ -f "$HERE/src/$NAME.cflags" ]; then
	CFLAGS="$CFLAGS $(grep -v '^#' "$HERE/src/$NAME.cflags" | tr '\n' ' ')"
fi

# src/<name>.ld, when there, replaces src/prx.ld for this module only (2026-11-27: the face groups the app files'
# writable data between symbols, to reset it between faces). Every other module links exactly as before.
LDSCRIPT="src/prx.ld"
[ -f "$HERE/src/$NAME.ld" ] && LDSCRIPT="src/$NAME.ld"

OBJS=()
for SRC in "$HERE/src/prxcrt.S" "$@"; do
	case "$SRC" in /*) ;; *) SRC="$HERE/$SRC" ;; esac
	O="$OUT/$(basename "${SRC%.*}").o"
	ppu-gcc $CFLAGS -DPRX_NAME="\"$NAME\"" -DPRX_VER_MAJOR=1 -DPRX_VER_MINOR=0 -c "$SRC" -o "$O"
	OBJS+=("$O")
done

# -O2, not -Os: with -Os this ppu-gcc 13.2 aborts (rs6000_savres_routine_name) on a function that saves registers.
link() { # <out> [defsyms...]
	local out="$1"; shift
	( cd "$HERE" && ppu-ld -q --no-toc-optimize --no-opd-optimize --orphan-handling=error \
		"$@" -T "$LDSCRIPT" "${OBJS[@]}" -o "$out" -Map "$out.map" )   # --defsym BEFORE -T: DEFINED() only sees earlier ones
}
link "$OUT/$NAME.elf"
# alt1: text address with its low half >= 0x8000; alt2: data address with its low half >= 0x8000.
# Both make the "+0x8000" carry of the high-half relocation (kind 6) matter.
link "$OUT/alt1.elf" --defsym PRX_TEXT_BASE=0x00A48000 --defsym PRX_DATA_GAP=0x00130000
link "$OUT/alt2.elf" --defsym PRX_TEXT_BASE=0x7F210000 --defsym PRX_DATA_GAP=0x00028000
ppu-objdump -d "$OUT/$NAME.elf" > "$OUT/$NAME.dis"
ppu-readelf -lSrs "$OUT/$NAME.elf" > "$OUT/$NAME.readelf.txt"
echo "built $OUT/$NAME.elf"
