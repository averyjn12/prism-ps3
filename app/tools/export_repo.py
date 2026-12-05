"""Assemble the publishable repository from the working folders.
    python export_repo.py <lr dir> <repo dir>
The working folders hold things that must never be published (a Sony emulator file and key files in
the Cobra tree, game covers, console logs, build output). So the repository is a COPY made from the
lists below, and the script refuses to finish if anything forbidden got in. It never deletes .git.
The repository keeps lr's layout (app/, tree/, launcher/ui, out/) so that app/build_app.sh finds
the helper and the card-reader source where it expects them."""
import os
import re
import shutil
import sys

lr, repo = sys.argv[1], sys.argv[2]
SRC_EXT = (".c", ".h", ".S", ".s", ".ld", ".py", ".sh", ".md", ".txt", ".csv", ".bat", ".xml",
           ".vcg", ".fcg")	# v0.74: the RSX programs' Cg sources (app/src/shaders)


def want_source(name):
    return name.endswith(SRC_EXT) or name in ("Makefile",)


def copy_tree(rel, keep=want_source, skip_dirs=()):
    n = 0
    for root, dirs, files in os.walk(os.path.join(lr, rel)):
        dirs[:] = [d for d in dirs if d not in skip_dirs and d != "__pycache__"]
        for f in files:
            if not keep(f):
                continue
            src = os.path.join(root, f)
            dst = os.path.join(repo, os.path.relpath(src, lr))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copyfile(src, dst)
            n += 1
    return n


def copy_file(rel, to=None):
    dst = os.path.join(repo, to or rel)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copyfile(os.path.join(lr, rel), dst)


# start clean, but keep the repository's own .git
os.makedirs(repo, exist_ok=True)
for e in os.listdir(repo):
    if e == ".git":
        continue
    p = os.path.join(repo, e)
    shutil.rmtree(p) if os.path.isdir(p) else os.remove(p)

count = 0
# 0.86.1 (2026-11-29): a release whose sources are not all the live folders' (another session or agent is mid-edit there).
#   APP_SRC_FROM=<dir> APP_SRC_FILES=a.c,b.h   those app/src files from <dir> (the release build's own copy)
#   PRISM_TREE_FROM=<dir under lr>             tree/ps2emu_stage2/prism from that frozen copy (the OPL owner's tree_prism)
# Both are copied BEFORE the name / path scrub and every refusal below, like any other file.
APP_SRC_FROM = os.environ.get("APP_SRC_FROM", "")
APP_SRC_FILES = [f for f in os.environ.get("APP_SRC_FILES", "").split(",") if f]
PRISM_TREE_FROM = os.environ.get("PRISM_TREE_FROM", "")
# the app
count += copy_tree("app/src")
for _f in APP_SRC_FILES:
    if not APP_SRC_FROM or not os.path.isfile(os.path.join(APP_SRC_FROM, _f)):
        sys.exit("APP_SRC_FILES names %s, which is not in APP_SRC_FROM (%s)" % (_f, APP_SRC_FROM))
    shutil.copyfile(os.path.join(APP_SRC_FROM, _f), os.path.join(repo, "app", "src", _f))
    print("app/src/%s from %s" % (_f, APP_SRC_FROM))
# 2026-11-29: the PS2 start block template was the owner's console's own capture, private fields and all, and it was
# published from 0.51 to 0.85 (its C array got past the text checks below). The published copy has them zeroed, and the
# refusal below looks for every capture's private bytes in every file.
sys.path.insert(0, os.path.join(lr, "app", "tools"))
import ps2_block_public	# noqa: E402
_pb = os.path.join(repo, "app", "src", "ps2_block.h")
if os.path.exists(_pb):
    _t = open(_pb, "r", newline="").read()
    open(_pb, "w", newline="").write(ps2_block_public.scrub(_t))
    print("app/src/ps2_block.h: the console-private fields zeroed in the published copy")
# (expect_probe.*: a one-off tool tied to one PC's folders, left out; edat.py: it holds Sony's EDAT keys, never published)
LEFT_OUT_TOOLS = ("edat.py",)
# v0.74: mk_minis2.py is a bench one-off that only works with edat.py beside it: left out with it
BENCH_ONLY = ("mk_minis2.py",)
count += copy_tree("app/tools", keep=lambda f: (want_source(f) or f == "font_ps3_atlas.png") and not f.startswith("expect_probe")
                   and f not in LEFT_OUT_TOOLS and f not in BENCH_ONLY and f != "vshplug_build_mod39.sh")	# 0.90: published as vshplug/build_mod39.sh
count += copy_tree("app/db")
count += copy_tree("app/boot")
count += copy_tree("app/sprx")
count += copy_tree("app/ref")
# the PC tests: code and scripts only (no screenshots, no art file with game covers)
count += copy_tree("app/host", skip_dirs=("shots", "shots_before", "shots_v15", "shots_v22", "shots_v27", "shots_v28", "shots_v46", "sound",
                              # v0.74: copies of older source kept while rewriting, not part of the program
                              # (v0.79: every host/backup_* folder; two new ones had slipped into the export)
                              ) + tuple(d for d in os.listdir(os.path.join(lr, "app", "host")) if d.startswith("backup_")))
for f in ("app/build_app.sh", "app/README.md", "app/setup/carrier.iso", "app/setup/carrier.png", "app/setup/tinytees.iso",
          # v0.57 / v0.59: what build_app.sh packages besides (the cover SOURCES list, no covers; Tiny Tees' own cover)
          "app/setup/cover_sources.txt", "app/setup/tinytees_cover.png", "app/setup/tinytees_cover.rgba",
          # v0.57: BearSSL's build (the library itself is fetched from bearssl.org, not copied)
          "third_party/build_bearssl.sh",
          # v0.67: fetches NVIDIA's Cg library for cgcomp (the library itself is not copied)
          "third_party/get_cg.sh",
          # v0.55: the webMAN shortcut templates build_app.sh makes
          "app_a01/tools/mk_templates.py"):
    copy_file(f)
    count += 1
# the PS2 helper: only what its build uses (gxemu). NOT netemu (key files), NOT ps2netemu_gen (a Sony file)
# v0.82: and the CECHA / CECHB helper's (hwemu): its binary has been in every package since 0.54, so its source and
# the tested binary belong here too (GPL-3.0)
for d in ("tree/debug", "tree/lv1", "tree/lv2", "tree/ps2emu", "tree/ps2emu_stage2/common", "tree/ps2emu_stage2/gxemu",
          "tree/ps2emu_stage2/hwemu", "tree/ps2emu_stage2/prism"):
    if d == "tree/ps2emu_stage2/prism" and PRISM_TREE_FROM:
        _src = os.path.join(lr, PRISM_TREE_FROM)
        if not os.path.isdir(_src):
            sys.exit("PRISM_TREE_FROM %s is not a folder" % _src)
        count += copy_tree(d)	# the live folder first, then every frozen file over it (a frozen copy may hold changed files only)
        _extra = sorted(set(f for f in os.listdir(os.path.join(repo, d)) if want_source(f)) - set(os.listdir(_src)))
        if _extra:
            print("%s: in the live folder but not in the frozen copy (check they are not new work): %s" % (d, ", ".join(_extra)))
        for _f in sorted(os.listdir(_src)):
            if os.path.isfile(os.path.join(_src, _f)) and want_source(_f):
                os.makedirs(os.path.join(repo, d), exist_ok=True)
                shutil.copyfile(os.path.join(_src, _f), os.path.join(repo, d, _f))
                count += 1
        print("%s from the frozen copy %s" % (d, PRISM_TREE_FROM))
        continue
    count += copy_tree(d)
# 0.86.1: and build_hw.sh, the CECHA / CECHB helper's build (out/lr_hw5c.bin): missing from 0.82 to 0.86
for f in ("build.sh", "build_hw.sh", "port_tree.sh", "apply_prism.py", "out/lr_g5.bin", "out/lr_g5.tested", "out/lr_hw5c.bin", "out/lr_hw5c.tested"):
    copy_file(f)
    count += 1
# 0.86: OPL for Prism (lr/opl, AFL-3.0: OPL's licence; the helper in tree/ stays GPL-3.0, shipped side by side). ONLY
# the public files of the OPL owner's ship set (lr/opl/carrier/out/release_086/SHIPSET_086.md section 5): its README, the
# licence, the patcher and its diff (the ship set's own copy, regenerated from the G4B build; checked against its
# SHA256SUMS), prism_bd/, prism_bd_ig/, the build script and the carrier script. Never DESIGN.md, any g*/bench/,
# bench_switch/, out/, carrier/out/ images, the stand-ins or draft_prism_notice.py: the check below refuses any other
# file under opl/.
# (11-29, the OPL owner's session: the LIVE opl/opl_patch/apply_prism.py has the Prism menu's post-0.86 pairs since 15:46; the
# ship set's frozen copy is published instead, like the diff, checked against SHA256SUMS: it regenerates opl_prism.diff
# from a clean OPL b3a2199 byte for byte, SHIPSET_086.md section 7.)
OPL_PUBLIC = ("opl/README.md", "opl/LICENSE_OPL_AFL-3.0.txt",
              "opl/prism_bd/prism_bd.c", "opl/prism_bd/prism_stream.h", "opl/prism_bd/Makefile", "opl/prism_bd/imports.lst",
              "opl/prism_bd/irx_imports.h",
              # (the in-game module's own irx_imports.h too: SHIPSET section 5 lists only its Makefile and imports.lst, but
              # its build includes this file, and AFL-3.0 asks for the whole source)
              "opl/prism_bd_ig/Makefile", "opl/prism_bd_ig/imports.lst", "opl/prism_bd_ig/irx_imports.h",
              "opl/build_opl_prism.sh", "opl/carrier/mk_prism_opl_iso.py")
OPL_DIFF_FROM = "opl/carrier/out/release_090/opl_prism.diff"	# 0.87: the G12 ship set (SHIPSET_087.md section 8); 0.90: the PADEMU carrier's (SHIPSET_090.md)
OPL_DIFF_TO = "opl/opl_patch/opl_prism.diff"
for f in OPL_PUBLIC:
    copy_file(f)
    count += 1
_sums = {}
for _ln in open(os.path.join(lr, "opl", "carrier", "out", "release_090", "SHA256SUMS")):
    if _ln.strip():
        _sums[_ln.split(None, 1)[1].strip().lstrip("*")] = _ln.split()[0]
import hashlib	# noqa: E402
if hashlib.sha256(open(os.path.join(lr, OPL_DIFF_FROM), "rb").read()).hexdigest() != _sums.get("opl_prism.diff"):
    sys.exit("the ship set's opl_prism.diff is not the one its SHA256SUMS names")
copy_file(OPL_DIFF_FROM, OPL_DIFF_TO)
count += 1
OPL_PATCHER_FROM = "opl/carrier/out/release_090/apply_prism.py"
OPL_PATCHER_TO = "opl/opl_patch/apply_prism.py"
if hashlib.sha256(open(os.path.join(lr, OPL_PATCHER_FROM), "rb").read()).hexdigest() != _sums.get("apply_prism.py"):
    sys.exit("the ship set's apply_prism.py is not the one its SHA256SUMS names")
copy_file(OPL_PATCHER_FROM, OPL_PATCHER_TO)
count += 1
OPL_ALLOWED = set(OPL_PUBLIC) | {OPL_DIFF_TO, OPL_PATCHER_TO}
# 0.90 (12-04): Prism's XMB face (lr/vshplug mod39; SETTINGS installs its .sprx, which the package carries): the SOURCE that
# builds it, and nothing else of lr/vshplug. Never vsh.elf or any other Sony file, ref_private/, console_logs/, tests/, the
# run stand-in (emu_run.py, and face/face_replay.*, which replays the face for it), captures, or sign_roundtrip.py (it reads
# ref_private/). vshplug/build_mod39.sh (from app/tools/vshplug_build_mod39.sh) rebuilds build/mod39/mod39.prx byte for
# byte from this list; the signing is scetool's (not here). Every file is named here: the check below refuses any other.
VSH_SRC = ["build.sh", "stubgen.py", "prxgen.py", "prxlib.py", "prxcheck.py", "relink_check.py", "stubcheck.py", "tools/font_split.py",
           "src/mod39.c", "src/mod39.cflags", "src/mod39.imports", "src/mod39.ld", "src/prxcrt.S", "src/halo.S", "src/prx.ld",
           "src/plugin.h", "src/screen.h", "src/plug_util.h", "src/prx_rt.h", "src/calldesc.h"]
VSH_FACE_LEFT_OUT = ("face_replay.c", "face_replay.sh")	# the stand-in's replay of the face
VSH_SRC += ["face/" + _f for _f in sorted(os.listdir(os.path.join(lr, "vshplug", "face")))
            if os.path.isfile(os.path.join(lr, "vshplug", "face", _f)) and want_source(_f) and _f not in VSH_FACE_LEFT_OUT]
for _f in VSH_SRC:
    copy_file("vshplug/" + _f)
    count += 1
copy_file("app/tools/vshplug_build_mod39.sh", "vshplug/build_mod39.sh")
count += 1
VSH_ALLOWED = {"vshplug/" + _f for _f in VSH_SRC} | {"vshplug/build_mod39.sh"}
# the PS2-side launcher image's source
count += copy_tree("launcher/ui", keep=lambda f: want_source(f) or f.endswith((".ttf", ".png")))
# the front page and the papers
for src, dst in (("app/repo/README.md", "README.md"), ("app/repo/THANKS.md", "THANKS.md"), ("app/LICENSE", "LICENSE"), ("app/NOTICE.md", "NOTICE.md"),
                 ("app/TERMS.md", "TERMS.md"), ("app/INSTALL.md", "INSTALL.md")):
    copy_file(src, dst)
    count += 1
with open(os.path.join(repo, ".gitattributes"), "w", newline="\n") as f:
    f.write("* -text\n")
with open(os.path.join(repo, ".gitignore"), "w", newline="\n") as f:
    f.write("app/build/\napp/out/\napp/logs/\n*.o\n*.elf\n*.map\n__pycache__/\n")

# ---- the published copy is anonymous: the owner's name becomes a handle, PC paths become generic ----
# (the working folders keep the real notes; only the copy is changed)
PARTS = ("A" + "very", "ray" + "ne")	# put together here so that this file does not hold them itself
U = "Us" + "ers"
SWAPS = (
    ("C:\\" + U + "\\" + PARTS[1], "C:\\path\\to"),
    ("C:/" + U + "/" + PARTS[1], "C:/path/to"),
    ("/mnt/c/" + U + "/" + PARTS[1], "/path/to"),
    ("/c/" + U + "/" + PARTS[1], "/path/to"),
    (PARTS[0], "Bananafuzzbuddy"),
    (PARTS[0].upper(), "BANANAFUZZBUDDY"),	# 0.90: a comment heading in capitals (vshplug/src/mod39.c)
    # the bench console's address on the home network (used only by the helper's debug builds)
    ("0xC0A8" + "28F0", "0xC0A80002"),
    ("192.168." + "40.240, the mule's static address", "192.168.0.2: put the console's own address here"),
    ("192.168." + "40.240", "192.168.0.2"),
)
LAN = ("192.168." + "40.", "C0A8" + "28")


def is_data(rel):
    """the title lists and the licence text: other people's words, left exactly as they are"""
    return rel.startswith("app/db/") and rel.endswith(".csv") or rel == "LICENSE"


swapped = 0
for root, dirs, files in os.walk(repo):
    if ".git" in dirs:
        dirs.remove(".git")
    for f in files:
        # (0.86: the OPL files too, whatever their kind: opl_prism.diff and imports.lst are text the checks must see)
        if not (f.endswith(SRC_EXT) or f == "Makefile" or os.path.relpath(os.path.join(root, f), repo).replace("\\", "/") in OPL_ALLOWED | VSH_ALLOWED):
            continue
        if is_data(os.path.relpath(os.path.join(root, f), repo).replace("\\", "/")):
            continue
        p = os.path.join(root, f)
        raw = open(p, "rb").read()
        new = raw
        for a, b in SWAPS:
            new = new.replace(a.encode(), b.encode())
        # 0.87: a working session's name ("<part>-cf" and the like) carries part of the owner's name; notes and comments
        # name them (12-01: the lr_fs_list_opl comment in the frozen tree). The published copy says "a session".
        new = re.sub(("\\b" + PARTS[1] + "-[0-9a-f]{2}\\b").encode(), b"a session", new)
        if new != raw:
            open(p, "wb").write(new)
            swapped += 1
print("%d files had a name or a PC path replaced" % swapped)

# ---- the donation link (owner, 2026-11-24): the ONE place a real name may show, by the owner's choice ----
# It is kept in app/repo/support_link.txt (not copied), put where the front page says {{SUPPORT_LINK}} and
# into .github/FUNDING.yml (GitHub's Sponsor button). It goes in AFTER the name swap, which would break it.
SUPPORT = ""
sl = os.path.join(lr, "app", "repo", "support_link.txt")
if os.path.exists(sl):
    SUPPORT = open(sl).read().strip()
    if not re.fullmatch(r"https://paypal\.me/[A-Za-z0-9]{1,20}", SUPPORT):
        sys.exit("support_link.txt does not hold a plain paypal.me link")
front = os.path.join(repo, "README.md")
page = open(front, "rb").read()
if SUPPORT:
    if page.count(b"{{SUPPORT_LINK}}") < 1:
        sys.exit("the front page has no {{SUPPORT_LINK}} to fill")
    open(front, "wb").write(page.replace(b"{{SUPPORT_LINK}}", SUPPORT.encode()))
    os.makedirs(os.path.join(repo, ".github"), exist_ok=True)
    with open(os.path.join(repo, ".github", "FUNDING.yml"), "w", newline="\n") as f:
        f.write('custom: ["%s"]\n' % SUPPORT)
    print("donation link written to the front page and .github/FUNDING.yml")
elif b"{{SUPPORT_LINK}}" in page:
    sys.exit("the front page wants a donation link and app/repo/support_link.txt is missing")

# ---- refuse anything that must not be published ----
bad = []
# key VALUES, not only key-file names: every long hex constant in the tools left out for holding keys (v0.66)
KEYS = set()
for t in LEFT_OUT_TOOLS:
    kp = os.path.join(lr, "app", "tools", t)
    if os.path.exists(kp):
        KEYS |= {m.lower() for m in re.findall(rb"[0-9A-Fa-f]{32,}", open(kp, "rb").read())}
if not KEYS and os.path.exists(os.path.join(lr, "app", "tools", "edat.py")):
    sys.exit("edat.py is there but no key constant was found in it: the key check would be blind")
print("%d key constant(s) to refuse" % len(KEYS))
# a console's private settings, as captured in lr/bench (paired controllers, LAN setup): raw bytes or C-array text
PRIV = ps2_block_public.needles(os.path.join(lr, "bench"))
if not PRIV:
    sys.exit("no lr/bench/ps2_block_*.bin capture, or none with private fields: the console-settings check would be blind")
print("%d console-private byte string(s) to refuse" % len(PRIV))
for root, dirs, files in os.walk(repo):
    if ".git" in dirs:
        dirs.remove(".git")
    for f in files:
        p = os.path.join(root, f)
        rel = os.path.relpath(p, repo).replace("\\", "/")
        low = f.lower()
        size = os.path.getsize(p)
        if low.endswith((".self", ".sprx", ".pkg", ".rap", ".rif", ".edat", ".dat", ".log", ".ppm", ".wav", ".vm1", ".vm2", ".o", ".elf")):
            bad.append((rel, "a kind of file that is never published"))
        if low in ("keys", "rif-key", "npdrm-const", "curves", "ldr_curves", "vsh_curves"):
            bad.append((rel, "a key file"))
        # v0.82: the CECHA / CECHB helper's own folder is published (its binary ships in every package since 0.54; the
        # same kind of files as gxemu's, Cobra's GPL source; the key-value scan below still runs on it). Any OTHER
        # path naming hwemu, and anything netemu (key files), stays out
        if "netemu" in rel or ("hwemu" in rel and not rel.startswith("tree/ps2emu_stage2/hwemu/")):
            bad.append((rel, "from a folder that is left out"))
        # 0.86: OPL for Prism: its public list only (above). What the ship set keeps private, named once more
        if rel.startswith("opl/") and rel not in OPL_ALLOWED:
            bad.append((rel, "an OPL for Prism file that is not on the ship set's public list"))
        if rel.startswith("opl/") and (low in ("design.md", "draft_prism_notice.py") or "/bench/" in "/" + rel or "bench_switch" in rel
                                       or "standin" in rel or rel.startswith(("opl/out/", "opl/carrier/out/"))):
            bad.append((rel, "an OPL for Prism file the ship set keeps private"))
        # 0.90: the XMB face: its public list only, and nothing anywhere that is Sony's code, the stand-in, a capture or a key tool
        if rel.startswith("vshplug/") and rel not in VSH_ALLOWED:
            bad.append((rel, "a vshplug file that is not on the face's public list"))
        if any(x in "/" + rel.lower() + "/" for x in ("/ref_private/", "/console_logs/")) or (rel.startswith("vshplug/") and "/tests/" in rel):
            bad.append((rel, "from a private folder (ref_private, console_logs, the plugin's tests)"))
        if low in ("vsh.elf", "emu_run.py", "sign_roundtrip.py", "prism_ne_boot.dat") or low.startswith(("prism_block", "xregistry")) \
                or "face_replay" in low or low.endswith(".self"):
            bad.append((rel, "never published: Sony's code, the stand-in, a capture or a console's settings"))
        if rel.startswith("vshplug/") and low.endswith((".py", ".sh")):
            _t1 = open(p, "rb").read()
            # (a tool that only MENTIONS the stand-in in its notes, as stubcheck.py does, is fine: one that loads it is not)
            for _n in (b"vsh.elf", b"ref_private", b"console_logs", b"import emu_run", b"from emu_run", b"emu_run.py\"", b"emu_run.py'"):
                if _n in _t1:
                    bad.append((rel, "a vshplug tool that names %s (it would read private files)" % _n.decode()))
        if size > 3 * 1024 * 1024:
            bad.append((rel, "over 3 MB (%d)" % size))
        if f in LEFT_OUT_TOOLS:
            bad.append((rel, "a tool that holds keys"))
        _hit = ps2_block_public.find(open(p, "rb").read(), PRIV)
        if _hit:
            bad.append((rel, "holds a console's private settings (%d field(s), e.g. %s)" % (len(_hit), _hit[0].split(" ", 1)[1])))
        if low.endswith(SRC_EXT) or low.endswith(".rgba") or rel in OPL_ALLOWED or rel in VSH_ALLOWED:
            t0 = open(p, "rb").read().lower()
            if any(k in t0 for k in KEYS):
                bad.append((rel, "contains a key value"))
        if low.endswith(SRC_EXT) or rel in OPL_ALLOWED or rel in VSH_ALLOWED:
            t = open(p, "rb").read()
            # (the needles are put together here so that this file does not hold them itself)
            for needle in (b"risty" + b"benefits", b"snord" + b"bye"):
                if needle in t:
                    bad.append((rel, "contains a private address"))
            # (the account name in the repository's own address is the one place the name may stay)
            account = (PARTS[0].lower() + "jn12").encode()
            if not is_data(rel):
                seen = t.lower().replace(account, b"")
                if SUPPORT and rel in ("README.md", ".github/FUNDING.yml"):
                    seen = seen.replace(SUPPORT.lower().encode(), b"")	# the donation link, and only there
                if PARTS[0].lower().encode() in seen:
                    bad.append((rel, "still names the owner"))
                if PARTS[1].encode() in t.lower() or (b"c:\\us" + b"ers") in t.lower() or (b"/us" + b"ers/") in t.lower():
                    bad.append((rel, "still holds a PC user path"))
                if LAN[0].encode() in t or LAN[1].encode() in t.upper():
                    bad.append((rel, "still holds the home network address"))
            # a console's own identifiers: 32 hex digits after the word, or a hardware address
            if re.search(rb"(IDPS|PSID).{0,24}[0-9A-Fa-f]{32}", t) or re.search(rb"([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}", t):
                bad.append((rel, "contains a console identifier or a hardware address"))
print("%d files copied to %s" % (count, repo))
if bad:
    print("REFUSED, %d problem(s):" % len(bad))
    for b in bad:
        print("  ", b)
    sys.exit(1)
print("nothing forbidden found")
