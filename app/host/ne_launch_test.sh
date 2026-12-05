#!/bin/bash
# Prism on non-BC consoles: launch.c, 0.87's against the new one, on the same stand-in console (ne_launch_test.c).
#   MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "/path/to/PS3 software/lr/app_ne/host/ne_launch_test.sh" [SRC_DIR]
# 1. both builds' BC event lists must be IDENTICAL (and non-trivial: every case ran)
# 2. the new build's netemu starts (ne): PASS
# SRC_DIR (default ../src) lets a mutant tree be tested.
set -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
NEW="${1:-$HERE/../src}"
BASE="$HERE/../base_087/src"
B="$HOME/prism_ne_host/launch"
mkdir -p "$B"
build() {   # $1 tag, $2 src dir, extra .c files after
  local tag="$1" src="$2"; shift 2
  sed 's/"mftb %0"/"xor %0,%0"/' "$src/launch.c" > "$B/launch_$tag.c"
  gcc -O1 -Wall -Wno-format-truncation -Wno-unused-result -Dfopen=fake_fopen -I"$HERE/stub_sysfs" -I"$HERE/stub_ne" -I"$HERE/stub" -I"$src" \
      "$HERE/ne_launch_test.c" "$B/launch_$tag.c" "$@" -o "$B/ne_launch_$tag" 2> "$B/build_$tag.txt" || { cat "$B/build_$tag.txt"; echo "BROKEN build $tag"; exit 3; }
}
build base "$BASE"
build new "$NEW" "$NEW/ne_cfg.c" "$NEW/ne_gate.c" "$NEW/usbps2.c"
"$B/ne_launch_base" bc > "$B/bc_base.txt" || { echo "BROKEN base run"; exit 3; }
"$B/ne_launch_new" bc > "$B/bc_new.txt" || { echo "BROKEN new run"; exit 3; }
cases=$(grep -c "^== " "$B/bc_base.txt")
events=$(grep -c "^  " "$B/bc_base.txt")
rc=0
if diff -u "$B/bc_base.txt" "$B/bc_new.txt" > "$B/bc_diff.txt"; then
  echo "PASS BC differential: $cases starts on 7 BC configurations, $events lines, identical to 0.87's launch.c"
else
  echo "FAIL BC differential: the new launch.c differs from 0.87's on a BC console:"; head -40 "$B/bc_diff.txt"; rc=1
fi
[ "$cases" = 70 ] || { echo "FAIL BC differential ran $cases cases, want 70"; rc=1; }
"$B/ne_launch_new" ne || rc=1
echo "ne_launch_test exit $rc"
exit $rc
