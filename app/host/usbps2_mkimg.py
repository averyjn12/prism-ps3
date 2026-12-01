"""0.87 (host/usbps2_test.sh): small PS2-like disc images that src/discid.c reads like a real one.
  usbps2_mkimg.py iso <out> <serial> <bytes> <seed> <cd 0|1>   a 2048-byte-sector ISO9660 image
  usbps2_mkimg.py bin <out> <serial> <sectors> <seed>          the same as raw 2352-byte Mode 2 sectors (a CD)
  usbps2_mkimg.py junk <out> <bytes> <seed>                    bytes with no volume at all
Sector 16 the primary volume descriptor (CD001; the root record's big-endian length, PVD bytes 0xAA..0xAD, is
00 00 08 00 for a CD: Cobra's rule as discid.c reads it), 17 the terminator, 18 the root folder with SYSTEM.CNF;1, 19 SYSTEM.CNF ("BOOT2 = cdrom0:\\<serial>;1"),
then seeded bytes to the size asked.
0.87 (host/oplcat_test.sh): MKIMG_CNF=ps1 writes a PS1 disc's line instead ("BOOT = cdrom:\\<serial>;1", no BOOT2)."""
import os
import random
import struct
import sys


def iso_sectors(serial, nsec, seed, cd):
    rng = random.Random(seed)
    secs = [bytes(2048)] * 16
    pvd = bytearray(2048)
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    struct.pack_into("<I", pvd, 80, nsec)          # volume space size (not read by discid.c)
    # root directory record at 156: extent (le32) at 158; its data length both-endian at 10 / 14. The big-endian half
    # sits at PVD bytes 0xAA..0xAD, which is what Cobra's CD rule (discid.c) reads: 00 00 08 00 (one sector) = a CD.
    # A DVD here gets a three-sector root (00 00 18 00); discid.c reads only its first sector.
    rsize = 2048 if cd else 6144
    rec = bytearray(34)
    rec[0] = 34
    struct.pack_into("<I", rec, 2, 18)
    struct.pack_into("<I", rec, 10, rsize)
    struct.pack_into(">I", rec, 14, rsize)
    rec[25] = 2
    rec[32] = 1
    pvd[156:190] = rec
    secs.append(bytes(pvd))
    term = bytearray(2048)
    term[0] = 255
    term[1:6] = b"CD001"
    term[6] = 1
    secs.append(bytes(term))
    cnf = ("BOOT2 = cdrom0:\\%s;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n" % serial).encode()
    if os.environ.get("MKIMG_CNF") == "ps1":
        cnf = ("BOOT = cdrom:\\%s;1\r\nTCB = 4\r\n" % serial).encode()
    root = bytearray(2048)
    off = 0
    for name, ext, size, flags in ((b"\x00", 18, 2048, 2), (b"\x01", 18, 2048, 2), (b"SYSTEM.CNF;1", 19, len(cnf), 0)):
        n = 33 + len(name)
        n += n & 1
        root[off] = n
        struct.pack_into("<I", root, off + 2, ext)
        struct.pack_into("<I", root, off + 10, size)
        root[off + 25] = flags
        root[off + 32] = len(name)
        root[off + 33:off + 33 + len(name)] = name
        off += n
    secs.append(bytes(root))
    secs.append(cnf + bytes(2048 - len(cnf)))
    while len(secs) < nsec:
        secs.append(rng.randbytes(2048))
    return secs


def main():
    a = sys.argv[1:]
    if a[0] == "iso":
        out, serial, nbytes, seed, cd = a[1], a[2], int(a[3]), int(a[4]), int(a[5])
        nsec = (nbytes + 2047) // 2048
        data = b"".join(iso_sectors(serial, max(nsec, 21), seed, cd))[:nbytes]
        open(out, "wb").write(data)
    elif a[0] == "bin":
        out, serial, nsec, seed = a[1], a[2], int(a[3]), int(a[4])
        rng = random.Random(seed + 1)
        with open(out, "wb") as f:
            for lba, s in enumerate(iso_sectors(serial, max(nsec, 21), seed, 1)):
                m, sec, fr = (lba + 150) // 4500, ((lba + 150) // 75) % 60, (lba + 150) % 75
                bcd = lambda v: (v // 10) * 16 + v % 10
                head = b"\x00" + b"\xff" * 10 + b"\x00" + bytes([bcd(m), bcd(sec), bcd(fr), 2])
                sub = b"\x00\x00\x08\x00" * 2
                f.write(head + sub + s + rng.randbytes(280))   # 12 + 4 + 8 + 2048 + 280 = 2352
    elif a[0] == "junk":
        out, nbytes, seed = a[1], int(a[2]), int(a[3])
        open(out, "wb").write(random.Random(seed).randbytes(nbytes))
    else:
        sys.exit("usage")


main()
