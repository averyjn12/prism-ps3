"""The PS2 start block template (app/src/ps2_block.h) as it may be published, and the check that nothing private got out.

2026-11-29: the template was captured from the owner's console, and its C array carried that console's paired-controller
records (+0x98) and its LAN setup (+0x3AE..). The export's text checks look for an address written as text, so they could
not see it, and it was public from 0.51 to 0.85. Field map: lr/research/ps2_block_per_console_2026-11-29.md.

  scrub(text)        -> the header's text with every console-private field zeroed (same layout, a note in the comment)
  needles(bench_dir) -> {name: bytes} of the private fields of every bench/ps2_block_*.bin capture (nothing printed)
  find(data, nd)     -> the needle names found in data, as raw bytes or as C-array text ("0x.., 0x..")

This file holds no private value itself: it reads them from the captures when it runs.
  python ps2_block_public.py <ps2_block.h> <out.h>     writes the scrubbed copy"""
import glob
import os
import re
import sys

# (start, end, what): console-private fields, zeroed in the published copy
PRIVATE = (
    (0x032, 0x098, "Wi-Fi SSID, security type, key"),
    (0x098, 0x118, "paired-controller records"),
    (0x226, 0x3AE, "AOSS SSIDs and keys"),
    (0x3AE, 0x3C4, "IP mode, address, netmask, route, DNS"),
    (0x3C4, 0x3CC, "Bluetooth setting (meaning not known)"),
    (0x3CC, 0x4CC, "PPPoE user name and password"),
)
SIZE = 0x4F0
NOTE = (" * PUBLISHED COPY: the console-private fields (Wi-Fi, paired controllers, AOSS, IP setup, PPPoE) are zeroed here\n"
        " * (app/tools/ps2_block_public.py); the working copy is the owner's console's own capture.\n")


def _array(text):
    m = re.search(r"ps2_block_tpl\[PS2_BLOCK_SZ\]\s*=\s*\{(.*?)\};", text, re.S)
    if not m:
        raise SystemExit("ps2_block.h: the ps2_block_tpl array was not found")
    vals = [int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})\b", m.group(1))]
    if len(vals) != SIZE:
        raise SystemExit("ps2_block.h: %d bytes in the array, not 0x%X" % (len(vals), SIZE))
    return m, bytearray(vals)


def scrub(text):
    m, b = _array(text)
    for s, e, _ in PRIVATE:
        b[s:e] = bytes(e - s)
    rows = ["\t" + ", ".join("0x%02x" % x for x in b[i:i + 16]) + "," for i in range(0, SIZE, 16)]
    body = "\n" + "\n".join(rows) + "\n"
    out = text[:m.start(1)] + body + text[m.end(1):]
    if "PUBLISHED COPY" not in out:
        out = out.replace(" */\n#define PS2_BLOCK_SZ", "\n *\n" + NOTE + " */\n#define PS2_BLOCK_SZ", 1)
    if "PUBLISHED COPY" not in out:
        raise SystemExit("ps2_block.h: the comment before PS2_BLOCK_SZ was not found")
    _, back = _array(out)
    if any(any(back[s:e]) for s, e, _ in PRIVATE):
        raise SystemExit("ps2_block.h: the scrub left a private byte")
    return out


def needles(bench_dir):
    nd = {}
    for p in sorted(glob.glob(os.path.join(bench_dir, "ps2_block_*.bin"))):
        b = open(p, "rb").read()
        if len(b) != SIZE:
            continue
        tag = os.path.basename(p)
        for i in range(16):
            r = b[0x98 + 8 * i:0xA0 + 8 * i]
            if any(r):
                nd["%s pad record %d" % (tag, i + 1)] = r
        for s, e, what in PRIVATE:
            if s == 0x098:
                continue
            seg = b[s:e]
            # each run of nonzero bytes long enough to mean something (an address is 4)
            for mm in re.finditer(rb"[^\x00]{4,}", seg):
                nd["%s %s +0x%X" % (tag, what, s + mm.start())] = mm.group(0)
        # and each IPv4 address on its own (its neighbours may differ elsewhere); not the netmask, which is generic
        for off, what in ((0x3AF, "IP address"), (0x3B7, "default route"), (0x3BC, "DNS 1"), (0x3C0, "DNS 2")):
            a = b[off:off + 4]
            if any(a):
                nd["%s %s" % (tag, what)] = a
    return nd


def _text_rx(raw):
    return re.compile(rb"[\s,]*".join(rb"0x%02x" % x for x in raw), re.I)


def find(data, nd):
    return [k for k, v in nd.items() if v in data or _text_rx(v).search(data)]


if __name__ == "__main__":
    src, dst = sys.argv[1], sys.argv[2]
    t = open(src, "r", newline="").read()
    open(dst, "w", newline="").write(scrub(t))
