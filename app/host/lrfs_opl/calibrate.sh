#!/bin/bash
# 0.87: is host/oplcat_test.sh able to fail? Plant one defect at a time in a copy of the patched lr_fs.c and run it.
# Every plant must end in a FAIL (exit 1); a pass is a blind spot, a BROKEN (exit 2) is not a catch.
#   wsl -d PSBBN -- bash calibrate.sh
H="$(cd "$(dirname "$0")/.." && pwd)"
P="$H/lrfs_opl/lr_fs.c"
i=0; caught=0
plant() {
	i=$((i+1)); D=/tmp/lrfs_plant$i; rm -rf "$D"; mkdir -p "$D"
	python3 - "$P" "$D/lr_fs.c" "$1" "$2" <<'PY' || { echo "plant $i: BROKEN (anchor)"; return; }
import sys
src, dst, a, b = sys.argv[1:5]
s = open(src).read()
if s.count(a) != 1:
    sys.exit("anchor count %d" % s.count(a))
open(dst, "w").write(s.replace(a, b))
PY
	LRFS="$D/lr_fs.c" bash "$H/oplcat_test.sh" > "$D/out.txt" 2>&1; r=$?
	[ $r -eq 1 ] && caught=$((caught+1))
	echo "plant $i ($3): exit $r  $(grep -c '^FAIL' "$D/out.txt") FAIL: $(grep '^FAIL' "$D/out.txt" | head -1 | cut -c1-110)"
}
plant "!(a == 'Z' && b == 'S' && c == 'O') && " "" "no .zso"
plant "		goto take;" "" "falls through to the games rule (split parts, no .zso)"
plant '"/CD", "/DVD"' '"/CDX", "/DVD"' "no CD folder"
plant "	cat_opl = 0;

	return found" "
	return found" "the OPL rule left on for the next lr_fs_list"
echo "calibrate: $caught of $i plants caught"
