#!/bin/bash
# OPL for Prism build (OPL-G2, 2026-11-28). From Git Bash / PowerShell:
#   wsl -d PSBBN -- bash "/path/to/PS3 software/lr/opl/build_opl_prism.sh"
# Needs ~/opl_stock: OPL @ b3a2199 checked out with LF endings, its language files and lwNBD already fetched
# (made 11-28 from the scratchpad clone; see DESIGN.md). Output: lr/opl/out/OPL_PRISM.ELF (uncompressed:
# this ps2dev has no ps2-packer stub, so OPL's own packing step fails after the ELF is linked).
set -e
export PS2DEV="$HOME/ps2dev"
export PS2SDK="$PS2DEV/ps2sdk"
export GSKIT="$PS2DEV/gsKit"
export PATH="$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PS2DEV/dvp/bin:$PS2SDK/bin:/usr/local/bin:/usr/bin:/bin"
LR="/path/to/PS3 software/lr/opl"
# PRISM_OUT: where the outputs go (default lr/opl/out). Stand-in builds (PRISM_BD_CFLAGS with W/N/C moved low) MUST
# set it, so out/OPL_PRISM.ELF stays the console build.
OUTDIR="${PRISM_OUT:-$LR/out}"
[ -d "$HOME/opl_stock/.git" ] || { echo "no ~/opl_stock"; exit 3; }
rm -rf "$HOME/opl_prism"
cp -a "$HOME/opl_stock" "$HOME/opl_prism"
cd "$HOME/opl_prism"
rm -f opl.elf opl_stripped.elf OPNPS2LD.ELF
python3 "$LR/opl_patch/apply_prism.py" "$HOME/opl_prism" "$LR"
# PRISM_STANDIN=1 (PC stand-in builds ONLY, with PRISM_OUT): imgdrv's device "host" renamed "hxst". PCSX2 takes
# every "host*:" open for its own host filesystem until it counts a game as started, so on PCSX2 UDNL could not open
# OPL's own IOP image (log: "file 'host0:' can't open") and every in-game launch stopped at the first reboot.
if [ -n "${PRISM_STANDIN:-}" ]; then
	[ -n "${PRISM_OUT:-}" ] || { echo "PRISM_STANDIN needs PRISM_OUT"; exit 4; }
	sed -i 's/"host0:"/"hxst0:"/g' ee_core/src/iopmgr.c
	sed -i 's/^const char name\[\] = "host";/const char name[] = "hxst";/' modules/iopcore/imgdrv/imgdrv.c
	[ "$(grep -c hxst0: ee_core/src/iopmgr.c)" = 2 ] && grep -q '"hxst"' modules/iopcore/imgdrv/imgdrv.c || { echo "STAND-IN RENAME FAILED"; exit 4; }
	rm -f modules/iopcore/imgdrv/*.irx modules/iopcore/imgdrv/*.o obj/imgdrv.* 2>/dev/null || true
fi
# OPL's Makefile does not see changed ee_core sources (its rule depends on the directory): rebuild it
make -C ee_core clean >/dev/null 2>&1 || true
rm -f obj/ee_core.c obj/ee_core.o 2>/dev/null || true
# G12 (11-30): nor isofs (its rule also depends on the directory): patched in place, it kept the stock IRX, and the
# stand-in's menu never listed a .bin. Rebuild it too.
make -C modules/isofs clean >/dev/null 2>&1 || true
rm -f obj/isofs.c obj/isofs.o obj/isofs.d 2>/dev/null || true
# PADEMU (12-01): nor the two PADEMU builds (same directory rule): the first patched build kept the stock
# usb_pademu.irx (dated 11-28) while bt_pademu.irx was rebuilt. Clean both, and their bin2c objects.
make -C modules/pademu USE_BT=1 clean >/dev/null 2>&1 || true
make -C modules/pademu USE_USB=1 clean >/dev/null 2>&1 || true
rm -f obj/bt_pademu.c obj/bt_pademu.o obj/usb_pademu.c obj/usb_pademu.o modules/pademu/*.irx 2>/dev/null || true
# OPL's version string (12-01, a session): ~/opl_stock is a shallow clone, so OPL's Makefile counted 1 commit and the
# ELF called itself "v1.2.0-Beta-3-b3a2199-dirty". Upstream b3a2199 is commit 2269 (GitHub API, 12-01), and OPL's
# REVISION is that count + 2. Our changes are the patch, so the "-dirty" mark is replaced by "-Prism".
make -j4 PRISM_BD_CFLAGS="${PRISM_BD_CFLAGS:-}" PRISM_HS_CFLAGS="${PRISM_HS_CFLAGS:-}" REVISION="${OPL_REVISION:-2271}" DIRTY= LOCALVERSION=Prism >build.log 2>&1 || true
grep -E "error|Error|warning: impl|undefined reference" build.log | grep -v "OPNPS2LD.ELF\] Error\|all\] Error\|lzma-1d00-stub" | head -30 || true
[ -f modules/prism_bd/prism_bd.irx ] || { echo "prism_bd.irx NOT BUILT"; tail -20 build.log; exit 1; }
[ -f modules/prism_bd_ig/prism_bd_ig.irx ] || { echo "prism_bd_ig.irx NOT BUILT"; grep -n -B2 -A8 "prism_bd_ig" build.log | tail -30; exit 1; }
[ -f opl_stripped.elf ] || { echo "OPL NOT LINKED"; tail -30 build.log; exit 1; }
# prism_hs (12-03): present unless the build was made with PRISM_NO_HEADSET=1
if [ -z "${PRISM_NO_HEADSET:-}" ]; then
	[ -f modules/prism_hs/prism_hs.irx ] || { echo "prism_hs.irx NOT BUILT"; grep -n -B2 -A8 "prism_hs" build.log | tail -30; exit 1; }
fi
mkdir -p "$OUTDIR"
cp opl_stripped.elf "$OUTDIR/OPL_PRISM.ELF"
cp modules/prism_bd/prism_bd.irx modules/prism_bd_ig/prism_bd_ig.irx "$OUTDIR/"
[ -f modules/prism_hs/prism_hs.irx ] && cp modules/prism_hs/prism_hs.irx "$OUTDIR/"
git diff --stat
git diff > "$OUTDIR/opl_prism.diff"
ls -l "$OUTDIR/OPL_PRISM.ELF" "$OUTDIR/prism_bd.irx"
