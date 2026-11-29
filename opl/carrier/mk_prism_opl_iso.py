"""Prism's OPL carrier (OPL-G2, 2026-11-28): "Prism OPL.iso" = OPL for Prism (../out/OPL_PRISM.ELF) as the boot file,
plus the helper's mode=opl marker in sector 15 (LR_MARK_OFF 0x7800), as lr/opl/g1/mk_g1_iso.py. Mounted from
/dev_hdd0/PS2ISO with the OPL helper remapped in, the helper serves the card window; prism_bd finds the marker
and the header and OPL lists the card's games.

    python mk_prism_opl_iso.py        -> out/Prism OPL.iso
    python mk_prism_opl_iso.py <OPL_PRISM.ELF> <out dir>     (11-29: a release set built from another ELF)
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")
MARK_OFF = 0x7800
MARK = b"PRISMLR1\nmode=opl\n".ljust(512, b"\n")


def main():
    out = sys.argv[2] if len(sys.argv) > 2 else OUT
    os.makedirs(out, exist_ok=True)
    iso = os.path.join(out, "Prism OPL.iso")
    mk = os.path.join(HERE, "..", "..", "testdisc", "mk_ps2iso.py")
    elf = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "out", "OPL_PRISM.ELF")
    subprocess.check_call([sys.executable, "-I", mk, elf, "SLUS_999.73", "PRISMOPL", iso])
    with open(iso, "r+b") as f:
        f.seek(MARK_OFF)
        if any(f.read(512)):
            raise SystemExit("sector 15 is not empty in this image: refusing to write the marker over data")
        f.seek(MARK_OFF)
        f.write(MARK)
    with open(iso, "rb") as f:
        f.seek(MARK_OFF)
        assert f.read(512) == MARK
        f.seek(0x8000)
        assert f.read(6)[1:6] == b"CD001"
    size = os.path.getsize(iso)
    if size >= 1048576 * 2048:
        raise SystemExit("the carrier reaches the card window")
    print(iso, size, "marker at 0x7800")


if __name__ == "__main__":
    main()
