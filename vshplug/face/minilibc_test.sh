#!/bin/bash
# PC test of face/minilibc.c, then two known-bad builds that must FAIL it on its own FAIL lines (a crash is BROKEN):
#   1 sqrtf with one Newton step, 2 sscanf without %n. From WSL: bash face/minilibc_test.sh
set -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
B="$HOME/prism_face_minilibc"
mkdir -p "$B"
REN="-Dmalloc=ml_malloc -Dcalloc=ml_calloc -Dfree=ml_free -Dfloorf=ml_floorf -Dceilf=ml_ceilf -Dfminf=ml_fminf -Dfmaxf=ml_fmaxf \
 -Dsqrtf=ml_sqrtf -Datoi=ml_atoi -Dstrcspn=ml_strcspn -Dstrpbrk=ml_strpbrk -Dsscanf=ml_sscanf -Dfgets=ml_fgets -Dfprintf=ml_fprintf"
build() { # <out> <source of minilibc>
	gcc -O2 -fno-builtin -I"$HERE" $REN -c "$2" -o "$B/ml.o" && gcc -O2 "$HERE/minilibc_test.c" "$B/ml.o" -lm -o "$1"
}
build "$B/t" "$HERE/minilibc.c" || exit 1
"$B/t" > "$B/clean.txt"; rc=$?
tail -1 "$B/clean.txt"
[ $rc -eq 0 ] || { grep FAIL "$B/clean.txt"; echo "CLEAN RUN FAILED"; exit 1; }
sed 's/for (i = 0; i < 4; i++)\t\t\t\t\t\/\* Newton/for (i = 0; i < 1; i++)\t\t\t\t\t\/* Newton/' "$HERE/minilibc.c" > "$B/bad1.c"
sed 's/\t\t\tif (\*fmt == .n.) {/\t\t\tif (0) {/' "$HERE/minilibc.c" > "$B/bad2.c"
for k in 1 2; do
	cmp -s "$B/bad$k.c" "$HERE/minilibc.c" && { echo "KNOWN-BAD $k: the plant did not change the source: BROKEN"; exit 1; }
	build "$B/tb$k" "$B/bad$k.c" || { echo "KNOWN-BAD $k did not build: BROKEN"; exit 1; }
	"$B/tb$k" > "$B/bad$k.txt"; rc=$?
	n=$(grep -c '^FAIL' "$B/bad$k.txt")
	if [ $rc -eq 1 ] && [ "$n" -gt 0 ]; then echo "known-bad $k caught: $n FAIL line(s)"; else echo "KNOWN-BAD $k NOT CAUGHT (exit $rc): BROKEN"; exit 1; fi
done
echo "minilibc test: ok"
