#!/bin/bash
# 0.87: does lr_fs_list_opl (an LR_APP-only patch to lr/tree's lr_fs.c) change any stage2 by a byte?
# Builds every helper kind from two copies of lr/tree, A as it is, B with the patched lr_fs.c, and compares.
#   wsl -d PSBBN -- bash ab_build.sh
# lr/tree is only read (copied); nothing is written there.
set -u
LR="$(cd "$(dirname "$0")/../../.." && pwd)"
P="$LR/app/host/lrfs_opl"
W="$HOME/lrfs_opl_ab"
rm -rf "$W"; mkdir -p "$W/A" "$W/B"
cp -a "$LR/tree" "$W/A/tree"
cp -a "$LR/tree" "$W/B/tree"
a=$(sha256sum < "$W/A/tree/ps2emu_stage2/prism/lr_fs.c" | cut -c1-64)
o=$(sha256sum < "$P/lr_fs.c.orig" | cut -c1-64)
[ "$a" = "$o" ] || { echo "BROKEN: lr/tree's lr_fs.c is not the one the patch was made against ($a vs $o)"; exit 2; }
cp "$P/lr_fs.c" "$W/B/tree/ps2emu_stage2/prism/lr_fs.c"
echo "LR_APP in any stage2 Makefile / build script of the tree (must be none):"
grep -rn "LR_APP" "$W/A/tree/ps2emu_stage2/gxemu/Makefile" "$W/A/tree/ps2emu_stage2/hwemu/Makefile" "$LR/build.sh" "$LR/build_hw.sh" || echo "  none"
for X in A B; do
	T="$W/$X/tree"
	for g in 0 1 3 5; do bash "$LR/build.sh" "$T" $g card_gx_g$g > "$W/$X/log_card_gx_g$g.txt" 2>&1 || echo "$X card gx gate $g: BUILD FAILED"; done
	for g in 0 5; do bash "$LR/build_hw.sh" "$T" $g card_hw_g$g > "$W/$X/log_card_hw_g$g.txt" 2>&1 || echo "$X card hw gate $g: BUILD FAILED"; done
	LR_OPL=1 bash "$LR/build.sh" "$T" 5 opl_gx_g5 > "$W/$X/log_opl_gx.txt" 2>&1 || echo "$X opl gx: BUILD FAILED"
	LR_OPL=1 LR_GSM=0 bash "$LR/build.sh" "$T" 5 opl_gx_nogsm_g5 > "$W/$X/log_opl_gx_nogsm.txt" 2>&1 || echo "$X opl gx nogsm: BUILD FAILED"
	LR_OPL=1 LR_GSM_LOG=1 bash "$LR/build.sh" "$T" 5 opl_gx_gsmlog_g5 > "$W/$X/log_opl_gx_gsmlog.txt" 2>&1 || echo "$X opl gx gsmlog: BUILD FAILED"
	LR_OPL=1 bash "$LR/build_hw.sh" "$T" 5 opl_hw_g5 > "$W/$X/log_opl_hw.txt" 2>&1 || echo "$X opl hw: BUILD FAILED"
done
# outside the model: the unpatched builds against the owners' own outputs in lr/out (a session's OPL helpers, the shipped
# card helpers). A match says the copy of lr/tree is the state those were built from.
for p in "card_gx_g5:lr_g5" "card_hw_g5:lr_hw5c" "opl_gx_g5:lr_opl_4_g5" "opl_gx_nogsm_g5:lr_opl_4n_g5" "opl_hw_g5:lr_opl_4_hw"; do
	a="${p%%:*}"; o="${p##*:}"
	[ -f "$LR/out/$o.bin" ] || { echo "ref   $a vs lr/out/$o.bin: no such file"; continue; }
	ha=$(sha256sum < "$W/A/out/$a.bin" | cut -c1-16); ho=$(sha256sum < "$LR/out/$o.bin" | cut -c1-16)
	[ "$ha" = "$ho" ] && echo "ref   $a = lr/out/$o.bin ($ho)" || echo "ref   $a $ha != lr/out/$o.bin $ho (lr/tree moved on since it was built)"
done
same=0; diff=0; missing=0
for f in "$W/A/out/"*.bin; do
	n=$(basename "$f")
	if [ ! -f "$W/B/out/$n" ]; then echo "MISSING in B: $n"; missing=$((missing+1)); continue; fi
	ha=$(sha256sum < "$f" | cut -c1-16); hb=$(sha256sum < "$W/B/out/$n" | cut -c1-16)
	if [ "$ha" = "$hb" ]; then echo "SAME  $n  $ha  $(stat -c %s "$f") B"; same=$((same+1)); else echo "DIFF  $n  A $ha  B $hb"; diff=$((diff+1)); fi
done
echo "ab_build: $same identical, $diff different, $missing missing (of $(ls "$W/A/out/"*.bin | wc -l) A builds)"
[ $diff -eq 0 ] && [ $missing -eq 0 ] && [ $same -eq 10 ]
