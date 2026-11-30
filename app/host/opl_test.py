"""0.86: PC checks of OPL for Prism in Prism's PS2 list (src/opl.c, src/opl_core.c; the contract is the OPL owner's
lr/opl/carrier/out/release_086/SHIPSET_086.md), in WSL:

    python3 host/opl_test.py [--src DIR]        exit 0 = all passed, 1 = a check FAILED, 2 = BROKEN (not a result)

1. Static: the 11-28 opl3c helper's name is in no app source; the carrier is left out of both PS2 scans and the OPL
   entries are added after them (games.c); start() routes an OPL entry before anything else and refuses every PS2 start
   while a failed OPL start's map is left (main.c); the pins in opl_core.c / opl_core.h are the ship set's
   (lr/out/lr_opl_3e_*.tested, the ISO's sha256, SHA256SUMS), never the opl3c pair; the carrier carries the mode=opl
   marker at 0x7800 (games.c has_marker hides it as it hides Prism Launcher.iso) with no lun= of its own.
2. host/opl_test.c with src/opl.c, opl_core.c, ps2cap.c, ps2cap_core.c, sha256.c on a stand-in console (in-memory files,
   Cobra's map, webMAN, the mount, syscall 379): the trigger's bytes, the helper per console type, the order of a start,
   wrong sha256s, the opl3c name, the entries per card slot (none on netemu), 'P' left alone, no capture = no start.
The ship set is read from lr/opl (read only). --src points the run at another copy of the source (host/opl_mutants.py)."""
import hashlib
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LR = os.path.normpath(os.path.join(HERE, "..", ".."))
SRC = os.path.normpath(os.path.join(HERE, "..", "src"))
if "--src" in sys.argv:
    SRC = os.path.abspath(sys.argv[sys.argv.index("--src") + 1])
APP = os.path.dirname(SRC) if "--src" in sys.argv else os.path.normpath(os.path.join(HERE, ".."))
SHIP = os.path.join(LR, "opl", "carrier", "out", "release_086")
# 0.86.1: the CECHA / CECHB helper is opl3f from release_087_a01 (SHIPSET_087_A01.md); the rest stays release_086
SHIP_A01 = os.path.join(LR, "opl", "carrier", "out", "release_087_a01")
PINS = os.path.join(LR, "out")
W = os.environ.get("OPL_W", "/tmp/prism_opl_test")
os.makedirs(W, exist_ok=True)
OLD = "prism_stage2_" + "opl.bin"	# the 11-28 opl3c helper's name on the E01 (put together so this file does not match itself)

lines = []


def _crash(kind, value, tb):
    """a crash of this script is BROKEN (exit 2), never a FAIL"""
    import traceback
    traceback.print_exception(kind, value, tb)
    print("BROKEN: the test script itself crashed")
    sys.exit(2)


sys.excepthook = _crash


def check(what, ok, detail=""):
    lines.append(("PASS " if ok else "FAIL ") + what + ("" if ok or not detail else ": " + detail))
    print(lines[-1], flush=True)


def broken(why):
    print("BROKEN: " + why)
    sys.exit(2)


def rd(p):
    return open(p, encoding="latin-1").read()


def body(text, head):
    """the text of the C function whose definition starts with head, to its closing brace at column 0"""
    i = text.find(head)
    if i < 0:
        return None
    j = text.find("\n}\n", i)
    return text[i:j + 2] if j > 0 else None


# ---------------------------------------------------------------- inputs (a missing input is never a pass)
GX, HW, ISO = os.path.join(SHIP, "lr_opl_3e_g5.bin"), os.path.join(SHIP_A01, "lr_opl_3f_hw.bin"), os.path.join(SHIP, "Prism OPL.iso")
for p in (GX, HW, ISO, os.path.join(SHIP, "SHA256SUMS"), os.path.join(SHIP_A01, "SHA256SUMS")) + tuple(os.path.join(PINS, f) for f in
          ("lr_opl_3e_g5.tested", "lr_opl_3f_hw.tested", "lr_opl_3e_hw.tested", "lr_opl_g5.tested", "lr_opl_hw.tested")):
    if not os.path.exists(p):
        broken("%s is missing" % p)
for f in ("opl.c", "opl_core.c", "opl_core.h", "games.c", "main.c", "ps2cap.c"):
    if not os.path.exists(os.path.join(SRC, f)):
        broken("src/%s is missing" % f)

# ---------------------------------------------------------------- 1. static
hits = []
for f in sorted(os.listdir(SRC)):
    if f.endswith((".c", ".h")) and OLD in rd(os.path.join(SRC, f)):
        hits.append(f)
bs = os.path.join(APP, "build_app.sh")
if os.path.exists(bs) and OLD in rd(bs):
    hits.append("build_app.sh")
check("the opl3c helper's name (/dev_hdd0/tmp/%s) is in no app source" % OLD, not hits, ", ".join(hits))

gc = rd(os.path.join(SRC, "games.c"))
sp = body(gc, "static void scan_ps2(void)")
sf = body(gc, "static void scan_fs_ps2(const char *dir, int where)")
gs = body(gc, "void games_scan(void)")
check("games.c: the card scan (scan_ps2) leaves the carrier out", sp is not None and re.search(r"if \(opl_is_carrier\(nm\)\)\s*continue;", sp) is not None,
      "no opl_is_carrier test in scan_ps2")
check("games.c: the hard-disk / USB PS2ISO scan (scan_fs_ps2) leaves the carrier out by name, and by its marker as before",
      sf is not None and re.search(r"if \(opl_is_carrier\(g->path\) \|\|[^\n]*has_marker\(g->path\)\)\s*continue;", sf) is not None,
      "not both tests")
m = re.search(r"n_games\[P_PS2\] = opl_add_entries\(games\[P_PS2\], n_games\[P_PS2\], MAX_GAMES, opl_emu_offered\(\), OPL_ISO_SIZE\);", gs or "")
check("games.c: the OPL entries are added after every PS2 scan, for this console's OPL only",
      gs is not None and m is not None and gs.find("scan_fs_ps2(p, (int)i);") < m.start(), "not after the scans, or not opl_emu_offered()")

mc = rd(os.path.join(SRC, "main.c"))
st = body(mc, "static int start(const game_t *g)")
check("main.c: start() sends an OPL entry to start_opl before any game check",
      st is not None and re.search(r"\{\s*char why\[200\], msg\[260\];\s*int r;\s*if \(g->kind == KIND_OPL\)\s*return start_opl\(g\);", st) is not None,
      "not the first thing")
ml = st.find("opl_map_left()") if st else -1
check("main.c: start() refuses every PS2 start while a failed OPL start's map is left, before the capture check",
      st is not None and ml > 0 and ml < st.find("!ps2cap_ready()") and re.search(r"opl_map_left\(\)\)\s*\{[^}]*ui_say\([^}]*return 0;", st, re.S) is not None,
      "no such refusal")
so = body(mc, "static int start_opl(const game_t *g)")
check("main.c: start_opl() asks ps2_ready() (the PS2 setup) and shows ps2cap's message for PS2CAP_NOT_SENT",
      so is not None and "ps2_ready(why, sizeof why)" in so and re.search(r"r == PS2CAP_NOT_SENT\)\s*\{\s*ui_say\(PS2CAP_MSG\);", so) is not None,
      "not so")

pins = {k: open(os.path.join(PINS, "lr_opl_%s.tested" % k)).read().strip() for k in ("3e_g5", "3f_hw", "3e_hw", "g5", "hw")}
oc = rd(os.path.join(SRC, "opl_core.c"))
oh = rd(os.path.join(SRC, "opl_core.h"))
sums = {ln.split(None, 1)[1].strip().lstrip("*"): ln.split()[0] for ln in open(os.path.join(SHIP, "SHA256SUMS")) if ln.strip()}
sums_a01 = {ln.split(None, 1)[1].strip().lstrip("*"): ln.split()[0] for ln in open(os.path.join(SHIP_A01, "SHA256SUMS")) if ln.strip()}
sha = {p: hashlib.sha256(open(p, "rb").read()).hexdigest() for p in (GX, HW, ISO)}
check("pins: opl_core.c holds lr/out/lr_opl_3e_g5.tested and lr_opl_3f_hw.tested, and they are the ship sets' files",
      '"%s"' % pins["3e_g5"] in oc and '"%s"' % pins["3f_hw"] in oc and sha[GX] == pins["3e_g5"] == sums.get("lr_opl_3e_g5.bin")
      and sha[HW] == pins["3f_hw"] == sums_a01.get("lr_opl_3f_hw.bin"), "a pin differs")
check("pins: never the superseded 0.86 CECHA / CECHB helper (lr_opl_3e_hw.tested: no games, no Bluetooth on the A01)",
      pins["3e_hw"] not in oc and pins["3e_hw"] not in oh and pins["3e_hw"] != pins["3f_hw"], "the opl3e A01 pin")
check("pins: never the superseded opl3c pair (lr_opl_g5.tested, lr_opl_hw.tested)",
      pins["g5"] not in oc and pins["hw"] not in oc and pins["g5"] not in oh and pins["hw"] not in oh and pins["g5"] != pins["3e_g5"], "an opl3c pin")
mi = re.search(r'#define OPL_ISO_SHA\s+"([0-9a-f]{64})"', oh)
ms = re.search(r"#define OPL_ISO_SIZE\s+(\d+)ULL", oh)
check("pins: opl_core.h's carrier sha256 and size are the ship set's Prism OPL.iso (61cdc7d2...)",
      mi is not None and ms is not None and mi.group(1) == sha[ISO] == sums.get("Prism OPL.iso") and sha[ISO].startswith("61cdc7d2")
      and int(ms.group(1)) == os.path.getsize(ISO), "differs")
iso = open(ISO, "rb")
iso.seek(0x7800)
mark = iso.read(512)
iso.close()
check("carrier: its marker at 0x7800 is PRISMLR1 mode=opl (games.c has_marker leaves it out, as Prism Launcher.iso) with no lun= of its own",
      mark.startswith(b"PRISMLR1\nmode=opl\n") and b"lun=" not in mark, "not that marker")
bt = rd(bs) if os.path.exists(bs) else ""
check("build_app.sh: packages both OPL helpers and the carrier from the ship set, pinned, and refuses the opl3c pair",
      "lr_opl_${V}_$T.tested" in bt and 'lr_opl_$T.tested' in bt and 'lr_opl_3e_$T.tested' in bt and 'echo "lr_opl_${V}_$T: that is a superseded build: refused"' in bt
      and '"g5:gx:3e:$OPL_SHIP" "hw:hw:3f:$OPL_SHIP_A01"' in bt and "release_087_a01" in bt and "61cdc7d2" in bt
      and '"$B/pkg/USRDIR/setup/opl.iso"' in bt and '"$B/pkg/USRDIR/setup/prism_opl_$D.bin"' in bt, "not so")
# 0.86.1: the A01 card-game helper is lr_hw5c (the BT wait), pinned by its .tested, and 0.86's lr_hw5a (04150d18) refused
_a01 = PINS	# lr/out, also when --src runs a copy
_want = rd(os.path.join(_a01, "lr_hw5c.tested")).strip() if os.path.exists(os.path.join(_a01, "lr_hw5c.tested")) else ""
check("build_app.sh: the A01 card helper is lr_hw5c, pinned by lr_hw5c.tested (9643af40), 0.86's lr_hw5a refused",
      'cp "$HERE/../out/lr_hw5c.bin" "$B/pkg/USRDIR/setup/prism_stage2_a01.bin"' in bt and 'cat "$HERE/../out/lr_hw5c.tested"' in bt
      and '[ "$HAVE_A" = "04150d1834ba4352ad6141812f22790c2d4f6a1ac56f6bdd0a017ac6a7bab0f3" ]' in bt and "lr_hw5a.bin" not in bt
      and _want == "9643af4070d9227cb4ab13a8caccb65ba59331642d96d2c8f37490f59ae8a9b5"
      and os.path.exists(os.path.join(_a01, "lr_hw5c.bin"))
      and hashlib.sha256(open(os.path.join(_a01, "lr_hw5c.bin"), "rb").read()).hexdigest() == _want, "not so")

# ---------------------------------------------------------------- 2. the stand-in console
H = os.path.join(W, "opl_test")
FL = ["-O1", "-Wall", "-Wextra", "-Wno-format-truncation", "-I" + os.path.join(HERE, "stub_sysfs"), "-I" + os.path.join(HERE, "stub"), "-I" + SRC]


def cc(args):
    r = subprocess.run(["gcc"] + FL + args, capture_output=True, text=True)
    if r.returncode:
        broken("the build failed:\n" + r.stderr[-3000:])
    return r.stderr


warn = ""
for f in ("opl_core.c", "ps2cap_core.c", "sha256.c"):
    warn += cc(["-c", os.path.join(SRC, f), "-o", os.path.join(W, f[:-2] + ".o")])
for f in ("opl.c", "ps2cap.c"):
    warn += cc(["-Dfopen=fake_fopen", "-c", os.path.join(SRC, f), "-o", os.path.join(W, f[:-2] + ".o")])
cc([os.path.join(HERE, "opl_test.c")] + [os.path.join(W, f + ".o") for f in ("opl", "opl_core", "ps2cap", "ps2cap_core", "sha256")] + ["-o", H])
check("opl.c and opl_core.c build with -Wall -Wextra and no warning", not re.search(r"(opl|opl_core)\.c:\d+:\d+: warning", warn),
      warn[-600:])
r = subprocess.run([H, "--gx", GX, "--hw", HW, "--iso", ISO], capture_output=True, text=True, timeout=300)
out = r.stdout.split("\n")
summary = [ln for ln in out if ln.startswith("opl: ")]
if r.returncode not in (0, 1) or not summary:
    print("\n".join(out[-20:]))
    print(r.stderr[-2000:])
    broken("the harness did not finish (exit %d, %s)" % (r.returncode, "no summary" if not summary else summary[0]))
for ln in out:
    if ln.startswith(("PASS ", "FAIL ")):
        lines.append(ln)
        print(ln)

nf = sum(1 for ln in lines if ln.startswith("FAIL"))
print("opl suite: %d checks, %d failed" % (len(lines), nf))
sys.exit(1 if nf else 0)
