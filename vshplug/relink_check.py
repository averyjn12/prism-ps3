"""Prove a PRX's relocation table against the linker itself.

usage: python relink_check.py module.prx alt1.elf [alt2.elf ...] [--quiet]

build.sh links the SAME objects again at other addresses (alt1.elf, alt2.elf: text and data each moved by
its own amount). Those files were relocated by ld, a tool that is not ours. This check loads the PRX at
those same two addresses with the stand-in loader (prxlib.load) and requires the result to be byte for
byte what ld produced. A relocation that is missing, extra, of the wrong kind, on the wrong field or
pointed at the wrong segment makes the two differ.

The one place they may differ is the third quad of each function descriptor: ld leaves it zero, prxgen
writes the 8-byte { code, toc } form there. Those are checked against ld's own descriptor instead.

Lines: "PASS <id> ..." / "FAIL <id> ...: <found>". Exit 1 on any FAIL.

WHAT THIS CANNOT SEE:
  - whether the console's loader applies relocations the way prxlib.load does. That rule is taken from
    RPCS3's source and agrees with the link-time contents of nine real plugins (prxcheck R06), nothing more;
  - a fault that only shows at an address not tried here (the alternatives are below 2 GB, text and data
    both moved by multiples of 0x10000);
  - anything outside the two segments' bytes: headers and tables are prxcheck's job.
"""
import struct, sys
import prxlib


class Out:
    def __init__(self, quiet):
        self.fails, self.passes, self.quiet = [], 0, quiet

    def check(self, cid, text, ok, found=""):
        if ok:
            self.passes += 1
            if not self.quiet:
                print("PASS %s %s" % (cid, text))
        else:
            self.fails.append(cid)
            print("FAIL %s %s: %s" % (cid, text, found))
        return ok


def read_alt(path):
    d = open(path, "rb").read()
    assert d[:6] == b"\x7fELF\x02\x02", "%s is not an ELF64 big-endian file" % path
    phoff, shoff = struct.unpack_from(">QQ", d, 32)
    phes, phn, shes, shn, shx = struct.unpack_from(">HHHHH", d, 54)
    segs = []
    for i in range(phn):
        t, fl, off, va, pa, fs, ms, al = struct.unpack_from(">IIQQQQQQ", d, phoff + i * phes)
        if t == 1:
            segs.append((va, d[off:off + fs] + bytes(ms - fs)))
    sh = [struct.unpack_from(">IIQQQQIIQQ", d, shoff + i * shes) for i in range(shn)]
    names = sh[shx]
    opd = None
    for s in sh:
        end = d.index(b"\0", names[4] + s[0])
        if d[names[4] + s[0]:end] == b".opd":
            opd = (s[3], s[5])
    return segs, opd


def first_diff(a, b):
    for i in range(min(len(a), len(b))):
        if a[i] != b[i]:
            return i
    return min(len(a), len(b))


def run(prx_path, alts, quiet=False):
    R = Out(quiet)
    try:
        p = prxlib.Prx(prx_path if isinstance(prx_path, (bytes, bytearray)) else open(prx_path, "rb").read())
    except prxlib.PrxError as ex:
        print("FAIL PARSE the file does not have the structure of a PRX: %s" % ex)
        R.fails.append("PARSE")
        return R
    for n, alt in enumerate(alts, 1):
        tag = "L%d" % n
        segs, opd = read_alt(alt)
        if not R.check(tag + "0", "%s has two segments of the PRX's sizes" % alt,
                       len(segs) == 2 and len(segs[0][1]) == p.ph[0].memsz and len(segs[1][1]) == p.ph[1].memsz,
                       "ld: %s; PRX: %#x, %#x" % (", ".join("%#x" % len(s[1]) for s in segs), p.ph[0].memsz, p.ph[1].memsz)):
            continue
        (b0, ref0), (b1, ref1) = segs
        d0, d1 = b0 - p.ph[0].vaddr, b1 - p.ph[1].vaddr
        if not R.check(tag + "5", "%s really is moved: text by %#x, data by %#x, two different non-zero amounts" % (alt, d0, d1),
                       d0 != 0 and d1 != 0 and d0 != d1, "text moved by %#x, data by %#x" % (d0, d1)):
            continue
        try:
            got0, got1 = prxlib.load(p, b0, b1)
        except prxlib.PrxError as ex:
            R.check(tag + "1", "the stand-in loader can apply every relocation", False, str(ex))
            continue
        R.check(tag + "1", "the stand-in loader can apply every relocation (text at %#x, data at %#x)" % (b0, b1), True)
        i = first_diff(got0, ref0)
        R.check(tag + "2", "text segment loaded at %#x is byte-identical to ld's" % b0, got0 == ref0,
                "first difference at text+%#x: loaded %s, ld %s" % (i, got0[i:i + 8].hex(), ref0[i:i + 8].hex()))
        # descriptors: mask the third quad, check it separately
        g1, r1 = bytearray(got1), bytearray(ref1)
        bad = []
        ndesc = 0
        if opd:
            o0, size = opd[0] - b1, opd[1]
            for o in range(o0, o0 + size, 24):
                ndesc += 1
                want = r1[o + 4:o + 8] + r1[o + 12:o + 16]
                if bytes(r1[o + 16:o + 24]) != bytes(8) or bytes(g1[o + 16:o + 24]) != bytes(want) \
                        or bytes(r1[o:o + 4]) != bytes(4) or bytes(r1[o + 8:o + 12]) != bytes(4):
                    bad.append((o, bytes(g1[o + 16:o + 24]).hex(), bytes(want).hex()))
                g1[o + 16:o + 24] = bytes(8)
        i = first_diff(g1, r1)
        R.check(tag + "3", "data segment loaded at %#x is byte-identical to ld's (descriptor third quads aside)" % b1,
                g1 == r1, "first difference at data+%#x: loaded %s, ld %s" % (i, bytes(g1[i:i + 8]).hex(), bytes(r1[i:i + 8]).hex()))
        R.check(tag + "4", "each of the %d descriptors' 8-byte form equals { code, toc } of ld's descriptor" % ndesc,
                ndesc > 0 and not bad, "none found" if not ndesc else "data+%#x holds %s, ld's descriptor gives %s" % bad[0] if bad else "")
    return R


def main(argv):
    a = [x for x in argv if not x.startswith("--")]
    if len(a) < 2:
        print(__doc__)
        return 2
    R = run(a[0], a[1:], quiet="--quiet" in argv)
    print("%s vs %d relinks: %d passed, %d FAILED%s" % (a[0], len(a) - 1, R.passes, len(R.fails),
                                                        (" (" + " ".join(R.fails) + ")") if R.fails else ""))
    return 1 if R.fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
