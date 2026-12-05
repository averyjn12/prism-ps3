"""Check a PRX against the rules that hold on every real plugin read off the console.

usage: python prxcheck.py module.elf [--own] [--elf linked.elf] [--quiet]
  --own    also apply the rules for modules made by prxgen.py (stricter than the real set)
  --elf    the linked ELF the module was made from: checks that the start and stop exports are
           really module_start and module_stop (the PRX alone cannot tell them apart)
  --quiet  print only FAIL lines and the summary

Every rule prints one line: "PASS <id> ..." or "FAIL <id> ...: <what was found>". Exit 1 on any FAIL.
A file the reader cannot parse prints "FAIL PARSE ...".

WHAT THIS CANNOT SEE (it is a file-format check, nothing more):
  - whether the console's loader accepts the file: the rules are what nine real modules have in common,
    not the loader's own tests, which are not known;
  - a relocation that is MISSING from ordinary code or data (R08 only covers the header tables;
    relink_check.py is the test for that);
  - anything the code does when it runs, including whether module_start returns;
  - signing: sign_roundtrip.py covers the SELF wrapper.
"""
import sys
import prxlib
from prxlib import (Prx, PrxError, NID_MODULE_START, NID_MODULE_STOP, NID_MODULE_INFO,
                    R_ADDR32, R_ADDR16_LO, R_ADDR16_HA, reloc_field)

REAL_RELOC_TYPES = {1, 4, 6, 57}    # 57 (ADDR16_LO_DS) is in VshFpsCounter only
OWN_RELOC_TYPES = {1, 4, 6}
IMPORT_ATTRS = {0x1, 0x9, 0x2001, 0x2009}
IMM16_OPCODES = {14, 15, 24, 25, 12, 13, 7, 8, 10, 11} | set(range(32, 56)) | {58, 62}


class Report:
    def __init__(self, quiet=False, out=sys.stdout):
        self.fails, self.passes, self.quiet, self.out = [], 0, quiet, out

    def check(self, cid, text, ok, found=""):
        if ok:
            self.passes += 1
            if not self.quiet:
                self.out.write("PASS %s %s\n" % (cid, text))
        else:
            self.fails.append(cid)
            self.out.write("FAIL %s %s: %s\n" % (cid, text, found))
        return ok


def zero(d, a, b):
    return all(x == 0 for x in d[a:b])


def elf_bytes_at(e2, addr, n):
    """n bytes at a link address of the ELF prxgen.Elf read."""
    for (t, fl, off, va, pa, fs, ms, al) in e2.ph:
        if t == 1 and va <= addr and addr + n <= va + fs:
            return e2.d[off + addr - va: off + addr - va + n]
    raise PrxError("address %#x is not in the linked ELF's file data" % addr)


def run(data, own=False, quiet=False, out=sys.stdout, elf=None):
    R = Report(quiet, out)
    try:
        p = Prx(data)
    except PrxError as ex:
        out.write("FAIL PARSE the file does not have the structure of a PRX: %s\n" % ex)
        R.fails.append("PARSE")
        return R
    d, e, ph, m = p.d, p.eh, p.ph, p.mi
    p0, p1, p2 = ph

    # ---- ELF header ------------------------------------------------------------------------
    R.check("H01", "ident is ELF64, big-endian, OS/ABI 0x66, rest zero",
            e.ident == bytes.fromhex("7f454c46020201660000000000000000"), e.ident.hex())
    R.check("H02", "e_type is 0xFFA4", e.type == 0xFFA4, "%#x" % e.type)
    R.check("H03", "e_machine is 0x15 (PPC64)", e.machine == 0x15, "%#x" % e.machine)
    R.check("H04", "e_version is 1", e.version == 1, "%d" % e.version)
    R.check("H05", "e_entry is 0", e.entry == 0, "%#x" % e.entry)
    R.check("H06", "e_phoff is 0x40", e.phoff == 0x40, "%#x" % e.phoff)
    R.check("H07", "e_flags is 0x01000000", e.flags == 0x01000000, "%#x" % e.flags)
    R.check("H08", "e_ehsize is 0x40", e.ehsize == 0x40, "%#x" % e.ehsize)
    no_sh = e.shoff == 0 and e.shnum == 0 and e.shentsize == 0 and e.shstrndx == 0
    with_sh = e.shoff != 0 and e.shentsize == 0x40 and e.shnum > 0 and e.shoff + e.shnum * 0x40 <= len(d)
    R.check("H09", "section table: absent (all four fields 0), or complete as in Sony's xai_plugin",
            no_sh or with_sh, "shoff %#x shentsize %#x shnum %d shstrndx %d" % (e.shoff, e.shentsize, e.shnum, e.shstrndx))
    if own:
        R.check("G01", "own module: no section table", no_sh, "shoff %#x shnum %d" % (e.shoff, e.shnum))
        # added after the blind holdout (its one survivor). 8 of the 9 real plugins have it; Sony's xai_plugin does not.
        R.check("G05", "own module: PH1's file offset is 0xF0 + its address, as in webMAN's plugins",
                ph[1].offset == 0xF0 + ph[1].vaddr, "offset %#x, address %#x" % (ph[1].offset, ph[1].vaddr))

    # ---- program headers -------------------------------------------------------------------
    R.check("P01", "PH0 flags are 0x400005", p0.flags == 0x400005, "%#x" % p0.flags)
    R.check("P02", "PH1 flags are 0x600006", p1.flags == 0x600006, "%#x" % p1.flags)
    R.check("P03", "PH2 flags are 0", p2.flags == 0, "%#x" % p2.flags)
    R.check("P04", "PH0 starts at file offset 0xF0, address 0", p0.offset == 0xF0 and p0.vaddr == 0,
            "offset %#x vaddr %#x" % (p0.offset, p0.vaddr))
    R.check("P05", "PH0 filesz equals memsz", p0.filesz == p0.memsz, "%#x / %#x" % (p0.filesz, p0.memsz))
    R.check("P06", "PH0 align is 0x10", p0.align == 0x10, "%#x" % p0.align)
    R.check("P07", "PH1 paddr is 0", p1.paddr == 0, "%#x" % p1.paddr)
    R.check("P08", "PH1 memsz is at least filesz", p1.memsz >= p1.filesz, "%#x / %#x" % (p1.memsz, p1.filesz))
    pow2 = p1.align >= 0x10 and (p1.align & (p1.align - 1)) == 0
    R.check("P09", "PH1 align is a power of two >= 0x10; its address and file offset are multiples of it",
            pow2 and p1.vaddr % p1.align == 0 and p1.offset % p1.align == 0,
            "align %#x vaddr %#x offset %#x" % (p1.align, p1.vaddr, p1.offset))
    end0 = p0.vaddr + p0.memsz
    R.check("P10", "PH1 address starts after PH0 and less than one PH1-align step past its end",
            pow2 and end0 <= p1.vaddr < end0 + max(p1.align, 0x10), "PH0 ends %#x, PH1 at %#x" % (end0, p1.vaddr))
    f0 = p0.offset + p0.filesz
    R.check("P11", "PH1 file data follows PH0's, gap bytes zero",
            f0 <= p1.offset and zero(d, f0, p1.offset), "PH0 data ends %#x, PH1 data at %#x" % (f0, p1.offset))
    R.check("P12", "PH2 vaddr, paddr and memsz are 0", p2.vaddr == 0 and p2.paddr == 0 and p2.memsz == 0,
            "vaddr %#x paddr %#x memsz %#x" % (p2.vaddr, p2.paddr, p2.memsz))
    f1 = p1.offset + p1.filesz
    R.check("P13", "PH2 follows PH1's data at a multiple of 0x10, less than 0x10 past it, gap bytes zero; align 0x10",
            f1 <= p2.offset < f1 + 0x10 and p2.offset % 0x10 == 0 and zero(d, f1, p2.offset) and p2.align == 0x10,
            "PH1 data ends %#x, PH2 at %#x align %#x" % (f1, p2.offset, p2.align))
    R.check("P14", "the file ends with the relocation segment (unless it has a section table)",
            with_sh or p2.offset + p2.filesz == len(d), "segment ends %#x, file is %#x" % (p2.offset + p2.filesz, len(d)))
    R.check("P15", "bytes between the program headers and PH0 are zero", zero(d, 0xE8, p0.offset), d[0xE8:p0.offset].hex())

    # ---- module info -----------------------------------------------------------------------
    R.check("M01", "module attribute is 0", m.attr == 0, "%#x" % m.attr)
    raw = m.name_raw
    nm = raw.split(b"\0")[0]
    R.check("M02", "name: 1-27 printable characters, zero padded to 28 bytes",
            0 < len(nm) < 28 and all(0x20 < c < 0x7F for c in nm) and zero(raw, len(nm), 28), repr(raw))
    R.check("M03", "toc - 0x8000 lies inside PH1's memory", p1.vaddr <= m.toc - 0x8000 <= p1.vaddr + p1.memsz,
            "toc %#x, PH1 %#x..%#x" % (m.toc, p1.vaddr, p1.vaddr + p1.memsz))
    R.check("M04", "export table is inside PH0, a whole number (>= 1) of 0x1C entries",
            p.seg_of_va(m.ent_start, max(m.ent_end - m.ent_start, 1)) == 0 and m.ent_end > m.ent_start
            and (m.ent_end - m.ent_start) % 0x1C == 0, "%#x..%#x" % (m.ent_start, m.ent_end))
    R.check("M05", "import table is inside PH0, a whole number of 0x2C entries",
            (m.stub_end == m.stub_start and p.seg_of_va(m.stub_start, 1) == 0)
            or (p.seg_of_va(m.stub_start, m.stub_end - m.stub_start) == 0 and (m.stub_end - m.stub_start) % 0x2C == 0),
            "%#x..%#x" % (m.stub_start, m.stub_end))
    marks_ok = False
    if p.seg_of_va(m.ent_start - 4, 4) == 0 and p.seg_of_va(m.stub_end, 4) == 0 and p.seg_of_va(m.ent_end, 8) == 0:
        marks_ok = (p.rd32(m.ent_start - 4) == 0 and p.rd32(m.ent_end) == 0 and p.rd32(m.ent_end + 4) == 0
                    and p.rd32(m.stub_end) == 0)
    R.check("M06", "layout: zero word before the exports; exports, 2 zero words, imports, 1 zero word, module info",
            marks_ok and m.stub_start == m.ent_end + 8 and m.va == m.stub_end + 4,
            "ent %#x..%#x stub %#x..%#x module info %#x" % (m.ent_start, m.ent_end, m.stub_start, m.stub_end, m.va))

    # ---- exports ---------------------------------------------------------------------------
    x0 = p.exports[0] if p.exports else None
    R.check("X01", "first export entry: version 0, attr 0x8000, no name, pad/ntls/hash/reserved 0",
            x0 is not None and x0.version == 0 and x0.attr == 0x8000 and x0.name_ptr == 0 and x0.pad == 0
            and x0.ntls == 0 and x0.hashinfo == 0 and x0.hashinfotls == 0 and x0.rsv == 0 and x0.nidaltsets == 0,
            "none" if x0 is None else "version %#x attr %#x name %#x pad %d ntls %d" % (x0.version, x0.attr, x0.name_ptr, x0.pad, x0.ntls))
    syms = x0.syms if x0 else []
    funcs = [s for s in syms if s.kind == "func"]
    nvars = [s for s in syms if s.kind == "var"]
    R.check("X02", "it exports module_start and module_stop as functions, once each",
            [s.nid for s in funcs].count(NID_MODULE_START) == 1 and [s.nid for s in funcs].count(NID_MODULE_STOP) == 1,
            "function nids " + " ".join("%08x" % s.nid for s in funcs))
    mi_vars = [s for s in nvars if s.nid == NID_MODULE_INFO]
    R.check("X03", "it exports module_info as its one variable, pointing at the module info",
            len(nvars) == 1 and len(mi_vars) == 1 and mi_vars[0].addr == m.va,
            "variables " + " ".join("%08x->%#x" % (s.nid, s.addr) for s in nvars) + ", module info at %#x" % m.va)
    bad = [s for s in funcs if not (p.seg_of_va(s.addr, 8) == 1 and s.addr % 4 == 0
                                    and p.seg_of_va(s.opd_func, 4) == 0 and s.opd_func % 4 == 0 and s.opd_toc == m.toc)]
    R.check("X04", "each exported function's descriptor is in PH1 and holds {code address in PH0, the module toc}",
            not bad, "; ".join("nid %08x descriptor %#x {%#x, %#x}" % (s.nid, s.addr, s.opd_func, s.opd_toc) for s in bad))
    R.check("X05", "the export nid and address tables are in PH0",
            x0 is not None and len(syms) > 0 and p.seg_of_va(x0.nid_ptr, 4 * len(syms)) == 0
            and p.seg_of_va(x0.addr_ptr, 4 * len(syms)) == 0,
            "none" if x0 is None else "nids %#x addresses %#x" % (x0.nid_ptr, x0.addr_ptr))
    if own:
        R.check("G02", "own module: exactly one export entry with start, stop, module_info and nothing else",
                len(p.exports) == 1 and len(funcs) == 2 and len(nvars) == 1,
                "%d entries, %d functions, %d variables" % (len(p.exports), len(funcs), len(nvars)))
    if elf is not None:
        # which function is which: only the linked ELF's symbol table knows
        import prxgen
        e2 = prxgen.Elf(elf)
        want = {NID_MODULE_START: e2.sym("module_start")["value"] + 16, NID_MODULE_STOP: e2.sym("module_stop")["value"] + 16}
        got = {s.nid: s.addr for s in funcs}
        code = {n: int.from_bytes(elf_bytes_at(e2, a - 16, 8), "big") for n, a in want.items()}
        bad = [n for n in want if got.get(n) != want[n] or
               (p.seg_of_va(got[n], 8) == 1 and p.rd32(got[n]) != code[n])]
        R.check("G03", "own module: the start and stop exports are the linked ELF's module_start and module_stop",
                not bad, "; ".join("nid %08x -> %#x, ELF says %#x" % (n, got.get(n, 0), want[n]) for n in bad))

    # ---- imports ---------------------------------------------------------------------------
    bad = [s for s in p.imports if not (s.version == 1 and s.pad == 0 and s.rsv == 0 and s.ntls == 0
                                        and s.attr in IMPORT_ATTRS and s.name)]
    R.check("I01", "each import entry: version 1, attr one of 1/9/0x2001/0x2009, a name, pad/reserved/ntls 0",
            not bad, "; ".join("%#x: version %#x attr %#x name %r" % (s.va, s.version, s.attr, s.name) for s in bad))
    bad = [s for s in p.imports if s.nfunc and not (p.seg_of_va(s.fnid_ptr, 4 * s.nfunc) == 0
                                                    and p.seg_of_va(s.fstub_ptr, 4 * s.nfunc) == 1)]
    R.check("I02", "each import's nid table is in PH0 and its slot table in PH1",
            not bad, "; ".join("%r nids %#x slots %#x" % (s.name, s.fnid_ptr, s.fstub_ptr) for s in bad))
    bad = [(s, f) for s in p.imports for f in s.funcs if not (p.seg_of_va(f.slot, 4) == 0 and f.slot % 4 == 0)]
    R.check("I03", "each import slot starts out holding a code address in PH0 (its own call stub)",
            not bad, "; ".join("%r nid %08x slot holds %#x" % (s.name, f.nid, f.slot) for s, f in bad[:4]))
    bad = [s for s in p.imports if s.nvar == 0 and (s.vnid_ptr or s.vstub_ptr or s.tnid_ptr or s.tstub_ptr)]
    R.check("I04", "imports with no variables have zero variable/tls table pointers", not bad,
            "; ".join("%r" % s.name for s in bad))

    # ---- relocations -----------------------------------------------------------------------
    rel = p.relocs
    allowed = OWN_RELOC_TYPES if own else REAL_RELOC_TYPES
    badt = sorted({r.type for r in rel} - allowed)
    R.check("R01", "relocation kinds are among %s" % sorted(allowed), not badt, "also uses %s" % badt)
    bad = [r for r in rel if r.unk != 0]
    R.check("R02", "the unnamed 16-bit field of every relocation is 0", not bad, "#%d has %#x" % (bad[0].index, bad[0].unk) if bad else "")
    bad = [r for r in rel if r.index_addr not in (0, 1) or r.index_value not in (0, 1)]
    R.check("R03", "both segment numbers of every relocation are 0 or 1", not bad,
            "#%d patch-seg %d value-seg %d" % (bad[0].index, bad[0].index_addr, bad[0].index_value) if bad else "")
    good = [r for r in rel if r.index_addr in (0, 1) and r.index_value in (0, 1) and r.type in REAL_RELOC_TYPES]
    width = lambda r: 4 if r.type == R_ADDR32 else 2
    bad = [r for r in good if r.offset + width(r) > ph[r.index_addr].filesz]
    R.check("R04", "every patched field lies inside its segment's file data", not bad,
            "#%d offset %#x in segment %d (filesz %#x)" % (bad[0].index, bad[0].offset, bad[0].index_addr, ph[bad[0].index_addr].filesz) if bad else "")
    bad = [r for r in good if r.ptr > ph[r.index_value].memsz and p.reloc_target_va(r) != m.toc]
    R.check("R05", "every relocation's value points inside its segment's memory (or is the toc)", not bad,
            "#%d ptr %#x in segment %d (memsz %#x)" % (bad[0].index, bad[0].ptr, bad[0].index_value, ph[bad[0].index_value].memsz) if bad else "")
    inside = [r for r in good if r.offset + width(r) <= ph[r.index_addr].filesz]
    bad = []
    for r in inside:
        if r.type == 57:
            continue
        w, field = reloc_field(r.type, p.reloc_target_va(r))
        o = ph[r.index_addr].offset + r.offset
        if int.from_bytes(d[o:o + w], "big") != field:
            bad.append((r, int.from_bytes(d[o:o + w], "big"), field))
    R.check("R06", "the file already holds each relocated field's link-time value", not bad,
            "#%d at segment %d + %#x holds %#x, relocation says %#x (%d fields disagree)" % (
                bad[0][0].index, bad[0][0].index_addr, bad[0][0].offset, bad[0][1], bad[0][2], len(bad)) if bad else "")
    seen, dup = {}, []
    for r in inside:
        for b in range(width(r)):
            k = (r.index_addr, r.offset + b)
            if k in seen:
                dup.append((seen[k], r.index))
            seen[k] = r.index
    R.check("R07", "no two relocations patch the same byte", not dup, "#%d and #%d" % dup[0] if dup else "")
    bad = [r for r in inside if r.type in (R_ADDR16_LO, R_ADDR16_HA, 57) and not (
        r.index_addr == 0 and r.offset % 4 == 2
        and (d[p0.offset + r.offset - 2] >> 2) in IMM16_OPCODES)]
    R.check("R08", "every 16-bit relocation patches the immediate half of an instruction in PH0", not bad,
            "#%d at %#x (type %d, segment %d)" % (bad[0].index, bad[0].offset, bad[0].type, bad[0].index_addr) if bad else "")
    lo = {(r.index_value, r.ptr) for r in good if r.type in (R_ADDR16_LO, 57)}
    ha = {(r.index_value, r.ptr) for r in good if r.type == R_ADDR16_HA}
    bad = [r for r in good if (r.type == R_ADDR16_HA and (r.index_value, r.ptr) not in lo)
           or (r.type in (R_ADDR16_LO, 57) and (r.index_value, r.ptr) not in ha)]
    R.check("R11", "every high-half relocation has a low-half one with the same target, and the reverse", not bad,
            "#%d (kind %d, segment %d + %#x) has no partner (%d such)" % (bad[0].index, bad[0].type, bad[0].index_value, bad[0].ptr, len(bad)) if bad else "")
    addrs = [p.reloc_patch_va(r) for r in good]
    back = sum(1 for i in range(1, len(addrs)) if addrs[i] < addrs[i - 1])
    R.check("R10", "relocations run in rising address order, stepping back at most 3 times (real plugins: 2 or 3)",
            back <= 3, "%d steps back" % back)
    if own:
        R.check("G04", "own module: relocations are in strictly rising address order", back == 0 and len(set(addrs)) == len(addrs),
                "%d steps back, %d repeated addresses" % (back, len(addrs) - len(set(addrs))))
    # pointer fields of the header tables must each carry a 32-bit relocation
    rmap = p.reloc_map()
    need = [("module info toc", m.va + 32), ("module info ent_start", m.va + 36), ("module info ent_end", m.va + 40),
            ("module info stub_start", m.va + 44), ("module info stub_end", m.va + 48)]
    for i, x in enumerate(p.exports):
        if x.name_ptr:
            need.append(("export %d name" % i, x.va + 16))
        need.append(("export %d nid table" % i, x.va + 20))
        need.append(("export %d address table" % i, x.va + 24))
        for s in x.syms:
            need.append(("export %d address of %08x" % (i, s.nid), s.addr_slot_va))
            if s.kind == "func" and p.seg_of_va(s.addr, 8) is not None:
                need.append(("descriptor of %08x: code" % s.nid, s.addr))
                need.append(("descriptor of %08x: toc" % s.nid, s.addr + 4))
    for s in p.imports:
        need.append(("import %r name" % s.name, s.va + 16))
        need.append(("import %r nid table" % s.name, s.va + 20))
        need.append(("import %r slot table" % s.name, s.va + 24))
        if s.vnid_ptr:
            need.append(("import %r variable nid table" % s.name, s.va + 28))
        if s.vstub_ptr:
            need.append(("import %r variable slot table" % s.name, s.va + 32))
        for f in s.funcs:
            need.append(("import %r slot of %08x" % (s.name, f.nid), f.slot_va))
    missing = [n for n, va in need if va not in rmap]
    R.check("R09", "every pointer in the module info, export and import tables has a 32-bit relocation (%d fields)" % len(need),
            not missing, "%d missing, first: %s" % (len(missing), missing[0]) if missing else "")
    R.total_pointer_fields = len(need)
    return R


def main(argv):
    elf = None
    if "--elf" in argv:
        i = argv.index("--elf")
        elf = open(argv[i + 1], "rb").read()
        argv = argv[:i] + argv[i + 2:]
    a = [x for x in argv if not x.startswith("--")]
    if len(a) != 1:
        print(__doc__)
        return 2
    quiet = "--quiet" in argv
    R = run(open(a[0], "rb").read(), own="--own" in argv, quiet=quiet, elf=elf)
    print("%s: %d passed, %d FAILED%s" % (a[0], R.passes, len(R.fails), (" (" + " ".join(R.fails) + ")") if R.fails else ""))
    return 1 if R.fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
