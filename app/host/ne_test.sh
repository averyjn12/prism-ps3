#!/bin/bash
# Prism on non-BC consoles: the host tests of the new units (lr/netemu/PLAN_B_prism_nonbc.md).
#   MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "/path/to/PS3 software/lr/app_ne/host/ne_test.sh" [SRC_DIR]
# SRC_DIR (default ../src) lets a mutant tree be tested with the same files.
set -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="${1:-$HERE/../src}"
B="$HOME/prism_ne_host"
mkdir -p "$B"
rc=0
FL=(-O1 -Wall -Wextra -Wno-format-truncation "-I$SRC" "-I$HERE/stub")
gcc "${FL[@]}" "$HERE/ne_cfg_test.c" "$SRC/ne_cfg.c" -o "$B/ne_cfg_test" || { echo "BROKEN ne_cfg_test build"; exit 3; }
"$B/ne_cfg_test" || rc=1
if [ -f "$HERE/ne_install_test.c" ]; then
  gcc "${FL[@]}" "$HERE/ne_install_test.c" "$SRC/ne_install.c" "$SRC/sha256.c" -o "$B/ne_install_test" || { echo "BROKEN ne_install_test build"; exit 3; }
  "$B/ne_install_test" || rc=1
fi
if [ -f "$HERE/ne_gate_test.c" ]; then
  gcc "${FL[@]}" "$HERE/ne_gate_test.c" "$SRC/ne_gate.c" -o "$B/ne_gate_test" || { echo "BROKEN ne_gate_test build"; exit 3; }
  "$B/ne_gate_test" || rc=1
fi
if [ -f "$HERE/ne_direct_test.c" ]; then	# 12-03: netemu started straight from Prism (ne_direct.h)
  gcc "${FL[@]}" -Wno-unused-parameter "$HERE/ne_direct_test.c" "$SRC/ne_direct_core.c" "$SRC/ps2cap_core.c" "$SRC/sha256.c" \
    -o "$B/ne_direct_test" || { echo "BROKEN ne_direct_test build"; exit 3; }
  "$B/ne_direct_test" || rc=1
fi
if [ -f "$HERE/ne_direct_fs_test.c" ]; then	# 12-03 (test3 on the slim): ne_direct.c itself, on a fake disk
  REN="-Dps2cap_live_read=t_live_read -Dps2cap_check=t_check -Dps2cap_sys_time=t_sys_time -Dps2cap_sys_shutdown=t_sys_shutdown -Dusleep=t_usleep"
  fsb() {   # $1 out, $2 dir of ne_direct.c / ne_direct_core.c, extra flags after
    local out="$1" d="$2"; shift 2
    set -- "$@" "-DNE_DIRECT_LOG=\"$B/nd_$out.log\""   # the direct-start log on the PC, so the test can read it
    gcc "${FL[@]}" -Wno-unused-parameter -I"$HERE/stub_sysfs" "$@" -c "$d/ne_direct.c" -o "$B/nd_$out.o" $REN &&
    gcc "${FL[@]}" -Wno-unused-parameter -I"$HERE/stub_sysfs" "$@" "$HERE/ne_direct_fs_test.c" "$B/nd_$out.o" \
      "$d/ne_direct_core.c" "$SRC/ps2cap_core.c" "$SRC/sha256.c" -o "$B/$out"
  }
  fsb ne_direct_fs "$SRC" || { echo "BROKEN ne_direct_fs_test build"; exit 3; }
  "$B/ne_direct_fs" || rc=1
  # calibration: test3's ne_direct.c on the same disk must FAIL the direct start after a run, as the slim did
  if [ -d "$HERE/../base_test3/src" ]; then
    fsb ne_direct_fs_old "$HERE/../base_test3/src" -DOLD_BUILD || { echo "BROKEN ne_direct_fs_test old build"; exit 3; }
    if "$B/ne_direct_fs_old" > "$B/nd_old.txt"; then
      echo "BROKEN calibration: test3's ne_direct.c passes the stand-in (it failed on the slim)"; exit 3
    elif ! grep -q "^FAIL lv2 took the call and never went down" "$B/nd_old.txt"; then
      echo "BROKEN calibration: test3's send-then-wait-forever does not fail the stand-in:"; cat "$B/nd_old.txt"; exit 3
    elif grep -q "^FAIL after an ne19 start: the direct start is ready" "$B/nd_old.txt"; then
      echo "PASS calibration: test3's ne_direct.c fails the stand-in as it failed on the slim, and its unbounded wait fails it"
    else
      echo "BROKEN calibration: test3 failed, but not on the direct start:"; cat "$B/nd_old.txt"; exit 3
    fi
  fi
fi
if [ -f "$HERE/ne_noship_test.c" ]; then	# 0.90 (Bananafuzzbuddy 12-04): a Prism that carries no NE netemu (build_app.sh NE_SHIP=0)
  gcc "${FL[@]}" -Wno-unused-parameter -I"$HERE/stub_noship" -I"$HERE/stub_sysfs" "$HERE/ne_noship_test.c" "$SRC/ne_prism.c"     "$SRC/ne_install.c" "$SRC/ne_gate.c" "$SRC/ne_cfg.c" "$SRC/sha256.c" -o "$B/ne_noship_test" || { echo "BROKEN ne_noship_test build"; exit 3; }
  "$B/ne_noship_test" || rc=1
fi
echo "ne_test exit $rc"
exit $rc
