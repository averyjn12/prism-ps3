r"""0.86: planted faults for host/opl_test.py (OPL for Prism in the PS2 list), in WSL:

    python3 host/opl_mutants.py [--holdout FILE.json] [--only N,M]

Each mutant is one planted fault in a COPY of src/ and build_app.sh (a text replacement that must match exactly once, or
the mutant is BROKEN: it did not plant). The suite then runs on the copy (--src). A mutant counts as KILLED only on the
suite's own FAIL lines (exit 1 with at least one FAIL line and its summary); a build error, a crash or a missing summary
(exit 2) is BROKEN, never a kill; exit 0 is a SURVIVOR. The unmutated copy runs first and must pass every check, or
nothing is judged. --holdout runs a list of [label, file, [[old, new], ...]] written by someone who had not read the
checks."""
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.normpath(os.path.join(HERE, ".."))
W = "/tmp/prism_opl_mut"
OLD = "/dev_hdd0/tmp/prism_stage2_" + "opl.bin"

MUTANTS = [
    # the trigger
    ("trigger: no lun= line", "src/opl_core.c", [(r'"PRISMLR1\nmode=opl\nlun=%d\n", lun);', r'"PRISMLR1\nmode=opl\n%.0d", lun);')]),
    ("trigger: padded with NUL, not '\\n'", "src/opl_core.c", [("\tmemset(out, '\\n', OPL_TRIG_SZ);", "\tmemset(out, 0, OPL_TRIG_SZ);")]),
    ("trigger: snprintf's NUL left in the padding", "src/opl_core.c", [("\tout[n] = '\\n';", "\t(void)n;")]),
    ("trigger: a LUN 3 allowed", "src/opl_core.c", [("\tif (lun < 0 || lun > 2)\n\t\treturn -1;\n\tmemset", "\tif (lun < 0 || lun > 3)\n\t\treturn -1;\n\tmemset")]),
    ("trigger: written one byte short", "src/opl.c", [("\tk = (int)fwrite(t, 1, sizeof t, f);", "\tk = (int)fwrite(t, 1, sizeof t - 1, f) + 1;")]),
    ("trigger: not written at all", "src/opl.c", [("\tr = arm(h, lun);", "\tr = 0;")]),
    # the helper per console type
    ("helper: gxemu and hwemu swapped", "src/opl_core.c",
     [("return family == 2 ? OPL_GX : family == 1 ? OPL_HW : OPL_NONE;", "return family == 1 ? OPL_GX : family == 2 ? OPL_HW : OPL_NONE;")]),
    ("helper: netemu offered gxemu's", "src/opl_core.c",
     [("return family == 2 ? OPL_GX :", "return family == 2 || family == 3 ? OPL_GX :")]),
    ("helper: a model not read offered gxemu's", "src/opl_core.c",
     [("return family == 2 ? OPL_GX :", "return family == 2 || family == 0 ? OPL_GX :")]),
    ("helper: no PS2 play still offered", "src/opl_core.c", [("\tif (!ps2_ok)\n\t\treturn OPL_NONE;", "\t(void)ps2_ok;")]),
    ("helper: hwemu maps gxemu's stage2 path", "src/opl_core.c",
     [('"/dev_flash/ps2emu/ps2hwemu_stage2.bin", "/dev_hdd0/tmp/prism_a01.cfg"', '"/dev_flash/ps2emu/ps2gxemu_stage2.bin", "/dev_hdd0/tmp/prism_a01.cfg"')]),
    ("helper: hwemu's trigger in gxemu's file", "src/opl_core.c", [('"/dev_hdd0/tmp/prism_a01.cfg"', '"/dev_hdd0/tmp/prism_lr.cfg"')]),
    ("helper: gxemu's installed at the opl3c helper's name", "src/opl_core.c", [('"/dev_hdd0/tmp/prism_opl3e_gx.bin"', '"' + OLD + '"')]),
    ("helper: hwemu's installed at the opl3c helper's name", "src/opl_core.c", [('"/dev_hdd0/tmp/prism_opl3e_hw.bin"', '"' + OLD + '"')]),
    ("helper: both at one name", "src/opl_core.c", [('"/dev_hdd0/tmp/prism_opl3e_hw.bin"', '"/dev_hdd0/tmp/prism_opl3e_gx.bin"')]),
    ("pin: gxemu's sha256 one digit off", "src/opl_core.c", [('"5ecf33baf7fbe8737a17', '"5ecf33baf7fbe8737a18')]),
    ("pin: the opl3c gxemu build pinned", "src/opl_core.c",
     [('"5ecf33baf7fbe8737a1760fdf21196a3d126aee82140d8995a0414c97f416960"', '"fb30390f829ae70b0b641523615b17b8b01f8167ef4e77df5e4188df40e7a453"')]),
    ("pin: the carrier's sha256 one digit off", "src/opl_core.h", [('"61cdc7d2bf6b976e0e95', '"61cdc7d2bf6b976e0e96')]),
    # the sha check at every start
    ("sha: an installed helper is trusted by its name", "src/opl.c", [("\tif (is_pinned(dst, sha))\n\t\treturn 0;", "\tif (exists(dst))\n\t\treturn 0;")]),
    ("sha: a copy is trusted without a check", "src/opl.c", [("\tif (r == 0 && is_pinned(dst, sha))", "\tif (r == 0)")]),
    ("sha: a bad copy left on the hard disk", "src/opl.c", [("\t\tsysFsUnlink(dst);\t/* never left", "\t\t(void)0;\t/* never left")]),
    ("sha: the carrier not checked", "src/opl.c",
     [("\tif (ensure(OPL_ISO_SRC, OPL_ISO, OPL_ISO_SHA, OPL_ISO_NAME, why, n))\n\t\treturn -62;", "\t(void)0;")]),
    ("sha: any sha256 matches", "src/opl.c", [("\treturn file_sha(p, hex) == 0 && !strcmp(hex, sha);", "\treturn file_sha(p, hex) == 0 || !sha;")]),
    # the carrier hidden
    ("lists: the carrier never recognised", "src/opl_core.c", [("\treturn !*leaf && !*w;", "\treturn 0;")]),
    ("lists: the carrier only in its exact case", "src/opl_core.c",
     [("\t\tif (lower((unsigned char)*leaf) != lower((unsigned char)*w))", "\t\tif (*leaf != *w)")]),
    ("lists: any name starting so is the carrier", "src/opl_core.c", [("\treturn !*leaf && !*w;", "\treturn !*w;")]),
    ("lists: games.c lists the carrier from a PS2ISO folder", "src/games.c", [("\t\tif (opl_is_carrier(g->path) || sysFsStat", "\t\tif (sysFsStat")]),
    ("lists: games.c lists the carrier from a card", "src/games.c", [("\t\t\tif (opl_is_carrier(nm))\n\t\t\t\tcontinue;", "\t\t\t(void)0;")]),
    # the entries
    ("entries: one per slot, games or not", "src/opl_core.c", [("\t\tif (!has)\n\t\t\tcontinue;", "\t\t(void)has;")]),
    ("entries: hard-disk games count", "src/opl_core.c", [("if (list[i].where == 1 && list[i].slot == s", "if (list[i].slot == s")]),
    ("entries: a disc shortcut counts", "src/opl_core.c", [("list[i].slot == s && list[i].kind < 4)", "list[i].slot == s)")]),
    ("entries: on netemu too", "src/opl_core.c", [("\tif (emu != OPL_GX && emu != OPL_HW)\n\t\treturn n;", "\t(void)0;")]),
    ("entries: no CECHA/CECHB note", "src/opl_core.c", [('emu == OPL_HW ? ", untested on CECHA/CECHB" : ""', '""')]),
    ("entries: the carrier's own path", "src/opl_core.c", [("snprintf(g->path, sizeof g->path, OPL_PATH_FMT, s);", 'snprintf(g->path, sizeof g->path, "%s", OPL_ISO);')]),
    ("entries: the LUN one off", "src/opl_core.c", [("snprintf(g->path, sizeof g->path, OPL_PATH_FMT, s);", "snprintf(g->path, sizeof g->path, OPL_PATH_FMT, s + 1);")]),
    ("entries: past the end of a full list", "src/opl_core.c", [("\tfor (s = 0; s < 3 && n < max; s++)", "\tfor (s = 0; s < 3; s++)")]),
    ("entries: any game with such a path taken for one", "src/opl_core.c", [("\tif (g->kind != KIND_OPL || strncmp(p,", "\tif (strncmp(p,")]),
    ("entries: games.c never adds them", "src/games.c",
     [("\tn_games[P_PS2] = opl_add_entries(games[P_PS2], n_games[P_PS2], MAX_GAMES, opl_emu_offered(), OPL_ISO_SIZE);", "\t(void)0;")]),
    ("entries: offered without the files in the package", "src/opl.c",
     [("\treturn h && exists(h->src) && exists(OPL_ISO_SRC) ? h->emu : OPL_NONE;", "\treturn h ? h->emu : OPL_NONE;")]),
    # the start
    ("start: no capture still starts", "src/opl.c", [("\tif (!ps2cap_ready())\n\t{", "\tif (0)\n\t{")]),
    ("start: 'P' written (the normal send)", "src/opl.c", [("\tr = ps2cap_send_opl();", "\tr = ps2cap_send();")]),
    ("start: the sha check after the trigger", "src/opl.c",
     [("\t/* 1 */\n\tr = opl_files(why, n);\n\tif (r)\n\t\treturn r;\n\t/* 2 */\n\tr = arm(h, lun);",
       "\t/* 1 */\n\tr = arm(h, lun);\n\tif (!r && opl_files(why, n))\n\t\treturn -61;\n\t/* 2 */")]),
    ("start: mounted before the map", "src/opl.c",
     [("\t/* 3 */\n\tr = remap(h->flash, h->dst);", "\t/* 3 */\n\tlaunch_mount(OPL_ISO, why, n);\n\tr = remap(h->flash, h->dst);")]),
    # 11-29: the read-back of the flash path is gone (the console reads Cobra's own file there); webMAN's reply is the check
    ("start: webMAN's reply not read (its status believed)", "src/opl.c",
     [("\tif (!strstr(resp, want))\n\t\treturn -200;", ""), ("\treturn strstr(resp, want) ? 200 : -200;", "\treturn 200;")]),
    ("start: webMAN's reply: the target not checked", "src/opl.c", [("\treturn strstr(resp, want) ? 200 : -200;", "\treturn 200;")]),
    ("start: webMAN's reply read into the old 200-byte buffer", "src/opl.c", [("resp[1536]", "resp[200]")]),
    ("start: the map not asked again before 379", "src/opl.c",
     [('\tr = remap(h->flash, h->dst);\n\tolog("map again before the start', '\tr = 200;\n\tolog("map again before the start')]),
    ("start: the stage2 mapped to the normal helper", "src/opl.c",
     [('\tr = remap(h->flash, h->dst);\n\tolog("map %s', '\tr = remap(h->flash, setup_helper_path());\n\tolog("map %s')]),
    ("start: the package's carrier mounted", "src/opl.c", [("\tr = launch_mount(OPL_ISO, why, n);", "\tr = launch_mount(OPL_ISO_SRC, why, n);")]),
    ("start: hand_over never called", "src/opl.c", [("\tif (hand_over)\n\t\thand_over();", "\t(void)hand_over;")]),
    ("start: a refused mount not put back", "src/opl.c", [("\tif (r)\n\t{\n\t\tput_back(h);\n\t\treturn r < 0 ? r : -66;", "\tif (r)\n\t{\n\t\treturn r < 0 ? r : -66;")]),
    ("start: a refused 379 not put back", "src/opl.c", [('\tolog("send: %d: not started", r);\n\tput_back(h);', '\tolog("send: %d: not started", r);')]),
    ("put back: the trigger not spoiled", "src/opl.c", [("\tdisarm(h);\n\tif (normal", "\tif (normal")]),
    ("put back: the normal helper not mapped back", "src/opl.c", [("\t\tr = remap(h->flash, normal);", "\t\tr = 200;")]),
    ("put back: never says the map is left", "src/opl.c", [("\tmap_left = r != 200;", "\tmap_left = 0;")]),
    ("put back: mapped to a normal helper that is not there", "src/opl.c", [("\tif (normal && file_sha(normal, b) == 0)", "\tif (normal)")]),
    ("remove: any file of the carrier's name deleted", "src/opl.c", [("\tif (is_pinned(OPL_ISO, OPL_ISO_SHA))\n\t\tsysFsUnlink(OPL_ISO);", "\tsysFsUnlink(OPL_ISO);")]),
    ("remove: the helpers kept", "src/opl.c", [("\t\tsysFsUnlink(opl_helper(e)->dst);", "\t\t(void)e;")]),
    # main.c
    ("main.c: an OPL entry started as a game", "src/main.c", [("\tif (g->kind == KIND_OPL)\n\t\treturn start_opl(g);", "\tif (0)\n\t\treturn start_opl(g);")]),
    ("main.c: PS2 starts go on with the OPL map left", "src/main.c", [("(g->kind != 4 || chk.ps2_ok) && opl_map_left())", "(g->kind != 4 || chk.ps2_ok) && 0)")]),
    ("main.c: OPL without the PS2 setup check", "src/main.c", [("\tif (!ps2_ready(why, sizeof why))\n\t{\n\t\tsnprintf(msg, sizeof msg, \"Not started: %s.\", why);",
                                                                 "\tif (0)\n\t{\n\t\tsnprintf(msg, sizeof msg, \"Not started: %s.\", why);")]),
    ("main.c: no capture message for OPL", "src/main.c",
     [("\tif (r == PS2CAP_NOT_SENT)\n\t{\n\t\tui_say(PS2CAP_MSG);\t/* no valid capture: nothing was written", "\tif (0)\n\t{\n\t\tui_say(PS2CAP_MSG);\t/* no valid capture: nothing was written")]),
    # ps2cap.c, through the whole start
    ("ps2cap.c: the OPL send writes 'P'", "src/ps2cap.c",
     [("\t(void)sysFsUnlink(PS2CAP_TURNOFF);\t/* why: ps2cap_send() */", "\t(void)sysFsUnlink(PS2CAP_TURNOFF);\n\tfile_put(0, 'P');")]),
    # build_app.sh
    ("build_app.sh: the superseded builds not refused", "build_app.sh",
     [('        if [ "$WANT_O" = "$X" ] || [ "$HAVE_O" = "$X" ]; then echo "lr_opl_${V}_$T: that is a superseded build: refused"; exit 1; fi\n', "")]),
    # 0.86.1: the A01 helper
    ("build_app.sh: the A01 helper from release_086 (the 0.86 opl3e)", "build_app.sh",
     [('"hw:hw:3f:$OPL_SHIP_A01"', '"hw:hw:3e:$OPL_SHIP"')]),
    ("opl_core.c: the A01 pin back to the 0.86 opl3e", "src/opl_core.c",
     [('"6280d1516c291da8b85bdcde24c899e22951167d1a5661cf354158ec99c6f254"', '"f27a496c9fd6cc87e5ee49f701b82cecb96dc2934f8b5dce96a9c3fee792ab13"')]),
    ("build_app.sh: the carrier not packaged", "build_app.sh", [('cp "$OPL_SHIP/Prism OPL.iso" "$B/pkg/USRDIR/setup/opl.iso"', "true")]),
    # 0.86.1: the A01 card-game helper
    ("build_app.sh: the A01 card helper back to 0.86's lr_hw5a", "build_app.sh",
     [('cp "$HERE/../out/lr_hw5c.bin" "$B/pkg/USRDIR/setup/prism_stage2_a01.bin"', 'cp "$HERE/../out/lr_hw5a.bin" "$B/pkg/USRDIR/setup/prism_stage2_a01.bin"')]),
    ("build_app.sh: 0.86's lr_hw5a not refused", "build_app.sh",
     [('if [ "$HAVE_A" = "04150d1834ba4352ad6141812f22790c2d4f6a1ac56f6bdd0a017ac6a7bab0f3" ]; then echo "lr_hw5c.bin is 0.86\'s lr_hw5a: a superseded build: refused"; exit 1; fi\n', "")]),
]


def run(src):
    env = dict(os.environ, OPL_W=os.path.join(W, "w"))
    try:
        r = subprocess.run(["python3", os.path.join(HERE, "opl_test.py"), "--src", src], capture_output=True, text=True, env=env, timeout=900)
    except subprocess.TimeoutExpired:
        return "BROKEN", "timed out", []
    out = r.stdout.split("\n")
    fl = [ln for ln in out if ln.startswith("FAIL ")]
    summ = any(ln.startswith("opl suite: ") for ln in out)
    if r.returncode == 1 and fl and summ:
        return "KILLED", "%d FAIL line(s)" % len(fl), fl
    if r.returncode == 0 and summ and not fl:
        return "SURVIVED", "", []
    br = [ln for ln in out if ln.startswith("BROKEN")]
    return "BROKEN", "exit %d%s" % (r.returncode, (": " + br[0][:160]) if br else ""), []


def plant(rel, pairs, root):
    p = os.path.join(root, rel)
    t = open(p, newline="").read()
    for old, new in pairs:
        if t.count(old) != 1:
            return "the text to replace occurs %d times in %s" % (t.count(old), rel)
        t = t.replace(old, new)
    open(p, "w", newline="").write(t)
    return None


def copy_app(dst):
    shutil.copytree(os.path.join(APP, "src"), os.path.join(dst, "src"), ignore=shutil.ignore_patterns("shaders"))
    shutil.copyfile(os.path.join(APP, "build_app.sh"), os.path.join(dst, "build_app.sh"))


def main():
    muts = MUTANTS
    if "--holdout" in sys.argv:
        muts = [(m[0], m[1], [tuple(x) for x in m[2]]) for m in json.load(open(sys.argv[sys.argv.index("--holdout") + 1]))]
    if "--only" in sys.argv:
        keep = {int(x) for x in sys.argv[sys.argv.index("--only") + 1].split(",")}
        muts = [m for i, m in enumerate(muts, 1) if i in keep]
    shutil.rmtree(W, ignore_errors=True)
    base = os.path.join(W, "base")
    copy_app(base)
    v, why, _ = run(os.path.join(base, "src"))
    print("baseline (unmutated copy): %s %s" % ("every check passed" if v == "SURVIVED" else v, why))
    if v != "SURVIVED":
        print("BASELINE DOES NOT PASS: nothing judged")
        sys.exit(2)
    n = {"KILLED": 0, "SURVIVED": 0, "BROKEN": 0}
    for i, (label, f, pairs) in enumerate(muts, 1):
        d = os.path.join(W, "m")
        shutil.rmtree(d, ignore_errors=True)
        shutil.copytree(base, d)
        err = plant(f, pairs, d)
        if err:
            v, why, fl = "BROKEN", "did not plant: " + err, []
        else:
            v, why, fl = run(os.path.join(d, "src"))
        n[v] += 1
        print("%2d %-8s %s%s" % (i, v, label, (" (" + why + ")") if why else ""), flush=True)
        for ln in fl[:3]:
            print("      " + ln[:150])
    print("planted %d: killed %d, survived %d, broken %d" % (len(muts), n["KILLED"], n["SURVIVED"], n["BROKEN"]))
    sys.exit(0 if n["SURVIVED"] == 0 and n["BROKEN"] == 0 else 1)


main()
