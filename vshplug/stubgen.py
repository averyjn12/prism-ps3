"""stubgen: write the import tables and call stubs for the VSH library functions a module uses.

usage: python stubgen.py module.imports out.S

module.imports is a plain list:
    # comment
    sys_fs 0x9            <- library name and its attribute (use the value real plugins use: see LIB_ATTR)
      cellFsOpen          <- one imported function per indented line; its id is computed from the name
      cellFsWrite
      some_name=0x12345678   <- or give the id yourself when the name is not known

For each function it emits what a real plugin has (README, "How a real plugin calls an import"):
  - the library's 0x2C-byte entry in .lib.stub, its name, its id table and its slot table;
  - a 14-instruction call stub, word for word the form Sony's own ap_plugin / idle_plugin and webMAN's
    VshFpsCounter use: it fetches the exporter's { code, toc } from the slot, saves and restores the
    caller's toc and return address itself, so an ordinary compiled call ("bl stub; nop") is correct;
  - a normal 24-byte function descriptor, so C code calls the import like any other function.

The id of a function is the first four bytes, read little-endian, of SHA-1(name + a fixed 16-byte suffix).
That rule is public (psdevwiki); here it is checked against the ids in real plugins' own import tables
(tests in README). Nothing in this file comes from Sony's SDK.

C side: declare every import as returning `unsigned long long` and cast the result (the callee leaves a
32-bit result in a 64-bit register and does not promise the top half), and pass pointers and integers as
they are. Structures shared with VSH must use 32-bit fields for pointers.
"""
import hashlib, struct, sys

NID_SUFFIX = bytes.fromhex("6759659904250490566427499489741A")

# attribute each library carries in the nine real plugins read off the console (where they agree)
LIB_ATTR = {
    "allocator": 0x1, "paf": 0x1, "pngdec_ppuonly": 0x1, "sdk": 0x1, "stdc": 0x1, "vsh": 0x1, "vshcommon": 0x1,
    "x3": 0x1, "xsetting": 0x1, "vshmain": 0x1,
    "cellJpgDec": 0x9, "cellRtc": 0x9, "mms_db": 0x9, "paf_ext": 0x9, "sysPrxForUser": 0x9, "sys_fs": 0x9,
    "sys_net": 0x9, "vshtask": 0x9,
}

STUB = """\
	.section ".sceStub.text","ax",@progbits
	.align 2
	.globl .{name}
.{name}:
	li	12, 0
	oris	12, 12, {slot}@ha
	lwz	12, {slot}@l(12)
	std	2, 40(1)
	mflr	0
	std	0, 32(1)
	lwz	0, 0(12)
	lwz	2, 4(12)
	mtctr	0
	bctrl
	ld	0, 32(1)
	mtlr	0
	ld	2, 40(1)
	blr
	.section ".opd","aw",@progbits
	.align 3
	.globl {name}
{name}:
	.quad	.{name}, .TOC.@tocbase, 0
"""


def nid_of(name):
    return struct.unpack("<I", hashlib.sha1(name.encode("ascii") + NID_SUFFIX).digest()[:4])[0]


class SpecError(Exception):
    pass


def parse_spec(text):
    """-> [(library, attr, [(function, nid), ...]), ...]"""
    libs, seen = [], set()
    for ln, raw in enumerate(text.splitlines(), 1):
        line = raw.split("#")[0].rstrip()
        if not line.strip():
            continue
        if not raw[0].isspace():
            parts = line.split()
            if len(parts) != 2:
                raise SpecError("line %d: a library line is 'name attribute'" % ln)
            name, attr = parts[0], int(parts[1], 0)
            if name in LIB_ATTR and LIB_ATTR[name] != attr:
                raise SpecError("line %d: real plugins import %s with attribute %#x, not %#x" % (ln, name, LIB_ATTR[name], attr))
            if any(l[0] == name for l in libs):
                raise SpecError("line %d: library %s is listed twice" % (ln, name))
            libs.append((name, attr, []))
        else:
            if not libs:
                raise SpecError("line %d: a function before any library" % ln)
            f = line.strip()
            fname, nid = (f.split("=")[0], int(f.split("=")[1], 0)) if "=" in f else (f, nid_of(f))
            if fname in seen:
                raise SpecError("line %d: function %s is listed twice" % (ln, fname))
            seen.add(fname)
            libs[-1][2].append((fname, nid))
    for name, attr, funcs in libs:
        if not funcs:
            raise SpecError("library %s has no functions" % name)
    return libs


def generate(libs):
    out = ["/* Made by stubgen.py. Do not edit: change the .imports file. */\n"]
    for lib, attr, funcs in libs:
        L = lib
        out.append("""\
	.section ".rodata.sceResident","a",@progbits
__prx_libname_{L}:
	.asciz	"{L}"
	.balign	4
	.section ".lib.stub","a",@progbits
	.align 2
	.byte	0x2c, 0
	.short	1, {attr:#x}, {n}, 0, 0
	.long	0
	.long	__prx_libname_{L}, __prx_fnid_{L}, __prx_fstub_{L}
	.long	0, 0, 0, 0
	.section ".rodata.sceFNID","a",@progbits
	.align 2
__prx_fnid_{L}:
""".format(L=L, attr=attr, n=len(funcs)))
        for fname, nid in funcs:
            out.append("\t.long\t%#010x\t\t/* %s */\n" % (nid, fname))
        out.append('\t.section ".data.sceFStub","aw",@progbits\n\t.align 2\n__prx_fstub_%s:\n' % L)
        for i, (fname, nid) in enumerate(funcs):
            # __slot_<name> is global: after loading, the slot holds the address of the exporter's 8-byte
            # descriptor { code, toc }, which a module may want to read (declare: extern const u32 __slot_<name>;)
            out.append("\t.globl\t__slot_%s\n__slot_%s:\n__prx_slot_%s_%d:\n\t.long\t.%s\n" % (fname, fname, L, i, fname))
        for i, (fname, nid) in enumerate(funcs):
            out.append(STUB.format(name=fname, slot="__prx_slot_%s_%d" % (L, i)))
    # The list of all slots, and of what each holds until the loader links it (the address of its own stub).
    # src/plugin.h compares the two before it does anything: on 2026-11-25 one import of a module was left
    # unlinked by the console, the module followed its slot, and the XMB froze (twice).
    every = [("__prx_slot_%s_%d" % (lib, i), fname) for lib, attr, funcs in libs for i, (fname, nid) in enumerate(funcs)]
    out.append('\t.section ".data.prx_links","aw",@progbits\n\t.align 2\n')
    out.append("\t.globl\t__prx_link_count\n__prx_link_count:\n\t.long\t%d\n" % len(every))
    out.append("\t.globl\t__prx_link_slots\n__prx_link_slots:\n" + "".join("\t.long\t%s\n" % s for s, f in every))
    out.append("\t.globl\t__prx_link_initial\n__prx_link_initial:\n" + "".join("\t.long\t.%s\n" % f for s, f in every))
    return "".join(out)


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    try:
        libs = parse_spec(open(argv[0], encoding="utf-8").read())
    except SpecError as ex:
        print("REFUSED SPEC: %s" % ex)
        return 1
    open(argv[1], "w", encoding="utf-8", newline="\n").write(generate(libs))
    print("wrote %s: %s" % (argv[1], ", ".join("%s x%d" % (l[0], len(l[2])) for l in libs)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
