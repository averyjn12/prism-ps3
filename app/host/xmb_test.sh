#!/bin/bash
# Prism's face over the XMB at start-up (12-04): the host test of src/xmb_face.c (host/xmb_test.c).
#   MSYS_NO_PATHCONV=1 wsl -d PSBBN -- bash "/path/to/PS3 software/lr/app/host/xmb_test.sh" [SRC_DIR]
# SRC_DIR (default ../src) lets a mutant tree be tested with the same files. Exit 0 = passed, 1 = a check FAILED,
# 3 = BROKEN (the expected texts or the build could not be made: never a pass, never a kill).
set -o pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="${1:-$HERE/../src}"
VP="$HERE/../../vshplug"
B="$HOME/prism_xmb_host"
mkdir -p "$B"
# the texts the app must write, from lr/vshplug/tools/step5.py ITSELF (its constant assignments only: nothing of it runs),
# and the sha256 of the two files the pins name
python3 - "$VP/tools/step5.py" "$VP/build/mod39/mod39.sprx" "$VP/build/face/font_cov.bin" > "$B/xmb_expected.h" <<'PYEOF' || { echo "BROKEN: xmb_expected.h"; exit 3; }
import ast, hashlib, os, sys
tree = ast.parse(open(sys.argv[1], encoding="utf-8").read())
ns = {"os": os}
for node in tree.body:
    if isinstance(node, ast.Assign) and all(isinstance(t, ast.Name) for t in node.targets) and \
            node.targets[0].id in ("SCRIPT", "MODULE", "MARKER", "BEGIN", "END", "BLOCK", "BLOCK_EARLY"):
        exec(compile(ast.Module([node], []), "step5", "exec"), ns)
def c(s):
    return '"' + "".join("\\r" if ch == "\r" else "\\n" if ch == "\n" else "\\\"" if ch == '"' else "\\\\" if ch == "\\" else ch for ch in s) + '"'
assert ns["BLOCK_EARLY"].endswith("\r\n") and "wait user" in ns["BLOCK"]
print("#define STEP5_BLOCK %s" % c(ns["BLOCK"]))
print("#define STEP5_BLOCK_EARLY %s" % c(ns["BLOCK_EARLY"]))
for name, p in (("MODULE", sys.argv[2]), ("FONT", sys.argv[3])):
    d = open(p, "rb").read()
    print('#define WANT_%s_SHA "%s"' % (name, hashlib.sha256(d).hexdigest()))
    print("#define WANT_%s_SIZE %dULL" % (name, len(d)))
PYEOF
grep -q "STEP5_BLOCK_EARLY" "$B/xmb_expected.h" || { echo "BROKEN: no STEP5_BLOCK_EARLY"; exit 3; }
gcc -O1 -Wall -Wextra -Wno-format-truncation -I"$SRC" -I"$B" "$HERE/xmb_test.c" "$SRC/xmb_face.c" "$SRC/sha256.c" \
    -o "$B/xmb_test" || { echo "BROKEN xmb_test build"; exit 3; }
"$B/xmb_test" > "$B/xmb_test.txt"
rc=$?
grep -m 40 "^FAIL" "$B/xmb_test.txt"
tail -1 "$B/xmb_test.txt"
[ $rc -le 1 ] || { echo "BROKEN: xmb_test exited $rc (a crash is not a kill)"; exit 3; }
grep -q "^xmb_test: [0-9]* checks" "$B/xmb_test.txt" || { echo "BROKEN: no summary line"; exit 3; }
echo "xmb_test exit $rc"
exit $rc
