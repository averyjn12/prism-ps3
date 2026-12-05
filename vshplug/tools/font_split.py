"""Split the Prism app's font header (lr/app/src/font_ps3.h, made by gen_font.py) for the face (PLAN_APP_LOOK.md):
  <out>/font_ps3.h   the app's header WITHOUT its 512 KB coverage array: every line before it, unchanged, then
                     font_cov as a pointer the face sets to the atlas it has read into borrowed memory;
  <out>/font_cov.bin the coverage array itself, byte for byte (FONT_TEX_W x FONT_TEX_H).
The face's build puts <out> first on the include path, so the app's ui.c compiles UNCHANGED.
    python tools/font_split.py <lr/app/src/font_ps3.h> <out dir>"""
import os
import re
import sys

src, out = sys.argv[1], sys.argv[2]
text = open(src, encoding="ascii").read()
m = re.search(r"/\* 8-bit coverage, one byte per pixel \*/\nstatic const unsigned char font_cov\[(\d+)\] = \{", text)
if not m:
    sys.exit("font_split: no font_cov array in %s" % src)
size = int(m.group(1))
w = int(re.search(r"#define FONT_TEX_W (\d+)", text).group(1))
h = int(re.search(r"#define FONT_TEX_H (\d+)", text).group(1))
if size != w * h:
    sys.exit("font_split: font_cov holds %d bytes, the texture is %d x %d" % (size, w, h))
body = text[m.end():]
end = body.index("};")
vals = [int(v, 0) for v in re.findall(r"0x[0-9A-Fa-f]+|\d+", body[:end])]
if len(vals) != size or any(v > 255 for v in vals):
    sys.exit("font_split: read %d values for %d bytes" % (len(vals), size))
if body[end + 2:].strip():
    sys.exit("font_split: something follows font_cov in %s; the split would drop it" % src)

os.makedirs(out, exist_ok=True)
head = text[:m.start()]
with open(os.path.join(out, "font_ps3.h"), "w", encoding="ascii", newline="\n") as f:
    f.write(head)
    f.write("/* font_split.py (lr/vshplug): the %d-byte coverage array is not here. The face reads font_cov.bin into\n"
            " * borrowed memory and sets this pointer before it draws anything. */\n"
            "extern const unsigned char *face_font_cov;\n"
            "#define font_cov face_font_cov\n" % size)
with open(os.path.join(out, "font_cov.bin"), "wb") as f:
    f.write(bytes(vals))
# ui.c includes "font_ps3.h" in quotes: gcc looks in the INCLUDING file's folder first, so compiled from lr/app/src it
# would take the app's header whatever -I says. A byte-identical copy of ui.c beside the split header is compiled instead.
ui_src = os.path.join(os.path.dirname(src), "ui.c")
ui_dst = os.path.join(out, "ui.c")
data = open(ui_src, "rb").read()
open(ui_dst, "wb").write(data)
if open(ui_dst, "rb").read() != data:
    sys.exit("font_split: the copy of ui.c differs")
print("font_split: %d glyph-metric lines kept, font_cov.bin %d bytes (%d x %d)" % (head.count("\n"), size, w, h))
