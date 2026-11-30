#!/bin/bash
# Build the hwemu (CECHA/B, ps2_emu) stage2 of a tree with the ps3dev ppu-gcc (WSL distro PSBBN, ~/ps3dev).
# The tree's hwemu dir must have been through port_hwemu.sh.   (2026-11-23)
# usage: build_hw.sh <tree-dir> <LR_GATE 0|5> <out-name>
# Output: <tree>/../out/<out-name>.{bin,elf,map}
set -e
export PS3DEV="$HOME/ps3dev/ps3dev"
export PATH="$PS3DEV/ppu/bin:/usr/bin:/bin"
TREE="$1"
GATE="${2:-0}"
NAME="${3:-hw_stage2}"
OUT="$TREE/../out"
mkdir -p "$OUT"
cd "$TREE/ps2emu_stage2/hwemu"
grep -q 'PRISM-WIRING-HW' Makefile || { echo "run port_hwemu.sh on this tree first"; exit 1; }
rm -f *.o *.elf *.bin *.map ../../ps2emu/src/*.o ../../lv1/src/*.o ../../debug/src/*.o ../prism/*.o
make LR_GATE="$GATE" LR_OPL="${LR_OPL:-0}" ps2hwemu_stage2.bin 2>&1 | grep -vE '^ppu-gcc |RWX permissions|type changed to PROGBITS' || true
[ -f ps2hwemu_stage2.bin ] || { echo "BUILD FAILED"; exit 1; }
cp ps2hwemu_stage2.bin "$OUT/$NAME.bin"
cp ps2hwemu_stage2.elf "$OUT/$NAME.elf"
cp ps2hwemu_stage2.map "$OUT/$NAME.map"
ls -l "$OUT/$NAME.bin"
# the whole image, bss included, must fit the 64 KB stage1 reads to 0x021f0000
END=$(grep -m1 -E '^ *0x[0-9a-f]+ +__self_end' "$OUT/$NAME.map" | awk '{print $1}')
BASE=0x0badcafe00000000
[ -n "$END" ] && echo "image incl. bss: $(( END - BASE )) bytes of 65536"
rm -f *.o *.elf *.bin *.map ../prism/*.o
