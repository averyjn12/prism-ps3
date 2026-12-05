"""Check a module's import call stubs against the two forms real plugins use.

usage: python stubcheck.py module.prx [--own --elf linked.elf --spec module.imports] [--quiet]

Rules (each holds on all 482 import stubs of the nine real plugins read off the console):
  T01  every stub is, word for word with its two address halves blanked, one of the two real forms:
         form A (8 words, webMAN's plugins and Sony's xai_plugin): leaves the toc for the CALLER to restore;
         form B (14 words, Sony's ap_plugin and idle_plugin, webMAN's VshFpsCounter): restores it itself.
  T02  the stub's two address halves carry relocation kinds 6 and 4, both aimed at the stub's OWN slot.
  T03  every call of a form-A stub is followed by "ld r2,40(r1)" (the caller's toc restore).
With --own (modules made here):
  T04  every stub is form B. Our compiler's call sites are "bl stub; nop": they do NOT restore the toc,
       so a form-A stub would return into our code with VSH's toc in r2.
  T05  (--elf, --spec) library by library, in order: the name, attribute, ids and slots are exactly the
       .imports file's, each id is the hash of its function's name, and each slot starts at that
       function's stub in the linked ELF.
  T06  the module has at least one import (otherwise this check proves nothing).

Lines: "PASS <id> ..." / "FAIL <id> ...: <found>". Exit 1 on any FAIL.

WHAT THIS CANNOT SEE: that an id belongs to the function we think it does on THIS firmware (it is the hash
of the name, and the same ids sit in real plugins' tables, but nothing here calls the real function), or
that the arguments we pass are the ones it expects. emu_run.py runs the stubs against stand-ins; only the
console runs them against VSH.
"""
import struct, sys
import prxlib

FORM_A = (0x39800000, 0x658C0000, 0x818C0000, 0xF8410028, 0x800C0000, 0x804C0004, 0x7C0903A6, 0x4E800420)
FORM_B = (0x39800000, 0x658C0000, 0x818C0000, 0xF8410028, 0x7C0802A6, 0xF8010020, 0x800C0000, 0x804C0004,
          0x7C0903A6, 0x4E800421, 0xE8010020, 0x7C0803A6, 0xE8410028, 0x4E800020)
LD_R2_40_R1 = 0xE8410028


def blank(words):
    w = list(words)
    w[1] &= 0xFFFF0000      # oris r12,r12,<high half>
    w[2] &= 0xFFFF0000      # lwz r12,<low half>(r12)
    return tuple(w)


def run(data, own=False, elf=None, spec=None, quiet=False):
    fails, passes = [], [0]

    def check(cid, text, ok, found=""):
        if ok:
            passes[0] += 1
            if not quiet:
                print("PASS %s %s" % (cid, text))
        else:
            fails.append(cid)
            print("FAIL %s %s: %s" % (cid, text, found))
        return ok

    try:
        p = prxlib.Prx(data)
    except prxlib.PrxError as ex:
        print("FAIL PARSE the file does not have the structure of a PRX: %s" % ex)
        return ["PARSE"], 0
    t = p.ph[0]
    words = struct.unpack(">%dI" % (t.filesz // 4), p.d[t.offset:t.offset + t.filesz // 4 * 4])
    rel = {}
    for r in p.relocs:
        if r.index_addr == 0:
            rel[r.offset] = r
    stubs, bad_form, bad_rel = [], [], []
    for s in p.imports:
        for f in s.funcs:
            a = f.slot
            if a % 4 or p.seg_of_va(a, 32) != 0:
                bad_form.append("%s %08x: slot holds %#x, not a code address" % (s.name, f.nid, a))
                continue
            form = None
            for nm, ref in (("B", FORM_B), ("A", FORM_A)):
                if p.seg_of_va(a, 4 * len(ref)) == 0 and blank(words[a // 4:a // 4 + len(ref)]) == ref:
                    form = nm
                    break
            if form is None:
                bad_form.append("%s %08x: stub at %#x is neither form (%s)" % (
                    s.name, f.nid, a, " ".join("%08x" % w for w in words[a // 4:a // 4 + 4]) + " ..."))
                continue
            stubs.append((s, f, a, form))
            hi, lo = rel.get(a + 6), rel.get(a + 10)
            slot_ptr = f.slot_va - p.ph[1].vaddr
            if not (hi and lo and hi.type == 6 and lo.type == 4 and hi.index_value == 1 and lo.index_value == 1
                    and hi.ptr == slot_ptr and lo.ptr == slot_ptr):
                bad_rel.append("%s %08x: stub at %#x" % (s.name, f.nid, a))
    n = sum(len(s.funcs) for s in p.imports)
    check("T01", "each of the %d import stubs is one of the two real forms" % n, not bad_form, "; ".join(bad_form[:3]))
    check("T02", "each stub's address halves carry relocation kinds 6 and 4 aimed at its own slot", not bad_rel,
          "; ".join(bad_rel[:3]))
    calls = {}
    for i, w in enumerate(words):
        if w >> 26 == 18 and w & 3 == 1:
            d = w & 0x03FFFFFC
            d -= (d & 0x02000000) << 1
            calls.setdefault(i * 4 + d, []).append(i * 4)
    bad = [(a, c) for s, f, a, form in stubs if form == "A" for c in calls.get(a, []) if words[c // 4 + 1] != LD_R2_40_R1]
    na = sum(len(calls.get(a, [])) for s, f, a, form in stubs if form == "A")
    check("T03", "each of the %d calls of a form-A stub is followed by ld r2,40(r1)" % na, not bad,
          "call at %#x of the stub at %#x" % (bad[0][1], bad[0][0]) if bad else "")
    if own:
        badb = [(s.name, f.nid) for s, f, a, form in stubs if form != "B"]
        check("T04", "own module: every stub is form B (it restores the toc itself; our call sites do not)",
              not badb and not bad_form, "; ".join("%s %08x" % x for x in badb[:3]) or "see T01")
        check("T06", "own module: it has at least one import", n > 0, "none")
        if elf is not None and spec is not None:
            import prxgen, stubgen
            e2 = prxgen.Elf(elf)
            want = stubgen.parse_spec(spec)
            prob = []
            if [s.name for s in p.imports] != [w[0] for w in want]:
                prob.append("libraries are %s, the list says %s" % ([s.name for s in p.imports], [w[0] for w in want]))
            else:
                for s, (lib, attr, funcs) in zip(p.imports, want):
                    if s.attr != attr:
                        prob.append("%s attribute %#x, list says %#x" % (lib, s.attr, attr))
                    if len(s.funcs) != len(funcs):
                        prob.append("%s has %d functions, list says %d" % (lib, len(s.funcs), len(funcs)))
                        continue
                    for f, (fname, nid) in zip(s.funcs, funcs):
                        code = e2.sym("." + fname)["value"]
                        if f.nid != nid:
                            prob.append("%s.%s id %08x, expected %08x" % (lib, fname, f.nid, nid))
                        if f.slot != code:
                            prob.append("%s.%s slot starts at %#x, its stub is at %#x" % (lib, fname, f.slot, code))
            check("T05", "own module: libraries, attributes, ids and slots are exactly the .imports list, in order",
                  not prob, "; ".join(prob[:3]))
    return fails, passes[0]


def main(argv):
    elf = spec = None
    argv = list(argv)
    for opt in ("--elf", "--spec"):
        if opt in argv:
            i = argv.index(opt)
            val = argv[i + 1]
            del argv[i:i + 2]
            if opt == "--elf":
                elf = open(val, "rb").read()
            else:
                spec = open(val, encoding="utf-8").read()
    a = [x for x in argv if not x.startswith("--")]
    if len(a) != 1:
        print(__doc__)
        return 2
    fails, passes = run(open(a[0], "rb").read(), own="--own" in argv, elf=elf, spec=spec, quiet="--quiet" in argv)
    print("%s: %d passed, %d FAILED%s" % (a[0], passes, len(fails), (" (" + " ".join(fails) + ")") if fails else ""))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
