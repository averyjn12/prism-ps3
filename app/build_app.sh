#!/bin/bash
# Build the Prism PS3 app (PSL1GHT, WSL distro PSBBN) into out/prism_app.pkg.
#   bash build_app.sh            (from WSL; called from Windows as wsl -d PSBBN -- bash <this file>)
# The card reader is lr/tree/ps2emu_stage2/prism/lr_fs.c compiled UNCHANGED (one source for the
# stage2 and the app). Do not build while emu/mutate5.py is running: it plants bugs in that file.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
TREE="$HERE/../tree/ps2emu_stage2/prism"
export PS3DEV="$HOME/ps3dev/ps3dev"
export PSL1GHT="$PS3DEV"
export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:/usr/bin:/bin"
TITLE="Prism Launcher"
APPID="PRSM00001"
CONTENTID="UP0001-${APPID}_00-0000000000000000"
# 12-04: PRISM_APP_BUILD / PRISM_APP_OUT put the build and the package elsewhere (a trial build that must not replace out/)
B="${PRISM_APP_BUILD:-$HERE/build}"
OUT="${PRISM_APP_OUT:-$HERE/out}"
rm -rf "$B"; mkdir -p "$B/pkg/USRDIR" "$OUT"

# an array: the project path holds a space ("PS3 software")
# v0.57: BearSSL (third_party/build_bearssl.sh) for the Game covers page's HTTPS (src/net.c)
TP="$HERE/../third_party"
[ -f "$TP/bearssl_ppu/libbearssl.a" ] && [ -f "$TP/bearssl_ppu/ta_mozilla.c" ] || { echo "BearSSL is not built: bash third_party/build_bearssl.sh"; exit 1; }
# v0.60: -DLR_APP adds lr_fs.c's lr_fs_run (the open file's sector runs) to the app's copy only
# v0.67: -DUI_RSX = the RSX draws the screens (src/gfx.c, the gx_ half of src/ui.c); the CPU drawing stays in as the fallback
CFLAGS=(-O2 -Wall -mcpu=cell -mhard-float -fmodulo-sched -ffunction-sections -fdata-sections -DPRISM_LR=5 -DPS2GXEMU -DLR_APP -DUI_RSX
 "-I$PSL1GHT/ppu/include" "-I$HERE/src" "-I$HERE/src/stub" "-I$TREE" "-I$TP/BearSSL/inc" "-I$TP/bearssl_ppu")
for f in "$HERE"/src/*.c "$TREE/lr_fs.c"; do
    ppu-gcc "${CFLAGS[@]}" -c "$f" -o "$B/$(basename "${f%.c}").o"
done
# v0.67: the two RSX programs (src/shaders), compiled by cgcomp and linked in as data the way PSL1GHT's
# ppu_rules / data_rules do (bin2s names the symbols prism_v_vpo and prism_f_fpo). cgcomp loads NVIDIA's
# Cg library at run time: third_party/get_cg.sh puts libCg.so in ~/cg
CGLIB="$HOME/cg/usr/lib64"
[ -f "$CGLIB/libCg.so" ] || { echo "the Cg library is missing: bash third_party/get_cg.sh"; exit 1; }
LD_LIBRARY_PATH="$CGLIB" cgcomp -v "$HERE/src/shaders/prism_v.vcg" "$B/prism_v.vpo" > /dev/null
LD_LIBRARY_PATH="$CGLIB" cgcomp -f "$HERE/src/shaders/prism_f.fcg" "$B/prism_f.fpo" > /dev/null
# the names and slots src/gfx.c looks up must be in the compiled programs, or the RSX path stays off everywhere
python3 "$HERE/host/shader_check.py" "$B/prism_v.vpo" "$B/prism_f.fpo" | tail -1 | grep -q "shader check: ok" || { echo "the compiled RSX programs are not what gfx.c expects"; exit 1; }
(cd "$B" && bin2s -a 64 prism_v.vpo | ppu-as -o prism_v_vpo.o && bin2s -a 64 prism_f.fpo | ppu-as -o prism_f_fpo.o)
# v0.26: import stub for cellGameExec (sprx/gameexec), built the way PSL1GHT builds its own stubs
GX="$HERE/sprx/gameexec"
ppu-gcc -mhard-float -fmodulo-sched -ffunction-sections -fdata-sections -mregnames -mcpu=cell -D__ASSEMBLY__ \
    -Wa,-mcell -iquote "$GX" "-I$PSL1GHT/ppu/include" -c "$GX/exports.S" -o "$B/gx_exports.o"
ppu-gcc -S -m32 -iquote "$GX" "-I$PSL1GHT/ppu/include" "$GX/libexport.c" -o "$B/gx_libexport.S"
ppu-gcc -c "$B/gx_libexport.S" -o "$B/gx_libexport.o"
ppu-ld -r "$B/gx_exports.o" "$B/gx_libexport.o" -o "$B/gx_sprx.o"
rm -f "$B/gx_exports.o" "$B/gx_libexport.o" "$B/gx_libexport.S"
ppu-gcc -mhard-float -Wl,--gc-sections -Wl,-Map,"$B/prism_app.map" "$B"/*.o "$TP/bearssl_ppu/libbearssl.a" -L"$PSL1GHT/ppu/lib" \
    -lrsx -lgcm_sys -lio -ljpgdec -lpngdec -lnet -lnetctl -lsysutil -lsysmodule -lsysfs -laudio -lrt -llv2 -lm -o "$B/prism_app.elf"
ppu-strip "$B/prism_app.elf" -o "$B/prism_app_s.elf"
sprxlinker "$B/prism_app_s.elf"
make_self_npdrm "$B/prism_app_s.elf" "$B/pkg/USRDIR/EBOOT.BIN" "$CONTENTID" > /dev/null
cp "$HERE/../launcher/art/prism_launcher_icon.png" "$B/pkg/ICON0.PNG"
# v0.36: the start-up feature's boot disc and autostart.bat are no longer built (removed; boot/ keeps
# their sources). BD still holds the helper tools below.
BD="$B/bootdisc"
mkdir -p "$BD"
# v0.32: the intro's sound, rendered here by the same code (src/intro_synth.c): the console took
# 1.2 s to compute it before the intro could start (intro_sound.c loads this file instead)
gcc -O2 -I"$HERE/src" "$HERE/host/introwav.c" "$HERE/src/intro_synth.c" -lm -o "$BD/introwav"
"$BD/introwav" "$B/pkg/USRDIR/intro.wav" > /dev/null
# v0.15: the files the in-app PS2 setup installs (setup.c). The helper must be the stage2 build the
# scenario suite last passed (lr/out/lr_g5.tested holds its sha256): refuse to package anything else.
mkdir -p "$B/pkg/USRDIR/setup"
WANT="$(cat "$HERE/../out/lr_g5.tested")"
HAVE="$(sha256sum "$HERE/../out/lr_g5.bin" | cut -c1-64)"
if [ "$WANT" != "$HAVE" ]; then echo "lr_g5.bin is not the tested build ($HAVE vs $WANT)"; exit 1; fi
cp "$HERE/../out/lr_g5.bin" "$B/pkg/USRDIR/setup/prism_stage2.bin"
# v0.54: the A01 helper (CECHA / CECHB, ps2_emu): only the build the A01 scenario suite passed.
# v0.82: lr_hw5a (2026-11-27-a01a, from a CECHA01 tester's 0.81 logs: a USB device answering at address 127;
# lr/re_notes/a01_first_log_2026-11-27.md; A01 suite 88 scenarios, 0 failed) in place of lr_hw5k11
# 0.86.1: lr_hw5c (2026-11-29-a01c, the OPL owner's ship set lr/opl/carrier/out/release_087_a01, SHIPSET_087_A01.md):
# at stage2 entry it waits up to 3 s for ps2_emu's Bluetooth to be addressed before it resets the reader's port (the
# 0.86 A01 field log: the BT at address 0 was moved by our SET_ADDRESS). A01 suite 98 scenarios, 0 failed. 0.86's
# lr_hw5a (04150d18) is refused: it has that hazard, and today's tree cannot rebuild it.
WANT_A="$(cat "$HERE/../out/lr_hw5c.tested")"
HAVE_A="$(sha256sum "$HERE/../out/lr_hw5c.bin" | cut -c1-64)"
if [ "$WANT_A" != "$HAVE_A" ]; then echo "lr_hw5c.bin is not the tested build ($HAVE_A vs $WANT_A)"; exit 1; fi
if [ "$HAVE_A" = "04150d1834ba4352ad6141812f22790c2d4f6a1ac56f6bdd0a017ac6a7bab0f3" ]; then echo "lr_hw5c.bin is 0.86's lr_hw5a: a superseded build: refused"; exit 1; fi
cp "$HERE/../out/lr_hw5c.bin" "$B/pkg/USRDIR/setup/prism_stage2_a01.bin"
# 0.86: OPL for Prism (src/opl.c), from the OPL owner's ship set: the two OPL helpers pinned like lr_g5.bin, and the
# carrier "Prism OPL.iso" by its sha256. The 11-28 opl3c pair is refused: its in-game driver hangs GTA SA with streams.
# src/opl_core.c / opl_core.h pin the same hashes (checked at every OPL start on the console): they must agree with
# the pins here.
# 0.86.1: the CECHA / CECHB helper was opl3f from release_087_a01.
# 0.87 (G12, lr/opl/HANDOFF_G12_TO_54.md): the OPL owner's ship set release_087 (SHIPSET_087.md). ONE helper per
# emulator serves every ready card: gx lr_opl_4n_g5 (no GSM; E01 console run 3, 12-01), hw lr_opl_4_hw (PC-gated; it keeps
# opl3f's two A01 fixes), each pinned by its lr/out/*.tested (written only by the owner's gate) AND by the ship set's own
# SHA256SUMS; the carrier "Prism OPL.iso" (the G12 carrier) by its sha256. Every superseded helper is refused: the
# 11-28 opl3c pair (lr_opl_g5 / lr_opl_hw), 0.86's opl3e pair, 0.86.1's opl3f A01 build.
# 0.90 (12-04): PADEMU (EXPERIMENTAL) carrier, lr/opl/carrier/out/release_090 (SHIPSET_090.md, a session); the helpers unchanged =
# 0.87 pins (lr_opl_4n_g5 37af2057, lr_opl_4_hw dd6e20b1). The carrier is checked below by sha256 against OPL_ISO_SHA, the ship
# set's SHA256SUMS, and src/opl_core.h (OPL_ISO_SHA / OPL_ISO_SIZE), as for release_087.
OPL_SHIP="${OPL_SHIP:-$HERE/../opl/carrier/out/release_090}"
OPL_ISO_SHA="c9e3bcd36e46f5aa94bc177affcf38a0cf0576ad71d892f097b27c6c390c9dfe"
for k in "g5:gx:4n" "hw:hw:4"; do
    T="${k%%:*}"; r="${k#*:}"; D="${r%%:*}"; V="${r#*:}"
    WANT_O="$(cat "$HERE/../out/lr_opl_${V}_$T.tested")"
    HAVE_O="$(sha256sum "$OPL_SHIP/lr_opl_${V}_$T.bin" | cut -c1-64)"
    [ "${#WANT_O}" = 64 ] || { echo "lr_opl_${V}_$T.tested is not 64 hex digits"; exit 1; }
    SUPERS="lr_opl_$T lr_opl_3e_$T"
    [ "$T" = hw ] && SUPERS="$SUPERS lr_opl_3f_hw"
    for s in $SUPERS; do
        X="$(cat "$HERE/../out/$s.tested")"
        [ "${#X}" = 64 ] || { echo "$s.tested (a superseded pin) is not 64 hex digits"; exit 1; }
        if [ "$WANT_O" = "$X" ] || [ "$HAVE_O" = "$X" ]; then echo "lr_opl_${V}_$T: that is a superseded build ($s): refused"; exit 1; fi
        grep -q "\"$X\"" "$HERE/src/opl_core.c" && { echo "src/opl_core.c pins a superseded $T build ($s)"; exit 1; }
    done
    if [ "$WANT_O" != "$HAVE_O" ]; then echo "lr_opl_${V}_$T.bin is not the tested build ($HAVE_O vs $WANT_O)"; exit 1; fi
    grep -q "^$HAVE_O .*lr_opl_${V}_$T.bin" "$OPL_SHIP/SHA256SUMS" || { echo "the ship set's SHA256SUMS does not list lr_opl_${V}_$T.bin as $HAVE_O"; exit 1; }
    grep -q "\"$WANT_O\"" "$HERE/src/opl_core.c" || { echo "src/opl_core.c does not pin lr_opl_${V}_$T's tested sha256"; exit 1; }
    cp "$OPL_SHIP/lr_opl_${V}_$T.bin" "$B/pkg/USRDIR/setup/prism_opl_$D.bin"
done
HAVE_I="$(sha256sum "$OPL_SHIP/Prism OPL.iso" | cut -c1-64)"
if [ "$HAVE_I" != "$OPL_ISO_SHA" ]; then echo "Prism OPL.iso is not the ship set's carrier ($HAVE_I)"; exit 1; fi
grep -q "^$HAVE_I .*Prism OPL.iso" "$OPL_SHIP/SHA256SUMS" || { echo "the ship set's SHA256SUMS does not list Prism OPL.iso as $HAVE_I"; exit 1; }	# 0.90
grep -q "#define OPL_ISO_SHA\s*\"$OPL_ISO_SHA\"" "$HERE/src/opl_core.h" || { echo "src/opl_core.h does not pin the carrier's sha256"; exit 1; }
[ "$(stat -c %s "$OPL_SHIP/Prism OPL.iso")" = "$(sed -n 's/^#define OPL_ISO_SIZE\s*\([0-9]*\)ULL.*/\1/p' "$HERE/src/opl_core.h")" ] \
    || { echo "src/opl_core.h OPL_ISO_SIZE is not the carrier's size"; exit 1; }
cp "$OPL_SHIP/Prism OPL.iso" "$B/pkg/USRDIR/setup/opl.iso"
# v0.55: the two webMAN shortcut templates (setup.c wm_shortcuts_add) = bench/lr_title.py build_template
python3 "$HERE/../app_a01/tools/mk_templates.py" "$B/pkg/USRDIR/setup"
for t in tpl_dvd.iso tpl_cd.iso; do
    [ "$(dd if="$B/pkg/USRDIR/setup/$t" bs=1 skip=$((0x7800)) count=8 2>/dev/null)" = "PRISMLR1" ] || { echo "template $t has no marker"; exit 1; }
done
cp "$HERE/setup/carrier.iso" "$HERE/setup/carrier.png" "$HERE/setup/tinytees.iso" "$B/pkg/USRDIR/setup/"
# 0.90 (Bananafuzzbuddy 12-04: "i don't want to convert anyone's netemu's into mine"): NO NE netemu and no patches file in the package
# unless NE_SHIP=1 (a later release may turn it back on). The pins below are checked only then; the app offers Install /
# Update only when it finds the SELF in USRDIR/setup (ne_gate.c ne_row), and still offers Remove to a console that has one.
NE_SHIP="${NE_SHIP:-0}"
if [ "$NE_SHIP" = 1 ]; then
    # Prism on non-BC consoles (lr/netemu/PRISM_SLIM_DESIGN.md): the NE netemu (the ne19 release build) and its patches file.
    # The SELF must be the one the NE suite passed (lr/out/ne19.tested) AND the one src/ne_pins.h installs (NE_PIN_CURRENT).
    NE_REL="$HERE/../netemu/out_ne19rel/ps2_netemu_ne.self"
    WANT_NE="$(cat "$HERE/../out/ne19.tested")"
    [ "${#WANT_NE}" = 64 ] || { echo "ne19.tested is not 64 hex digits"; exit 1; }
    HAVE_NE="$(sha256sum "$NE_REL" | cut -c1-64)"
    [ "$HAVE_NE" = "$WANT_NE" ] || { echo "the NE netemu is not the tested build ($HAVE_NE vs $WANT_NE)"; exit 1; }
    grep -q "#define NE_PIN_CURRENT\s*\"$WANT_NE\"" "$HERE/src/ne_pins.h" || { echo "src/ne_pins.h does not pin the tested NE netemu"; exit 1; }
    cp "$NE_REL" "$B/pkg/USRDIR/setup/ps2_netemu_ne.self"
    cp "$HERE/../netemu/cheats/prism_ne.cht" "$B/pkg/USRDIR/setup/prism_ne.cht"
fi
# 12-04: Prism's face over the XMB (lr/vshplug mod39; src/xmb_face.c installs it from SETTINGS, Off by default): the module
# and its font atlas, each the build its lr/out/*.tested names (mod39: the PC gate, vshplug console_logs/2026-12-04_mod39_gate_2.txt,
# seen on the E01 12-04) AND the one src/xmb_pins.h pins, sha256 and size (the app checks the pins again before it copies them).
VP="$HERE/../vshplug"
for k in "MODULE:xmb_mod39:build/mod39/mod39.sprx:prism_xmb.sprx" "FONT:xmb_font:build/face/font_cov.bin:prism_xmb_font.bin"; do
    IFS=: read -r P T SRCF DST <<< "$k"
    WANT_X="$(cat "$HERE/../out/$T.tested")"
    [ "${#WANT_X}" = 64 ] || { echo "$T.tested is not 64 hex digits"; exit 1; }
    HAVE_X="$(sha256sum "$VP/$SRCF" | cut -c1-64)"
    [ "$HAVE_X" = "$WANT_X" ] || { echo "vshplug/$SRCF is not the tested build ($HAVE_X vs $WANT_X)"; exit 1; }
    grep -q "#define XMB_PIN_$P\s*\"$WANT_X\"" "$HERE/src/xmb_pins.h" || { echo "src/xmb_pins.h does not pin the tested $T"; exit 1; }
    [ "$(stat -c %s "$VP/$SRCF")" = "$(sed -n "s/^#define XMB_PIN_${P}_SIZE\s*\([0-9]*\)ULL.*/\1/p" "$HERE/src/xmb_pins.h")" ] \
        || { echo "src/xmb_pins.h XMB_PIN_${P}_SIZE is not the size of vshplug/$SRCF"; exit 1; }
    cp "$VP/$SRCF" "$B/pkg/USRDIR/setup/$DST"
done
# v0.57: where the Game covers page looks (src/covers.c); no cover images are packaged, ever
cp "$HERE/setup/cover_sources.txt" "$B/pkg/USRDIR/cover_sources.txt"
# v0.59: the one exception: Tiny Tees' own cover, original art (tools/mk_tinytees_cover.py). setup.c names
# its serial (TT_SERIAL): the shipped disc must name the same, or the cover lands on no game
python3 - "$HERE/setup/tinytees.iso" "$HERE/src/setup.c" <<'PYEOF' || exit 1
import re, struct, sys
d = open(sys.argv[1], "rb").read()
pvd = d[16 * 2048:17 * 2048]
lba, ln = struct.unpack_from("<I", pvd, 158)[0], struct.unpack_from("<I", pvd, 166)[0]
r, i, cnf = d[lba * 2048:lba * 2048 + ln], 0, ""
while i < len(r) and r[i]:
    if r[i + 33:i + 33 + r[i + 32]].upper().startswith(b"SYSTEM.CNF"):
        a, n = struct.unpack_from("<I", r, i + 2)[0], struct.unpack_from("<I", r, i + 10)[0]
        cnf = d[a * 2048:a * 2048 + n].decode("ascii", "replace")
    i += r[i]
disc = re.search(r"cdrom0:\\([A-Z]{4}_\d{3}\.\d{2})", cnf)
want = re.search(r'#define TT_SERIAL\s+"([^"]+)"', open(sys.argv[2]).read())
if not disc or not want or disc.group(1) != want.group(1):
    print("Tiny Tees' serial: the disc says %s, setup.c TT_SERIAL says %s" % (disc and disc.group(1), want and want.group(1)))
    sys.exit(1)
print("Tiny Tees' serial %s: the disc and setup.c agree" % disc.group(1))
PYEOF
[ "$(stat -c %s "$HERE/setup/tinytees_cover.rgba")" = 65536 ] || { echo "tinytees_cover.rgba is not 128 x 128 x 4"; exit 1; }
cp "$HERE/setup/tinytees_cover.png" "$HERE/setup/tinytees_cover.rgba" "$B/pkg/USRDIR/setup/"
if find "$B/pkg" -iname '*_COV.JPG' -o -ipath '*covers*' -iname '*.jpg' | grep -q .; then echo "a cover image is in the package: refused"; exit 1; fi
# 0.90: with NE_SHIP off, no netemu SELF and no patches file may be in the package, whatever put them there
if [ "$NE_SHIP" != 1 ] && find "$B/pkg" -iname '*netemu*' -o -iname '*.cht' | grep -q .; then echo "NE_SHIP is off and a netemu / .cht file is in the package: refused"; exit 1; fi
# v0.43: game titles by title ID, for discs and copies without a cover entry (src/titles.c)
python3 "$HERE/tools/mk_titles.py" "$HERE/db" "$B/pkg/USRDIR/titles.txt"
sfo --title "$TITLE" --appid "$APPID" -f "$PS3DEV/bin/sfo.xml" "$B/pkg/PARAM.SFO"
pkg --contentid "$CONTENTID" "$B/pkg/" "$OUT/prism_app.pkg" > /dev/null
ls -l "$B/prism_app.elf" "$B/pkg/USRDIR/EBOOT.BIN" "$OUT/prism_app.pkg"
sha256sum "$OUT/prism_app.pkg" | cut -c1-16
