#!/bin/bash
# which outside symbols launch.c needs on the host (for the BC differential harness)
HERE="$(cd "$(dirname "$0")" && pwd)"
B="$HOME/prism_ne_host"
mkdir -p "$B"
for v in base new; do
  SRC="$HERE/../src"; [ $v = base ] && SRC="$HERE/../base_087/src"
  sed 's/"mftb %0"/"xor %0,%0"/' "$SRC/launch.c" > "$B/launch_$v.c"
  gcc -O1 -w -I"$HERE/stub_sysfs" -I"$HERE/stub_ne" -I"$HERE/stub" -I"$SRC" -c "$B/launch_$v.c" -o "$B/launch_$v.o" 2>&1 | head -20
  echo "== $v undefined:"
  nm -u "$B/launch_$v.o" | awk '{print $2}' | tr '\n' ' '
  echo
done
