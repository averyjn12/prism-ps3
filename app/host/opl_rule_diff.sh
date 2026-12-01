#!/bin/bash
# 0.87: Prism's port of OPL's listing rule against the fork's own code (host/opl_rule_diff.c says what and why). WSL:
#   bash host/opl_rule_diff.sh [n_random]       exit 0 = the same on every case, 1 = a difference, 2 = broken
# OPL_RULE_SRC=<dir> tests another copy of src (host/opl_mutants.py).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="${OPL_RULE_SRC:-$HERE/../src}"
FORK="$HOME/opl_prism"
W=/tmp/opl_rule_diff
rm -rf "$W"; mkdir -p "$W/inc"
[ -f "$FORK/src/supportbase.c" ] && [ -f "$FORK/src/ps2cnf.c" ] || { echo "BROKEN: no fork at $FORK"; exit 2; }
# the fork's functions, unchanged: isValidIsoName and GetStartupExecName out of supportbase.c, all of ps2cnf.c
fn() { awk -v s="$1" 'index($0, s) == 1 { on = 1 } on { print } on && /^}/ { exit }' "$FORK/src/supportbase.c"; }
{
	echo '#include <stdio.h>'
	echo '#include <string.h>'
	echo '#include "ps2cnf.h"'
	echo '#define LOG(...) ((void)0)'
	echo '#define u8 unsigned char'
	awk '/^enum GAME_FORMAT \{/ { on = 1 } on { print } on && /^\};/ { exit }' "$FORK/include/supportbase.h"	# the fork's own values
	fn "int isValidIsoName(char *name, int *pNameLen)"
	fn "static int GetStartupExecName(const char *path, char *filename, int maxlength)"
	echo 'int fork_GetStartupExecName(const char *path, char *filename, int maxlength) { return GetStartupExecName(path, filename, maxlength); }'
} > "$W/fork_rule.c"
grep -q "isValidIsoName" "$W/fork_rule.c" && grep -q "ps2cnfGetBootFile(path, ps2disc_boot)" "$W/fork_rule.c" \
	|| { echo "BROKEN: the functions were not found in the fork's supportbase.c"; exit 2; }
cp "$FORK/include/ps2cnf.h" "$W/inc/"
: > "$W/inc/ioman.h"
sha256sum "$FORK/src/supportbase.c" "$FORK/src/ps2cnf.c" | sed 's/^/fork /' | cut -c1-21,70-
gcc -O1 -w -I"$W/inc" -c "$W/fork_rule.c" -o "$W/fork_rule.o" || { echo "BROKEN: the fork's code"; exit 2; }
gcc -O1 -w -I"$W/inc" -DLOG\(...\)= -c "$FORK/src/ps2cnf.c" -o "$W/ps2cnf.o" || { echo "BROKEN: ps2cnf.c"; exit 2; }
gcc -O1 -Wall -Wextra -I"$HERE/stub" -I"$SRC" -c "$SRC/opl_core.c" -o "$W/opl_core.o" || { echo "BROKEN: opl_core.c"; exit 2; }
gcc -O1 -Wall -I"$HERE/stub" -I"$SRC" -c "$SRC/discid.c" -o "$W/discid.o" || { echo "BROKEN: discid.c"; exit 2; }
gcc -O1 -Wall -I"$HERE/stub" -I"$SRC" "$HERE/opl_rule_diff.c" "$W/fork_rule.o" "$W/ps2cnf.o" "$W/opl_core.o" "$W/discid.o" -o "$W/t" \
	|| { echo "BROKEN: the harness"; exit 2; }
"$W/t" "$W" "${1:-20000}"
