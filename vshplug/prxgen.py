"""prxgen: turn an ELF linked by the open PS3 toolchain into a PRX (the unsigned form of a .sprx).

usage: python prxgen.py in.elf out.prx [--quiet]

Input: what build.sh makes, i.e. `ppu-gcc` (64-bit, the mode every PSL1GHT program uses) objects linked with
`ppu-ld -q -T src/prx.ld` at address 0, relocations kept, with src/prxcrt.S supplying the header tables.

What it does:
  1. copies the two LOAD segments (text at 0, data after it);
  2. turns every run-time relocation ld kept into the 0x18-byte entries of the relocation segment,
     using only the kinds real plugins use:
        R_PPC64_ADDR32               -> kind 1
        R_PPC64_ADDR64, R_PPC64_TOC  -> kind 1 on the LOW word (the high word must be, and stays, zero:
                                        a module lives below 4 GB)
        R_PPC64_ADDR16_LO / _HA      -> kinds 4 / 6
     Relocations that need nothing at run time (branches inside the text segment, table-of-contents offsets
     inside the data segment) are checked for exactly that and dropped;
  3. gives every 24-byte function descriptor the 8-byte { code, toc } form Sony code reads, in its unused
     third quad, with two relocations (as PSL1GHT's sprxlinker does for programs);
  4. writes the ELF64 header, three program headers and the layout real plugins have.

It REFUSES (exit 1, one "REFUSED <reason-id>: ..." line) anything it cannot express that way. It never guesses.

Nothing here knows whether the console's loader accepts the result: prxcheck.py compares the file with real
plugins, relink_check.py proves the relocations against ld, and only a load on the console answers the rest.
"""
import struct, sys

PT_LOAD = 1
SHT_RELA, SHT_NOBITS, SHT_SYMTAB = 4, 8, 2
SHF_ALLOC = 2
SHN_UNDEF, SHN_ABS = 0, 0xFFF1

R_NONE, R_ADDR32, R_ADDR16_LO, R_ADDR16_HA = 0, 1, 4, 6
R_REL24, R_REL14, R_REL14_BRTAKEN, R_REL14_BRNTAKEN = 10, 11, 12, 13
R_ADDR64, R_REL64, R_REL32 = 38, 44, 26
R_TOC16, R_TOC16_LO, R_TOC16_HI, R_TOC16_HA, R_TOC = 47, 48, 49, 50, 51
R_TOC16_DS, R_TOC16_LO_DS = 63, 64
TOC_RELATIVE = {R_TOC16, R_TOC16_LO, R_TOC16_HI, R_TOC16_HA, R_TOC16_DS, R_TOC16_LO_DS}
PC_RELATIVE = {R_REL24, R_REL14, R_REL14_BRTAKEN, R_REL14_BRNTAKEN, R_REL32, R_REL64}

# Output sections a module may contain. Anything else in a LOAD segment is refused by name.
TEXT_SECTIONS = {".text", ".sceStub.text", ".prx.tables", ".rodata"}
DATA_SECTIONS = {".data.sceFStub", ".opd", ".data", ".got", ".bss"}
MUST_BE_EMPTY = {".sfpr", ".glink", ".rela.iplt", ".branch_lt", ".iplt"}

SEG0_FILE_OFFSET = 0xF0
OPD_SIZE = 24


class Refused(Exception):
    def __init__(self, rid, msg):
        Exception.__init__(self, "%s: %s" % (rid, msg))
        self.rid = rid


def refuse(rid, msg):
    raise Refused(rid, msg)


class Elf:
    def __init__(self, d):
        self.d = d
        if d[:4] != b"\x7fELF" or d[4] != 2 or d[5] != 2:
            refuse("IN-ELF", "the input is not an ELF64 big-endian file (a -m32 link is not accepted)")
        (self.e_type, self.e_machine, _, self.e_entry, self.e_phoff, self.e_shoff, _, _,
         self.e_phentsize, self.e_phnum, self.e_shentsize, self.e_shnum, self.e_shstrndx) = \
            struct.unpack_from(">HHIQQQIHHHHHH", d, 16)
        if self.e_machine != 0x15:
            refuse("IN-MACHINE", "the input's machine is %#x, not PowerPC64 (0x15)" % self.e_machine)
        if self.e_type != 2:
            refuse("IN-TYPE", "the input is not a linked executable (e_type %d)" % self.e_type)
        self.ph = [struct.unpack_from(">IIQQQQQQ", d, self.e_phoff + i * self.e_phentsize) for i in range(self.e_phnum)]
        raw = [struct.unpack_from(">IIQQQQIIQQ", d, self.e_shoff + i * self.e_shentsize) for i in range(self.e_shnum)]
        if not raw:
            refuse("IN-SECTIONS", "the input has no section table (it must be linked, not stripped)")
        strtab = raw[self.e_shstrndx]
        self.sh = []
        for i, (name, typ, flags, addr, off, size, link, info, align, entsize) in enumerate(raw):
            end = d.index(b"\0", strtab[4] + name)
            self.sh.append(dict(index=i, name=d[strtab[4] + name:end].decode(), type=typ, flags=flags, addr=addr,
                                off=off, size=size, link=link, info=info, align=align, entsize=entsize))
        self.symtab = next((s for s in self.sh if s["type"] == SHT_SYMTAB), None)
        if self.symtab is None:
            refuse("IN-SYMTAB", "the input has no symbol table")
        self.syms = []
        st = self.sh[self.symtab["link"]]
        for i in range(self.symtab["size"] // 24):
            name, info, other, shndx, value, size = struct.unpack_from(">IBBHQQ", d, self.symtab["off"] + i * 24)
            end = d.index(b"\0", st["off"] + name)
            self.syms.append(dict(name=d[st["off"] + name:end].decode(), info=info, shndx=shndx, value=value, size=size))

    def sym(self, name):
        hit = [s for s in self.syms if s["name"] == name]
        if len(hit) != 1:
            refuse("IN-SYMBOL", "the input must define the symbol %s exactly once (found %d)" % (name, len(hit)))
        return hit[0]

    def relas(self):
        for s in self.sh:
            if s["type"] != SHT_RELA:
                continue
            target = self.sh[s["info"]]
            if not target["flags"] & SHF_ALLOC:
                continue
            for i in range(s["size"] // 24):
                off, info, addend = struct.unpack_from(">QQq", self.d, s["off"] + i * 24)
                yield dict(section=target["name"], offset=off, sym=info >> 32, type=info & 0xFFFFFFFF, addend=addend)


def convert(data, log=None):
    """Return (prx bytes, summary dict). Raises Refused."""
    say = log or (lambda s: None)
    elf = Elf(data)

    # ---- segments --------------------------------------------------------------------------
    loads = [p for p in elf.ph if p[0] == PT_LOAD]
    if len(elf.ph) != 2 or len(loads) != 2:
        refuse("SEG-COUNT", "the input must have exactly two LOAD segments (it has %d headers)" % len(elf.ph))
    (_, f0, off0, va0, _, fsz0, msz0, _), (_, f1, off1, va1, _, fsz1, msz1, _) = loads
    if (f0 & 7) != 5 or (f1 & 7) != 6:
        refuse("SEG-FLAGS", "segment flags must be read+execute then read+write (found %#x, %#x)" % (f0, f1))
    if va0 != 0:
        refuse("SEG-BASE", "the text segment must be linked at address 0 (found %#x)" % va0)
    if fsz0 != msz0:
        refuse("SEG-TEXT-BSS", "the text segment has memory beyond its file data")
    if va1 % 16 or not (msz0 <= va1 < msz0 + 16):
        refuse("SEG-DATA-ADDR", "the data segment must start on the first multiple of 16 after the text "
               "(text ends %#x, data at %#x)" % (msz0, va1))
    segs = [dict(va=va0, filesz=fsz0, memsz=msz0), dict(va=va1, filesz=fsz1, memsz=msz1)]
    img = [bytearray(data[off0:off0 + fsz0]), bytearray(data[off1:off1 + fsz1])]

    def seg_of_addr(a, size=1, mem=True):
        for i, s in enumerate(segs):
            lim = s["memsz"] if mem else s["filesz"]
            if s["va"] <= a and a + size <= s["va"] + lim:
                return i
        return None

    # ---- sections --------------------------------------------------------------------------
    sec_seg = {}
    for s in elf.sh:
        if not s["flags"] & SHF_ALLOC:
            continue
        if s["name"] in MUST_BE_EMPTY:
            if s["size"]:
                refuse("SEC-LINKER-STUB", "the linker put %d bytes in %s; this build has no use for that section "
                       "(a call that needs a linker-made stub?)" % (s["size"], s["name"]))
            continue
        if s["name"] in TEXT_SECTIONS:
            want = 0
        elif s["name"] in DATA_SECTIONS:
            want = 1
        else:
            refuse("SEC-UNKNOWN", "section %s is not one this generator knows how to place" % s["name"])
        if s["size"] == 0:
            sec_seg[s["index"]] = want
            continue
        got = seg_of_addr(s["addr"], s["size"], mem=True)
        if got != want:
            refuse("SEC-SEGMENT", "section %s (%#x, %d bytes) is not inside the %s segment"
                   % (s["name"], s["addr"], s["size"], ("text", "data")[want]))
        if s["type"] != SHT_NOBITS and seg_of_addr(s["addr"], s["size"], mem=False) != want:
            refuse("SEC-FILE", "section %s has contents outside its segment's file data" % s["name"])
        sec_seg[s["index"]] = want

    def rd(a, n):
        i = seg_of_addr(a, n, mem=False)
        if i is None:
            refuse("ADDR-NOFILE", "address %#x (+%d) has no file data" % (a, n))
        o = a - segs[i]["va"]
        return int.from_bytes(img[i][o:o + n], "big")

    def wr(a, n, v):
        i = seg_of_addr(a, n, mem=False)
        o = a - segs[i]["va"]
        img[i][o:o + n] = v.to_bytes(n, "big")

    # The toc the CODE was linked against is ld's own choice (it rounds the start of .got down to a multiple
    # of 256 and adds 0x8000) and ld leaves no symbol for it: read it from the descriptors ld filled in.
    # The link script's __prx_toc, which the module info carries, must be that same value.
    all_relas = list(elf.relas())
    ld_tocs = sorted({rd(r["offset"], 8) for r in all_relas if r["type"] == R_TOC})
    if len(ld_tocs) != 1:
        refuse("TOC-COUNT", "the linker used %d different toc values (%s); exactly one is supported"
               % (len(ld_tocs), ", ".join("%#x" % t for t in ld_tocs)))
    toc = ld_tocs[0]
    if elf.sym("__prx_toc")["value"] != toc:
        refuse("TOC-MISMATCH", "the link script's __prx_toc is %#x but the code was linked against toc %#x"
               % (elf.sym("__prx_toc")["value"], toc))
    if not (segs[1]["va"] <= toc - 0x8000 <= segs[1]["va"] + segs[1]["memsz"]):
        refuse("TOC-RANGE", "toc - 0x8000 (%#x) is not inside the data segment" % (toc - 0x8000))

    # ---- relocations -----------------------------------------------------------------------
    out = {}        # patch address -> (kind, value segment, value)
    counts = {}

    def emit(patch, kind, vseg, value, why):
        width = 4 if kind == R_ADDR32 else 2
        pseg = seg_of_addr(patch, width, mem=False)
        if pseg is None:
            refuse("REL-PATCH-RANGE", "%s: the field at %#x is not inside a segment's file data" % (why, patch))
        for b in range(width):
            for other in out:
                ow = 4 if out[other][0] == R_ADDR32 else 2
                if other <= patch + b < other + ow:
                    refuse("REL-OVERLAP", "%s: the field at %#x overlaps the relocation at %#x" % (why, patch, other))
        if kind == R_ADDR32:
            field = value & 0xFFFFFFFF
        elif kind == R_ADDR16_LO:
            field = value & 0xFFFF
        else:
            field = ((value + 0x8000) >> 16) & 0xFFFF
        if value >> 32:
            refuse("REL-VALUE-64", "%s: the value %#x does not fit 32 bits" % (why, value))
        have = rd(patch, width)
        if have != field:
            refuse("REL-CONTENT", "%s: the linked file holds %#x at %#x but the relocation computes %#x"
                   % (why, have, patch, field))
        out[patch] = (kind, vseg, value)
        counts[why.split(" ")[0]] = counts.get(why.split(" ")[0], 0) + 1

    def value_seg(r, value):
        """Segment a relocation's value belongs to, from the symbol's SECTION (an address alone can be ambiguous
        at a segment edge, and the toc lies past the end of the data)."""
        s = elf.syms[r["sym"]]
        if s["shndx"] in (SHN_UNDEF, SHN_ABS) or s["shndx"] >= len(elf.sh):
            refuse("REL-SYM-NOSECTION", "relocation at %#x refers to %r, which is undefined or absolute: its value "
                   "cannot be tied to a segment" % (r["offset"], s["name"]))
        if s["shndx"] not in sec_seg:
            refuse("REL-SYM-SECTION", "relocation at %#x refers to a symbol in section %s, which is not loaded"
                   % (r["offset"], elf.sh[s["shndx"]]["name"]))
        vs = sec_seg[s["shndx"]]
        by_addr = seg_of_addr(value, 1, mem=True)
        if by_addr is not None and by_addr != vs:
            refuse("REL-SEG-AMBIGUOUS", "relocation at %#x: value %#x lies in segment %d but its symbol %r is in "
                   "segment %d" % (r["offset"], value, by_addr, s["name"], vs))
        return vs

    dropped = {"branch": 0, "toc-offset": 0}
    for r in all_relas:
        t, P = r["type"], r["offset"]
        if t == R_NONE:
            continue
        if t == R_TOC:
            emit(P + 4, R_ADDR32, 1, toc, "R_PPC64_TOC at %#x" % P)
            continue
        value = elf.syms[r["sym"]]["value"] + r["addend"]
        if t == R_ADDR32:
            emit(P, R_ADDR32, value_seg(r, value), value, "R_PPC64_ADDR32 at %#x" % P)
        elif t == R_ADDR64:
            if rd(P, 4) != 0:
                refuse("REL-HIGH-WORD", "R_PPC64_ADDR64 at %#x: the high word is not zero" % P)
            emit(P + 4, R_ADDR32, value_seg(r, value), value, "R_PPC64_ADDR64 at %#x" % P)
        elif t in (R_ADDR16_LO, R_ADDR16_HA):
            emit(P, t, value_seg(r, value), value, "R_PPC64_ADDR16_%s at %#x" % ("LO" if t == R_ADDR16_LO else "HA", P))
        elif t in PC_RELATIVE:
            # needs nothing at run time ONLY if both ends move together: check the encoded branch itself
            if t in (R_REL24, R_REL14, R_REL14_BRTAKEN, R_REL14_BRNTAKEN):
                ins = rd(P & ~3, 4)
                if t == R_REL24:
                    disp = ins & 0x03FFFFFC
                    disp -= (disp & 0x02000000) << 1
                else:
                    disp = ins & 0xFFFC
                    disp -= (disp & 0x8000) << 1
                target, src = (P & ~3) + disp, P & ~3
            else:
                n = 4 if t == R_REL32 else 8
                disp = rd(P, n)
                disp -= (disp >> (8 * n - 1)) << (8 * n)
                target, src = P + disp, P
            if seg_of_addr(src) is None or seg_of_addr(src) != seg_of_addr(target):
                refuse("REL-PCREL-CROSS", "pc-relative relocation (type %d) at %#x reaches %#x in another segment; "
                       "the two segments are placed separately at load time" % (t, P, target))
            dropped["branch"] += 1
        elif t in TOC_RELATIVE:
            # r2-relative: fine when the target is in the data segment, which moves with the toc
            if seg_of_addr(value, 1, mem=True) != 1 and value != toc:
                refuse("REL-TOCREL-TEXT", "toc-relative relocation (type %d) at %#x reaches %#x, outside the data segment"
                       % (t, P, value))
            dropped["toc-offset"] += 1
        else:
            refuse("REL-KIND", "relocation type %d at %#x (section %s) is not one this generator can express with the "
                   "kinds real plugins use" % (t, P, r["section"]))

    # ---- function descriptors --------------------------------------------------------------
    nopd = 0
    opd = next((s for s in elf.sh if s["name"] == ".opd" and s["size"]), None)
    if opd is not None:
        if opd["size"] % OPD_SIZE:
            refuse("OPD-SIZE", ".opd is %d bytes, not a multiple of 24" % opd["size"])
        for a in range(opd["addr"], opd["addr"] + opd["size"], OPD_SIZE):
            code, dtoc, third = rd(a, 8), rd(a + 8, 8), rd(a + 16, 8)
            if third != 0:
                refuse("OPD-THIRD", "descriptor at %#x: the third quad is not zero" % a)
            if dtoc != toc:
                refuse("OPD-TOC", "descriptor at %#x has toc %#x, not __prx_toc" % (a, dtoc))
            if seg_of_addr(code, 4, mem=False) != 0 or code % 4:
                refuse("OPD-CODE", "descriptor at %#x points at %#x, which is not code in the text segment" % (a, code))
            if (a + 4) not in out or (a + 12) not in out:
                refuse("OPD-NORELOC", "descriptor at %#x has no relocation on its code or toc quad" % a)
            wr(a + 16, 4, code)
            wr(a + 20, 4, dtoc)
            emit(a + 16, R_ADDR32, 0, code, "descriptor32 code at %#x" % a)
            emit(a + 20, R_ADDR32, 1, dtoc, "descriptor32 toc at %#x" % a)
            nopd += 1

    # ---- module info -----------------------------------------------------------------------
    mi = elf.sym("__prx_module_info")["value"]
    if seg_of_addr(mi, 0x34, mem=False) != 0:
        refuse("MI-RANGE", "__prx_module_info (%#x) is not inside the text segment" % mi)
    if rd(mi + 32, 4) != toc:
        refuse("MI-TOC", "the module info's toc field is %#x, not __prx_toc (%#x)" % (rd(mi + 32, 4), toc))
    for want in ("module_start", "module_stop"):
        s = elf.sym(want)
        if opd is None or not (opd["addr"] <= s["value"] < opd["addr"] + opd["size"]) or (s["value"] - opd["addr"]) % OPD_SIZE:
            refuse("MI-ENTRY", "%s is not a function with a descriptor in .opd" % want)

    # ---- write -----------------------------------------------------------------------------
    rel = bytearray()
    for patch in sorted(out):
        kind, vseg, value = out[patch]
        pseg = seg_of_addr(patch, 1, mem=False)
        if value < segs[vseg]["va"] or patch < segs[pseg]["va"]:
            refuse("REL-BELOW-SEGMENT", "relocation at %#x: value %#x or field lies below the start of the segment it is tied to"
                   % (patch, value))
        rel += struct.pack(">QHBBIQ", patch - segs[pseg]["va"], 0, vseg, pseg, kind, value - segs[vseg]["va"])

    off1_out = SEG0_FILE_OFFSET + segs[1]["va"]
    off2_out = (off1_out + len(img[1]) + 15) & ~15
    eh = bytes.fromhex("7f454c46020201660000000000000000") + struct.pack(
        ">HHIQQQIHHHHHH", 0xFFA4, 0x15, 1, 0, 0x40, 0, 0x01000000, 0x40, 0x38, 3, 0, 0, 0)
    ph = struct.pack(">IIQQQQQQ", PT_LOAD, 0x400005, SEG0_FILE_OFFSET, 0, SEG0_FILE_OFFSET + mi, len(img[0]), len(img[0]), 0x10)
    ph += struct.pack(">IIQQQQQQ", PT_LOAD, 0x600006, off1_out, segs[1]["va"], 0, len(img[1]), segs[1]["memsz"], 0x10)
    ph += struct.pack(">IIQQQQQQ", 0x700000A4, 0, off2_out, 0, 0, len(rel), 0, 0x10)
    f = bytearray(eh + ph)
    f += bytes(SEG0_FILE_OFFSET - len(f))
    f += img[0]
    f += bytes(off1_out - len(f))
    f += img[1]
    f += bytes(off2_out - len(f))
    f += rel
    summary = dict(text=len(img[0]), data=len(img[1]), bss=segs[1]["memsz"] - len(img[1]), relocs=len(out),
                   by_source=counts, dropped=dropped, descriptors=nopd, toc=toc, module_info=mi, size=len(f))
    say("text %#x bytes, data %#x bytes (+%#x zeroed), toc %#x, module info at %#x" % (
        summary["text"], summary["data"], summary["bss"], toc, mi))
    say("%d relocations written: %s" % (len(out), ", ".join("%s x%d" % kv for kv in sorted(counts.items()))))
    say("needing nothing at run time: %d branches inside the text, %d toc offsets inside the data"
        % (dropped["branch"], dropped["toc-offset"]))
    say("%d function descriptors given their 8-byte form" % nopd)
    return bytes(f), summary


def main(argv):
    a = [x for x in argv if not x.startswith("--")]
    if len(a) != 2:
        print(__doc__)
        return 2
    quiet = "--quiet" in argv
    try:
        prx, _ = convert(open(a[0], "rb").read(), log=None if quiet else print)
    except Refused as ex:
        print("REFUSED %s" % ex)
        return 1
    open(a[1], "wb").write(prx)
    if not quiet:
        print("wrote %s (%d bytes)" % (a[1], len(prx)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
