"""0.86: PC checks of the app side of the PS2 start-block capture (lr/app/PS2_CAPTURE_SPEC.md, "PC checks: App"), in WSL:

    python3 host/ps2cap_test.py [--src DIR]        exit 0 = all passed, 1 = a check FAILED, 2 = BROKEN (not a result)

1. Static: no app source includes ps2_block.h or names ps2_block_tpl (Prism never sends the template), and
   launch_ps2_now() goes through ps2cap_send().
2. ps2_emu's own unpack of the block, read out of re/work/ps2_emu.elf (0x1f7d8-0x1fa00) with the small PowerPC reader
   below, NOT from the research table the app's table was written from. Its coverage is held against the research's
   "not carried" list, and the app's table (src/ps2cap_core.c, dumped by the harness) against it field by field.
3. host/ps2cap_test.c with src/ps2cap.c, ps2cap_core.c, sha256.c: start-up, send, refusals, kind 2 through the ELF's
   unpack, the two 11-22 bench captures, the published (scrubbed) template, the echo and privacy.
4. host/logcopy_test.c with src/logcopy.c: the log bundle never takes prism_block.bin or its record.

The bench captures hold the owner's pad pairing and LAN data: the harness reads them from lr/bench into memory only and
prints check names, never a value. --src points the whole run at another copy of the source (host/ps2cap_mutants.py)."""
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LR = os.path.normpath(os.path.join(HERE, "..", ".."))
SRC = os.path.normpath(os.path.join(HERE, "..", "src"))
if "--src" in sys.argv:
    SRC = os.path.abspath(sys.argv[sys.argv.index("--src") + 1])
TOOLS = os.path.join(HERE, "..", "tools")
BENCH = os.path.join(LR, "bench")
ELF = os.path.normpath(os.path.join(LR, "..", "re", "work", "ps2_emu.elf"))
W = os.environ.get("PS2CAP_W", "/tmp/prism_ps2cap")
os.makedirs(W, exist_ok=True)

lines = []


def _crash(kind, value, tb):
    """a crash of this script is BROKEN (exit 2), never a FAIL: a mutant run must not count it as a kill"""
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


# ---------------------------------------------------------------- inputs (a missing input is never a pass)
for p, what in ((ELF, "ps2_emu.elf"), (os.path.join(BENCH, "capture_2026-11-22.bin"), "the 18:54 bench capture"),
                (os.path.join(BENCH, "capture2_2026-11-22.bin"), "the 18:59 bench capture"),
                (os.path.join(SRC, "ps2_block.h"), "src/ps2_block.h (the template's layout, scrubbed below)"),
                (os.path.join(TOOLS, "ps2_block_public.py"), "tools/ps2_block_public.py")):
    if not os.path.exists(p):
        broken("%s is missing (%s)" % (what, p))

# ---------------------------------------------------------------- 1. static
bad = []
for f in sorted(os.listdir(SRC)):
    if f.endswith((".c", ".h")) and f != "ps2_block.h":
        t = open(os.path.join(SRC, f), encoding="latin-1").read()
        if re.search(r'#\s*include\s*[<"][^>"]*ps2_block\.h[>"]', t) or "ps2_block_tpl" in t:
            bad.append(f)
check("no app source includes ps2_block.h or names ps2_block_tpl: the template is not in the app", not bad, ", ".join(bad))
lt = open(os.path.join(SRC, "launch.c"), encoding="latin-1").read()
check("launch_ps2_now() is ps2cap_send()", re.search(r"int launch_ps2_now\(void\)\s*\{\s*return ps2cap_send\(\);", lt) is not None,
      "launch_ps2_now does something else")

# ---------------------------------------------------------------- 2. ps2_emu's unpack, from the ELF
d = open(ELF, "rb").read()
phoff = struct.unpack_from(">Q", d, 0x20)[0]
phentsize, phnum = struct.unpack_from(">HH", d, 0x36)
segs = []
for i in range(phnum):
    t, fl, off, va, pa, fs, ms, al = struct.unpack_from(">IIQQQQQQ", d, phoff + i * phentsize)
    if t == 1:
        segs.append((va, off, fs))


def at(a, fmt=">I"):
    for va, off, fs in segs:
        if va <= a < va + fs:
            return struct.unpack_from(fmt, d, off + a - va)[0]
    return None


def sx(v):
    return v - 0x10000 if v & 0x8000 else v


BLK0, BLKN = 0xE0, 0x4F0	# the block's place on the handler's stack (ld r4, 0xe0(r1) is its clock)
MEMCPY, CLOCKFN = 0xd574, 0xf864
# r30 is the struct the helper saves: the handler loads it at entry from the TOC slot that holds 0x500d68
check("ps2_emu: the handler's r30 = TOC slot 0x4E4418 = 0x500d68 (the struct the helper saves)",
      at(0x1f49c) == 0xebc28b58 and at(0x4e4418, ">Q") == 0x500d68, "not what the research says")
# 0xd574 copies r5 bytes from r4 to r3 (its short forward loop: lbz r3,0(r4); addi r4,1; stb r3,0(r7); addi r7,1; bdnz,
# with r7 = r3 from mr r7,r3)
check("ps2_emu: 0xd574 is a byte copy (dst r3, src r4, length r5)",
      at(0xd590) == 0x7c671b78 and [at(0xd5e8 + 4 * k) for k in range(5)] == [0x88640000, 0x38840001, 0x98670000, 0x38e70001, 0x4200fff0],
      "not the copy loop")
regs = {30: ("st", 0)}
tmp = {}
emap = []
why = None
for a in range(0x1f7d8, 0x1fa00, 4):
    w = at(a)
    op, rt, ra = w >> 26, (w >> 21) & 31, (w >> 16) & 31
    if w == 0x60000000:
        continue
    if op in (34, 40, 42, 32) or (op == 58 and (w & 3) == 0):	# lbz lhz lha lwz ld
        width = {34: 1, 40: 2, 42: 2, 32: 4, 58: 8}[op]
        disp = sx(w & 0xfffc) if op == 58 else sx(w & 0xffff)
        if ra == 1 and BLK0 <= disp < BLK0 + BLKN:
            regs[rt] = ("blk", disp - BLK0, width, op == 42)
        elif ra == 1 and disp in tmp and tmp[disp][1] == width:
            regs[rt] = ("blk", tmp[disp][0], width, False)
        else:
            why = "a load from somewhere else at %#x" % a
    elif op in (38, 44, 36) or (op == 62 and (w & 3) == 0):	# stb sth stw std
        width = {38: 1, 44: 2, 36: 4, 62: 8}[op]
        disp = sx(w & 0xfffc) if op == 62 else sx(w & 0xffff)
        v = regs.get(rt)
        if regs.get(ra) != ("st", 0) or not v or v[0] != "blk" or v[2] > width:
            why = "a store that is not a block field into the struct at %#x" % a
        else:
            emap.append((v[1], v[2], disp, width, int(v[3])))
    elif op == 14:							# addi / li
        disp = sx(w & 0xffff)
        if ra == 0:
            regs[rt] = ("imm", disp)
        elif ra == 1:
            regs[rt] = ("bptr", disp - BLK0) if BLK0 <= disp < BLK0 + BLKN else ("tmp", disp)
        elif regs.get(ra) == ("st", 0):
            regs[rt] = ("sptr", disp)
        else:
            why = "an addi from an unknown register at %#x" % a
    elif op == 31 and ((w >> 1) & 0x3ff) == 922:			# extsh ra, rs
        v = regs.get(rt)
        if v and v[0] == "blk":
            regs[ra] = ("blk", v[1], v[2], True)
        else:
            why = "extsh of a non-field at %#x" % a
    elif op == 31 and ((w >> 1) & 0x3ff) == 444 and rt == (w >> 11) & 31:	# mr ra, rs
        regs[ra] = regs.get(rt)
    elif op == 18 and (w & 1):						# bl
        li = w & 0x03fffffc
        li = li - 0x04000000 if li & 0x02000000 else li
        tgt = li if w & 2 else a + li
        if tgt == MEMCPY:
            dst, src, n = regs.get(3), regs.get(4), regs.get(5)
            if not (src and src[0] == "bptr" and n and n[0] == "imm" and dst and dst[0] in ("sptr", "tmp")):
                why = "a copy that is not block -> struct or stack at %#x" % a
            elif dst[0] == "sptr":
                emap.append((src[1], n[1], dst[1], 0, 0))
            else:
                tmp[dst[1]] = (src[1], n[1])
        elif tgt != CLOCKFN:
            why = "a call to %#x at %#x" % (tgt, a)
        for r in [0] + list(range(3, 13)):
            regs.pop(r, None)
    else:
        why = "an instruction the reader does not know at %#x (%08x)" % (a, w)
    if why:
        break
end_w = at(0x1fa00)
check("ps2_emu: the unpack 0x1f7d8-0x1fa00 read to its end (a branch out)", why is None and end_w >> 26 == 18 and not end_w & 1, why or "no branch at 0x1fa00")
emap.sort()
cov = [0] * BLKN
for b, n, s, slot, sg in emap:
    for k in range(b, b + n):
        cov[k] += 1
NOT_CARRIED = set(range(0x95, 0x98)) | {0x21E, 0x21F, 0x4CF} | set(range(0x4E1, 0x4E4)) | set(range(0x4E9, 0x4F0))	# research 9.1.2
check("ps2_emu: no block byte is unpacked twice", max(cov) == 1, "some byte twice")
holes = {k for k in range(BLKN) if not cov[k]}
check("ps2_emu: the bytes it drops are the research's 'not carried' list exactly (%d fields read)" % len(emap), holes == NOT_CARRIED,
      "dropped but not listed: %s; listed but carried: %s" % (sorted("%#x" % k for k in holes - NOT_CARRIED), sorted("%#x" % k for k in NOT_CARRIED - holes)))
spans = sorted((s, s + (slot or n)) for b, n, s, slot, sg in emap)
check("ps2_emu: the struct places do not overlap and fit in 0x970", all(spans[i][1] <= spans[i + 1][0] for i in range(len(spans) - 1)) and spans[-1][1] <= 0x970,
      "overlap or past 0x970")
with open(os.path.join(W, "elfmap.txt"), "w") as f:
    for e in emap:
        f.write("%x %x %x %x %x\n" % e)

# ---------------------------------------------------------------- the published template (scrubbed), for one case
sys.path.insert(0, os.path.abspath(TOOLS))
import ps2_block_public	# noqa: E402
_, tpl = ps2_block_public._array(ps2_block_public.scrub(open(os.path.join(SRC, "ps2_block.h"), newline="").read()))
open(os.path.join(W, "tpl_pub.bin"), "wb").write(bytes(tpl))

# ---------------------------------------------------------------- 3. the harness
H = os.path.join(W, "ps2cap_test")
FL = ["-O1", "-Wall", "-Wextra", "-Wno-format-truncation", "-I" + os.path.join(HERE, "stub_sysfs"), "-I" + os.path.join(HERE, "stub"), "-I" + SRC]


def cc(args):
    r = subprocess.run(["gcc"] + FL + args, capture_output=True, text=True)
    if r.returncode:
        broken("the build failed:\n" + r.stderr[-3000:])


for f in ("ps2cap_core.c", "sha256.c"):
    cc(["-c", os.path.join(SRC, f), "-o", os.path.join(W, f[:-2] + ".o")])
cc(["-Dfopen=fake_fopen", "-c", os.path.join(SRC, "ps2cap.c"), "-o", os.path.join(W, "ps2cap.o")])
cc([os.path.join(HERE, "ps2cap_test.c"), os.path.join(W, "ps2cap.o"), os.path.join(W, "ps2cap_core.o"), os.path.join(W, "sha256.o"), "-o", H])

r = subprocess.run([H, "--dump-map"], capture_output=True, text=True)
if r.returncode:
    broken("the harness's --dump-map failed (%d)" % r.returncode)
app = sorted(tuple(int(x, 16) for x in ln.split()) for ln in r.stdout.split("\n") if ln.strip())
elf4 = sorted(e[:4] for e in emap)
check("the app's rebuild table = ps2_emu's unpack, field by field (%d)" % len(elf4), app == elf4,
      "block offsets that differ: %s" % sorted({"%#x" % e[0] for e in set(app) ^ set(elf4)}))

r = subprocess.run([H, "--map", os.path.join(W, "elfmap.txt"), "--bench", os.path.join(BENCH, "capture_2026-11-22.bin"),
                    os.path.join(BENCH, "capture2_2026-11-22.bin"), "--tpl", os.path.join(W, "tpl_pub.bin")],
                   capture_output=True, text=True, timeout=120)
out = r.stdout.split("\n")
summary = [ln for ln in out if ln.startswith("ps2cap: ")]
if r.returncode not in (0, 1) or not summary:
    print("\n".join(out[-20:]))
    broken("the harness did not finish (exit %d, %s)" % (r.returncode, "no summary" if not summary else summary[0]))
for ln in out:
    if ln.startswith(("PASS ", "FAIL ")):
        lines.append(ln)
        print(ln)
    elif ln.startswith("INFO "):
        print(ln)	# check names only (the harness prints no value)

# ---------------------------------------------------------------- 4. logcopy
LW = os.path.join(W, "logcopy")
os.makedirs(LW, exist_ok=True)
for f in ("logcopy.c", "dirlist.c"):
    cc(["-Wno-stringop-truncation"] + (["-Dfopen=fake_fopen"] if f == "logcopy.c" else []) + ["-c", os.path.join(SRC, f), "-o", os.path.join(LW, f[:-2] + ".o")])
cc(["-Wno-stringop-truncation", os.path.join(HERE, "logcopy_test.c"), os.path.join(LW, "logcopy.o"), os.path.join(LW, "dirlist.o"), "-o", os.path.join(LW, "t")])
r = subprocess.run([os.path.join(LW, "t")], capture_output=True, text=True, env=dict(os.environ, LOGCOPY_ROOT=os.path.join(LW, "root")), timeout=60)
lo = r.stdout.split("\n")
if r.returncode not in (0, 1) or not any(ln.startswith("logcopy: ") for ln in lo):
    broken("the logcopy test did not finish (exit %d)" % r.returncode)
for ln in lo:
    if ln.startswith(("PASS ", "FAIL ")):
        lines.append(ln[:5] + "logcopy: " + ln[5:])
        print(lines[-1])

nf = sum(1 for ln in lines if ln.startswith("FAIL"))
print("ps2cap suite: %d checks, %d failed" % (len(lines), nf))
sys.exit(1 if nf else 0)
