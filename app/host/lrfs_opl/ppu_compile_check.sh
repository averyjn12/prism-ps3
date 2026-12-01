#!/bin/bash
# 0.87: the files the OPL-entry change touched, compiled by the console's compiler with build_app.sh's flags (+ -Wextra),
# against the same files before the change (host/backup_2026-12-01_pre087_oplentry). Errors fail; warning counts are
# printed side by side. Compile only: games.c's lr_fs_list_opl links once lr/tree holds it.
#   wsl -d PSBBN -- bash ppu_compile_check.sh
set -u
H="$(cd "$(dirname "$0")/.." && pwd)"
APP="$H/.."
TREE="$APP/../tree/ps2emu_stage2/prism"
BK="$H/backup_2026-12-01_pre087_oplentry"
export PS3DEV="$HOME/ps3dev/ps3dev" PSL1GHT="$HOME/ps3dev/ps3dev"
export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:/usr/bin:/bin"
TP="$APP/../third_party"
W=/tmp/ppu_oplentry; rm -rf "$W"; mkdir -p "$W/old"
CF=(-O2 -Wall -Wextra -mcpu=cell -mhard-float -fmodulo-sched -ffunction-sections -fdata-sections -DPRISM_LR=5 -DPS2GXEMU -DLR_APP -DUI_RSX
	"-I$PSL1GHT/ppu/include" "-I$APP/src/stub" "-I$TREE" "-I$TP/BearSSL/inc" "-I$TP/bearssl_ppu")
# the old files compile against the old headers: a copy of src with the backups over it
cp "$APP"/src/*.c "$APP"/src/*.h "$W/old/"
for f in discid.c discid.h opl_core.c opl_core.h games.c games.h screens.c; do cp "$BK/$f" "$W/old/$f"; done
rc=0
for f in discid.c opl_core.c games.c screens.c; do
	ppu-gcc "${CF[@]}" "-I$APP/src" -c "$APP/src/$f" -o "$W/$f.o" 2> "$W/$f.new.txt" || { echo "ERROR  $f"; grep -m5 error "$W/$f.new.txt"; rc=1; }
	ppu-gcc "${CF[@]}" "-I$W/old" -c "$W/old/$f" -o "$W/$f.old.o" 2> "$W/$f.old.txt" || echo "(old $f did not compile)"
	echo "$f: warnings now $(grep -c 'warning:' "$W/$f.new.txt"), before $(grep -c 'warning:' "$W/$f.old.txt")"
	# warnings on lines this change wrote
	grep 'warning:' "$W/$f.new.txt" | grep -E "opl_lun|opl_card_holds_game|opl_file_listed|opl_add_entry|disc_cnf|card_read_mask|opl_cnf|opl_name|opl_raw" | head -5
done
exit $rc
