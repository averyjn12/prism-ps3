#!/bin/bash
# Prism on non-BC consoles: compile the changed and new files with build_app.sh's own flags (ppu-gcc), warnings shown.
#   MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "/path/to/PS3 software/lr/app_ne/host/ne_ppu_compile.sh"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
TREE="$HERE/../tree/ps2emu_stage2/prism"
export PS3DEV="$HOME/ps3dev/ps3dev"
export PSL1GHT="$PS3DEV"
export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:/usr/bin:/bin"
TP="$HERE/../third_party"
CFLAGS=(-O2 -Wall -mcpu=cell -mhard-float -fmodulo-sched -ffunction-sections -fdata-sections -DPRISM_LR=5 -DPS2GXEMU -DLR_APP -DUI_RSX
 "-I$PSL1GHT/ppu/include" "-I$HERE/src" "-I$HERE/src/stub" "-I$TREE" "-I$TP/BearSSL/inc" "-I$TP/bearssl_ppu")
B="$HOME/prism_ne_ppu"
mkdir -p "$B"
rc=0
for f in check.c setup.c settings.c main.c launch.c ne_cfg.c ne_gate.c ne_install.c ne_prism.c; do
    ppu-gcc "${CFLAGS[@]}" -c "$HERE/src/$f" -o "$B/${f%.c}.o" 2>&1 | sed "s|$HERE/||" || true
    [ -f "$B/${f%.c}.o" ] || { echo "FAILED $f"; rc=1; }
done
echo "ppu compile exit $rc"
exit $rc
