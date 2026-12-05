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
# 0.87 (G12): the OPL owner's ship set release_087 (SHIPSET_087.md): both helpers and the carrier, one SHA256SUMS
# 0.90 (12-04): release_090 (SHIPSET_090.md): the PADEMU (EXPERIMENTAL) carrier c9e3bcd3; the helpers unchanged (0.87 pins)
SHIP = os.path.join(LR, "opl", "carrier", "out", "release_090")
SUPERSEDED = ("g5", "hw", "3e_g5", "3e_hw", "3f_hw")	# opl3c (11-28), opl3e (0.86), opl3f A01 (0.86.1): never shipped again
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
GX, HW, ISO = os.path.join(SHIP, "lr_opl_4n_g5.bin"), os.path.join(SHIP, "lr_opl_4_hw.bin"), os.path.join(SHIP, "Prism OPL.iso")
for p in (GX, HW, ISO, os.path.join(SHIP, "SHA256SUMS")) + tuple(os.path.join(PINS, "lr_opl_%s.tested" % k) for k in
                                                                 ("4n_g5", "4_hw") + SUPERSEDED):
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
m = re.search(r"n_games\[P_PS2\] = opl_add_entry\(games\[P_PS2\], n_games\[P_PS2\], MAX_GAMES, opl_emu_offered\(\), OPL_ISO_SIZE, opl_lun\);", gs or "")
check("games.c: the ONE OPL entry is added after every PS2 scan, for this console's OPL only, with the scan's opl_lun",
      gs is not None and m is not None and gs.find("scan_fs_ps2(p, (int)i);") < m.start() and gs.find("scan_ps2();") < m.start(),
      "not after the scans, or not opl_emu_offered() / opl_lun")
# 0.87 (G12): opl_lun is the FIRST card read that holds a file OPL lists, found with OPL's own rule over OPL's folders
oh_ = body(gc, "static int opl_card_holds_game(int d, FILE *lg)")
check("games.c: opl_card_holds_game lists OPL's folders (lr_fs_list_opl), leaves the carrier out, and judges each file with "
      "opl_file_listed through the card reader",
      oh_ is not None and "lr_fs_list_opl()" in oh_ and re.search(r"if \(opl_is_carrier\(nm\) \|\| lr_fs_cat_open\(\(u32\)k, &size, 1\)\)\s*continue;", oh_)
      is not None and "hit = opl_file_listed(nm, NULL, rd_card);" in oh_ and "lr_fs_list()" not in oh_, "not so")
reset = sp.find("opl_lun = -1;") if sp else -1
call = re.search(r"if \(opl_lun < 0 && opl_card_holds_game\(d, lg\)\)\s*opl_lun = d;", sp or "")
det_ = sp.find("fsport_detach();", call.start()) if call else -1
check("games.c: scan_ps2 clears opl_lun first, then per card read, AFTER that card's games and before it is let go, takes the "
      "first card holding an OPL game",
      sp is not None and 0 <= reset < sp.find("for (d = 0; d < 3; d++)") and call is not None and sp.find("n = lr_fs_list();") < call.start()
      and sp.find("n_games[P_PS2]++;") < call.start() and det_ > call.start() and sp.count("opl_card_holds_game") == 1, "not so")
check("games.c: no 0.86 per-card OPL entries are left (opl_add_entries)", "opl_add_entries" not in gc
      and "opl_add_entries" not in rd(os.path.join(SRC, "opl_core.h")) and "opl_add_entries" not in rd(os.path.join(SRC, "opl_core.c")),
      "still there")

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

pins = {k: open(os.path.join(PINS, "lr_opl_%s.tested" % k)).read().strip() for k in ("4n_g5", "4_hw") + SUPERSEDED}
oc = rd(os.path.join(SRC, "opl_core.c"))
oh = rd(os.path.join(SRC, "opl_core.h"))
sums = {ln.split(None, 1)[1].strip().lstrip("*"): ln.split()[0] for ln in open(os.path.join(SHIP, "SHA256SUMS")) if ln.strip()}
sha = {p: hashlib.sha256(open(p, "rb").read()).hexdigest() for p in (GX, HW, ISO)}
check("pins: opl_core.c holds lr/out/lr_opl_4n_g5.tested and lr_opl_4_hw.tested (G12), and they are the ship set's files",
      '"%s"' % pins["4n_g5"] in oc and '"%s"' % pins["4_hw"] in oc and sha[GX] == pins["4n_g5"] == sums.get("lr_opl_4n_g5.bin")
      and sha[HW] == pins["4_hw"] == sums.get("lr_opl_4_hw.bin") and sha[GX].startswith("37af2057") and sha[HW].startswith("dd6e20b1"),
      "a pin differs")
_sup = [k for k in SUPERSEDED if pins[k] in oc or pins[k] in oh or pins[k] in (pins["4n_g5"], pins["4_hw"])]
check("pins: no superseded OPL helper (opl3c 11-28, opl3e 0.86, opl3f A01 0.86.1) is pinned or equal to a shipped one",
      not _sup, "superseded: " + ", ".join(_sup))
mi = re.search(r'#define OPL_ISO_SHA\s+"([0-9a-f]{64})"', oh)
ms = re.search(r"#define OPL_ISO_SIZE\s+(\d+)ULL", oh)
check("pins: opl_core.h's carrier sha256 and size are the ship set's Prism OPL.iso (0.90: the PADEMU carrier, c9e3bcd3...)",
      mi is not None and ms is not None and mi.group(1) == sha[ISO] == sums.get("Prism OPL.iso") and sha[ISO].startswith("c9e3bcd3")
      and int(ms.group(1)) == os.path.getsize(ISO), "differs")
iso = open(ISO, "rb")
iso.seek(0x7800)
mark = iso.read(512)
iso.close()
check("carrier: its marker at 0x7800 is PRISMLR1 mode=opl (games.c has_marker leaves it out, as Prism Launcher.iso) with no lun= of its own",
      mark.startswith(b"PRISMLR1\nmode=opl\n") and b"lun=" not in mark, "not that marker")
bt = rd(bs) if os.path.exists(bs) else ""
check("build_app.sh: packages both G12 OPL helpers and the carrier from release_090, pinned by lr/out and the ship set's "
      "SHA256SUMS, and refuses every superseded helper",
      "lr_opl_${V}_$T.tested" in bt and 'SUPERS="lr_opl_$T lr_opl_3e_$T"' in bt and 'SUPERS="$SUPERS lr_opl_3f_hw"' in bt
      and 'echo "lr_opl_${V}_$T: that is a superseded build ($s): refused"' in bt and 'for k in "g5:gx:4n" "hw:hw:4"; do' in bt
      and "opl/carrier/out/release_090}" in bt and "c9e3bcd36e46f5aa" in bt and 'grep -q "^$HAVE_O .*lr_opl_${V}_$T.bin" "$OPL_SHIP/SHA256SUMS"' in bt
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
for f in ("opl_core.c", "ps2cap_core.c", "sha256.c", "discid.c"):	# 0.87: discid.c (opl_file_listed reads SYSTEM.CNF)
    warn += cc(["-c", os.path.join(SRC, f), "-o", os.path.join(W, f[:-2] + ".o")])
for f in ("opl.c", "ps2cap.c"):
    warn += cc(["-Dfopen=fake_fopen", "-c", os.path.join(SRC, f), "-o", os.path.join(W, f[:-2] + ".o")])
cc([os.path.join(HERE, "opl_test.c")] + [os.path.join(W, f + ".o") for f in ("opl", "opl_core", "ps2cap", "ps2cap_core", "sha256", "discid")]
   + ["-o", H])
check("opl.c, opl_core.c and discid.c build with -Wall -Wextra and no warning", not re.search(r"(opl|opl_core|discid)\.c:\d+:\d+: warning", warn),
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
