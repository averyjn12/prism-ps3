#!/bin/bash
# PC test of face/minilibc2.c, then known-bad builds that must FAIL it on its own FAIL lines (a crash is BROKEN):
#   1 memmove always copies forward, 2 vsnprintf ignores '-', 3 qsort compares the wrong way, 4 fseek ignores whence.
# From WSL: bash face/minilibc2_test.sh
set -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
B="$HOME/prism_face_minilibc2"
mkdir -p "$B"
NAMES="memcpy memmove memset memcmp strlen strcpy strncpy strcmp strncmp strchr strrchr strstr vsnprintf snprintf qsort fopen fclose fread fwrite fseek ftell"
REN=""; for n in $NAMES; do REN="$REN -D$n=ml_$n"; done
build() { # <out> <source>
	gcc -O2 -fno-builtin -fno-tree-loop-distribute-patterns -I"$HERE" $REN -c "$2" -o "$B/m2.o" \
		&& gcc -O2 -Wno-format -Wno-format-truncation "$HERE/minilibc2_test.c" "$B/m2.o" -o "$1"
}
build "$B/t" "$HERE/minilibc2.c" || exit 1
"$B/t" > "$B/clean.txt"; rc=$?
tail -1 "$B/clean.txt"
[ $rc -eq 0 ] || { grep FAIL "$B/clean.txt"; echo "CLEAN RUN FAILED"; exit 1; }
sed 's/\tif (a < b || a >= b + n)/\tif (1)/' "$HERE/minilibc2.c" > "$B/bad1.c"
sed 's/\t\t\t\tleft = 1;/\t\t\t\tleft = 0;/' "$HERE/minilibc2.c" > "$B/bad2.c"
sed 's/cmp(b + (j - gap) \* size, b + j \* size) > 0/cmp(b + (j - gap) * size, b + j * size) < 0/' "$HERE/minilibc2.c" > "$B/bad3.c"
sed 's/cellFsLseek(f->fd, off, whence, &pos)/cellFsLseek(f->fd, off, 0, \&pos)/' "$HERE/minilibc2.c" > "$B/bad4.c"
for k in 1 2 3 4; do
	cmp -s "$B/bad$k.c" "$HERE/minilibc2.c" && { echo "KNOWN-BAD $k: the plant did not change the source: BROKEN"; exit 1; }
	build "$B/tb$k" "$B/bad$k.c" || { echo "KNOWN-BAD $k did not build: BROKEN"; exit 1; }
	timeout 20 "$B/tb$k" > "$B/bad$k.txt"; rc=$?
	n=$(grep -c '^FAIL' "$B/bad$k.txt")
	if [ $rc -eq 1 ] && [ "$n" -gt 0 ]; then echo "known-bad $k caught: $n FAIL line(s)"; else echo "KNOWN-BAD $k NOT CAUGHT (exit $rc): BROKEN"; exit 1; fi
done
echo "minilibc2 test: ok"
