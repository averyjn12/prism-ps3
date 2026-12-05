"""Reader for PS3 PRX modules (ET_SCE_PPURELEXEC, the decrypted form of a .sprx).

Layout facts come from nine modules read off Bananafuzzbuddy's console (six webMAN plugins, three of Sony's
vsh/module plugins) and psdevwiki's PRX page. Nothing here comes from Sony's SDK.

parse(data) never guesses: anything that does not fit raises PrxError naming the field.
"""
import struct

ET_SCE_PPURELEXEC = 0xFFA4
PT_LOAD = 1
PT_SCE_PPURELA = 0x700000A4
NID_MODULE_START = 0xBC9A0086
NID_MODULE_STOP = 0xAB779874
NID_MODULE_INFO = 0xD7F43016
NID_MODULE_PROLOGUE = 0x3AB9A95E   # seen as a third function export in wm_proxy and xai_plugin
KNOWN_NIDS = {
    NID_MODULE_START: "module_start",
    NID_MODULE_STOP: "module_stop",
    NID_MODULE_INFO: "module_info",
    NID_MODULE_PROLOGUE: "(0x3AB9A95E)",
}
MODINFO_SIZE = 0x34
ENT_SIZE = 0x1C
STUB_SIZE = 0x2C
RELOC_SIZE = 0x18
R_ADDR32, R_ADDR16_LO, R_ADDR16_HA = 1, 4, 6


class PrxError(Exception):
    pass


class Obj(dict):
    __getattr__ = dict.__getitem__
    __setattr__ = dict.__setitem__


def _need(cond, msg):
    if not cond:
        raise PrxError(msg)


def u16(d, o): return struct.unpack_from(">H", d, o)[0]
def u32(d, o): return struct.unpack_from(">I", d, o)[0]
def u64(d, o): return struct.unpack_from(">Q", d, o)[0]


class Prx:
    """Parsed module. Addresses called 'va' are link-time virtual addresses (segment 0 starts at 0)."""

    def __init__(self, data):
        self.d = bytes(data)
        self._parse()

    # ---- address helpers -------------------------------------------------------------------
    def seg_of_va(self, va, size=1, mem=False):
        """Index (0/1) of the LOAD segment holding [va, va+size), else None. mem=True allows bss."""
        for i in (0, 1):
            p = self.ph[i]
            lim = p.memsz if mem else p.filesz
            if p.vaddr <= va and va + size <= p.vaddr + lim:
                return i
        return None

    def off(self, va, size=1):
        i = self.seg_of_va(va, size)
        _need(i is not None, "address %#x (+%d) is not inside a segment's file data" % (va, size))
        return self.ph[i].offset + (va - self.ph[i].vaddr)

    def rd32(self, va): return u32(self.d, self.off(va, 4))

    def cstr(self, va, limit=64):
        o = self.off(va)
        end = self.d.find(b"\0", o, o + limit)
        _need(end >= 0, "string at %#x is not terminated within %d bytes" % (va, limit))
        return self.d[o:end].decode("latin-1")

    # ---- parsing ---------------------------------------------------------------------------
    def _parse(self):
        d = self.d
        _need(len(d) >= 0x40, "file shorter than an ELF64 header")
        e = Obj()
        e.ident = d[:16]
        (e.type, e.machine, e.version, e.entry, e.phoff, e.shoff, e.flags, e.ehsize,
         e.phentsize, e.phnum, e.shentsize, e.shnum, e.shstrndx) = struct.unpack_from(">HHIQQQIHHHHHH", d, 16)
        self.eh = e
        _need(d[:4] == b"\x7fELF", "not an ELF")
        _need(d[4] == 2 and d[5] == 2, "not ELF64 big-endian")
        _need(e.phentsize == 0x38, "e_phentsize is %#x, not 0x38" % e.phentsize)
        _need(e.phnum == 3, "e_phnum is %d, not 3" % e.phnum)
        _need(e.phoff + 3 * 0x38 <= len(d), "program headers run past the end of the file")
        self.ph = []
        for i in range(3):
            p = Obj()
            (p.type, p.flags, p.offset, p.vaddr, p.paddr, p.filesz, p.memsz, p.align) = \
                struct.unpack_from(">IIQQQQQQ", d, e.phoff + i * 0x38)
            _need(p.offset + p.filesz <= len(d), "segment %d runs past the end of the file" % i)
            self.ph.append(p)
        _need(self.ph[0].type == PT_LOAD and self.ph[1].type == PT_LOAD,
              "the first two program headers are not both LOAD")
        _need(self.ph[2].type == PT_SCE_PPURELA, "the third program header is not the relocation segment")

        # module info: p_paddr of segment 0 is its FILE offset
        p0 = self.ph[0]
        mo = p0.paddr
        _need(p0.offset <= mo and mo + MODINFO_SIZE <= p0.offset + p0.filesz,
              "segment 0 p_paddr (%#x) does not point at a module info inside segment 0" % mo)
        m = Obj()
        m.file_off = mo
        m.va = mo - p0.offset + p0.vaddr
        m.attr = u16(d, mo)
        m.ver = (d[mo + 2], d[mo + 3])
        m.name_raw = d[mo + 4:mo + 32]
        m.name = m.name_raw.split(b"\0")[0].decode("latin-1")
        m.toc, m.ent_start, m.ent_end, m.stub_start, m.stub_end = struct.unpack_from(">5I", d, mo + 32)
        self.mi = m

        self.exports = self._parse_exports()
        self.imports = self._parse_imports()
        self.relocs = self._parse_relocs()

    def _parse_exports(self):
        m, out = self.mi, []
        _need(m.ent_start <= m.ent_end, "export table end is before its start")
        va = m.ent_start
        while va < m.ent_end:
            o = self.off(va, ENT_SIZE)
            x = Obj()
            x.va = va
            x.size, x.pad = self.d[o], self.d[o + 1]
            x.version, x.attr, x.nfunc, x.nvar, x.ntls = struct.unpack_from(">5H", self.d, o + 2)
            x.hashinfo, x.hashinfotls, x.rsv, x.nidaltsets = self.d[o + 12], self.d[o + 13], self.d[o + 14], self.d[o + 15]
            x.name_ptr, x.nid_ptr, x.addr_ptr = struct.unpack_from(">3I", self.d, o + 16)
            _need(x.size == ENT_SIZE, "export entry at %#x has size %#x, not 0x1c" % (va, x.size))
            _need(va + x.size <= m.ent_end, "export entry at %#x runs past the table end" % va)
            x.name = self.cstr(x.name_ptr) if x.name_ptr else None
            n = x.nfunc + x.nvar + x.ntls
            x.syms = []
            for i in range(n):
                it = Obj()
                it.nid = self.rd32(x.nid_ptr + 4 * i)
                it.addr = self.rd32(x.addr_ptr + 4 * i)
                it.addr_slot_va = x.addr_ptr + 4 * i
                it.kind = "func" if i < x.nfunc else ("var" if i < x.nfunc + x.nvar else "tls")
                if it.kind == "func":
                    it.opd_func = self.rd32(it.addr)
                    it.opd_toc = self.rd32(it.addr + 4)
                x.syms.append(it)
            out.append(x)
            va += x.size
        return out

    def _parse_imports(self):
        m, out = self.mi, []
        _need(m.stub_start <= m.stub_end, "import table end is before its start")
        va = m.stub_start
        while va < m.stub_end:
            o = self.off(va, STUB_SIZE)
            s = Obj()
            s.va = va
            s.size, s.pad = self.d[o], self.d[o + 1]
            s.version, s.attr, s.nfunc, s.nvar, s.ntls = struct.unpack_from(">5H", self.d, o + 2)
            s.rsv = u32(self.d, o + 12)
            (s.name_ptr, s.fnid_ptr, s.fstub_ptr, s.vnid_ptr, s.vstub_ptr, s.tnid_ptr, s.tstub_ptr) = \
                struct.unpack_from(">7I", self.d, o + 16)
            _need(s.size == STUB_SIZE, "import entry at %#x has size %#x, not 0x2c" % (va, s.size))
            _need(va + s.size <= m.stub_end, "import entry at %#x runs past the table end" % va)
            s.name = self.cstr(s.name_ptr) if s.name_ptr else None
            s.funcs = []
            for i in range(s.nfunc):
                f = Obj()
                f.nid = self.rd32(s.fnid_ptr + 4 * i)
                f.slot_va = s.fstub_ptr + 4 * i
                f.slot = self.rd32(f.slot_va)
                s.funcs.append(f)
            out.append(s)
            va += s.size
        return out

    def _parse_relocs(self):
        p = self.ph[2]
        _need(p.filesz % RELOC_SIZE == 0, "relocation segment size %#x is not a multiple of 0x18" % p.filesz)
        out = []
        for i in range(p.filesz // RELOC_SIZE):
            o = p.offset + i * RELOC_SIZE
            r = Obj()
            r.index = i
            r.offset = u64(self.d, o)
            r.unk = u16(self.d, o + 8)
            r.index_value = self.d[o + 10]
            r.index_addr = self.d[o + 11]
            r.type = u32(self.d, o + 12)
            r.ptr = u64(self.d, o + 16)
            out.append(r)
        return out

    # ---- relocation helpers ----------------------------------------------------------------
    def reloc_patch_va(self, r):
        return self.ph[r.index_addr].vaddr + r.offset

    def reloc_target_va(self, r):
        return self.ph[r.index_value].vaddr + r.ptr

    def reloc_map(self):
        """{patch va: reloc} for type-1 relocations."""
        return {self.reloc_patch_va(r): r for r in self.relocs
                if r.type == R_ADDR32 and r.index_addr in (0, 1)}


def reloc_field(rtype, value):
    """The bits a relocation of this type writes for a 64-bit value: (width in bytes, field)."""
    if rtype == R_ADDR32:
        return 4, value & 0xFFFFFFFF
    if rtype == R_ADDR16_LO:
        return 2, value & 0xFFFF
    if rtype == R_ADDR16_HA:
        return 2, ((value + 0x8000) >> 16) & 0xFFFF
    raise PrxError("relocation type %d is not one a real plugin uses" % rtype)


def load(prx, base0, base1):
    """Loader stand-in: copy both segments and apply every relocation for the given segment bases.
    Semantics as in RPCS3's PPUModule.cpp (patch = segs[index_addr] + offset, value = segs[index_value] + ptr);
    it models nothing else of the console's loader. Returns (seg0 bytes, seg1 bytes incl. bss)."""
    bases = (base0, base1)
    segs = []
    for i in (0, 1):
        p = prx.ph[i]
        if p.memsz < p.filesz:
            raise PrxError("segment %d has less memory (%#x) than file data (%#x)" % (i, p.memsz, p.filesz))
        b = bytearray(prx.d[p.offset:p.offset + p.filesz])
        b.extend(bytes(p.memsz - p.filesz))
        segs.append(b)
    for r in prx.relocs:
        if r.index_addr not in (0, 1) or r.index_value not in (0, 1):
            raise PrxError("relocation %d names a segment that is not 0 or 1" % r.index)
        width, field = reloc_field(r.type, bases[r.index_value] + r.ptr)
        seg = segs[r.index_addr]
        if r.offset + width > len(seg):
            raise PrxError("relocation %d patches outside its segment" % r.index)
        seg[r.offset:r.offset + width] = field.to_bytes(width, "big")
    return bytes(segs[0]), bytes(segs[1])
