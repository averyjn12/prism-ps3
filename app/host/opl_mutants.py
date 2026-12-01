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
    ("pin: gxemu's sha256 one digit off", "src/opl_core.c", [('"37af2057e0f95b3d6362', '"37af2057e0f95b3d6363')]),
    ("pin: the opl3c gxemu build pinned", "src/opl_core.c",
     [('"37af2057e0f95b3d63629313fe1c70b2c97a2fd00c65f1d4ec2e668f183cda6d"', '"fb30390f829ae70b0b641523615b17b8b01f8167ef4e77df5e4188df40e7a453"')]),
    ("pin: 0.86's gxemu build (opl3e) pinned", "src/opl_core.c",
     [('"37af2057e0f95b3d63629313fe1c70b2c97a2fd00c65f1d4ec2e668f183cda6d"', '"5ecf33baf7fbe8737a1760fdf21196a3d126aee82140d8995a0414c97f416960"')]),
    ("pin: the carrier's sha256 one digit off", "src/opl_core.h", [('"d00465287d898c2c34dc', '"d00465287d898c2c34dd')]),
    ("pin: 0.86's carrier pinned", "src/opl_core.h",
     [('"d00465287d898c2c34dcc00723ec2e13641cc602557a588625e62b6fb1a923de"', '"61cdc7d2bf6b976e0e95b63b0407587d108cf16fbb29c913be0c761ae13439f0"')]),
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
    # the entry (0.87, G12: ONE "OPL", shown when a card holds a game OPL lists)
    ("entries: shown with no OPL game (lun -1)", "src/opl_core.c", [("(emu != OPL_GX && emu != OPL_HW) || lun < 0 || lun > 2", "(emu != OPL_GX && emu != OPL_HW) || lun > 2")]),
    ("entries: on netemu too", "src/opl_core.c", [("(emu != OPL_GX && emu != OPL_HW) || lun < 0", "lun < 0")]),
    ("entries: past the end of a full list", "src/opl_core.c", [("|| lun > 2 || n >= max)", "|| lun > 2)")]),
    ("entries: 0.86's per-card name", "src/opl_core.c", [('snprintf(g->name, sizeof g->name, "OPL");', 'snprintf(g->name, sizeof g->name, "OPL (SD card)");')]),
    ("entries: 0.86's CECHA/CECHB note back", "src/opl_core.c",
     [('snprintf(g->name, sizeof g->name, "OPL");', 'snprintf(g->name, sizeof g->name, "%s", emu == OPL_HW ? "OPL, untested on CECHA/CECHB" : "OPL");')]),
    ("entries: the carrier's own path", "src/opl_core.c", [("snprintf(g->path, sizeof g->path, OPL_PATH_FMT, lun);", 'snprintf(g->path, sizeof g->path, "%s", OPL_ISO);')]),
    ("entries: the LUN one off", "src/opl_core.c", [("snprintf(g->path, sizeof g->path, OPL_PATH_FMT, lun);", "snprintf(g->path, sizeof g->path, OPL_PATH_FMT, lun + 1);")]),
    ("entries: any game with such a path taken for one", "src/opl_core.c", [("\tif (g->kind != KIND_OPL || strncmp(p,", "\tif (strncmp(p,")]),
    ("entries: games.c never adds it", "src/games.c",
     [("\tn_games[P_PS2] = opl_add_entry(games[P_PS2], n_games[P_PS2], MAX_GAMES, opl_emu_offered(), OPL_ISO_SIZE, opl_lun);", "\t(void)0;")]),
    ("entries: games.c adds it for the SD card always", "src/games.c", [("OPL_ISO_SIZE, opl_lun);", "OPL_ISO_SIZE, 1);")]),
    ("games.c: opl_lun not cleared at a new scan", "src/games.c", [("\topl_lun = -1;\n", "")]),
    ("games.c: the LAST card holding a game", "src/games.c", [("\t\tif (opl_lun < 0 && opl_card_holds_game(d, lg))", "\t\tif (opl_card_holds_game(d, lg))")]),
    ("games.c: the check before the card's games (their catalogue overwritten)", "src/games.c",
     [("\t\tif (opl_lun < 0 && opl_card_holds_game(d, lg))\n\t\t\topl_lun = d;\t/* 0.87: after this slot's games, which used lr_fs_list's catalogue */\n", ""),
      ("\t\tcard_read_mask |= 1 << d;\n\t\tn = lr_fs_list();", "\t\tcard_read_mask |= 1 << d;\n\t\tif (opl_lun < 0 && opl_card_holds_game(d, lg))\n\t\t\topl_lun = d;\n\t\tn = lr_fs_list();")]),
    ("games.c: judged on the games list (lr_fs_list), not OPL's folders", "src/games.c", [("\tint n = lr_fs_list_opl(), k, hit = 0;", "\tint n = lr_fs_list(), k, hit = 0;")]),
    ("games.c: every file in OPL's folders counted (no rule)", "src/games.c", [("\t\thit = opl_file_listed(nm, NULL, rd_card);", "\t\thit = 1;")]),
    ("games.c: the carrier counts as a game", "src/games.c", [("\t\tif (opl_is_carrier(nm) || lr_fs_cat_open(", "\t\tif (lr_fs_cat_open(")]),
    # the rule (0.87: the fork's isValidIsoName / scanForISO / ps2cnf.c / GetStartupExecName / isofs ProbeZISO)
    ("rule: old-format names opened too", "src/opl_core.c", [("\tif (f == OPL_FMT_OLD)\n\t\treturn 1;\t/* listed unopened */\n", "")]),
    ("rule: .zso not an OPL type", "src/opl_core.c", [(' && !ext_is(name + len - 4, ".zso")', "")]),
    ("rule: the name limit 161", "src/opl_core.h", [("#define OPL_NAME_MAX\t160", "#define OPL_NAME_MAX\t161")]),
    ("rule: old format by '_' at 4 alone", "src/opl_core.c", [("name[4] == '_' && name[8] == '.' && name[11] == '.'", "name[4] == '_'")]),
    ("rule: the extension's case as written", "src/opl_core.c", [("\t\tif (lower((unsigned char)x[i]) != e[i])", "\t\tif (x[i] != e[i])")]),
    ("rule: the BOOT2 key in any case", "src/opl_core.c", [("\t\tif (*p != *key)\n\t\t\treturn NULL;", "\t\tif (lower((unsigned char)*p) != lower((unsigned char)*key))\n\t\t\treturn NULL;")]),
    ("rule: a PS1 BOOT line accepted", "src/opl_core.c", [('cnf_token(start, end, "BOOT2")', 'cnf_token(start, end, "BOOT")')]),
    ("rule: no ':' needed", "src/opl_core.c", [("\tfor (p = key; *p != ':'; p++)\n\t\tif (!*p)\n\t\t\treturn 0;\n", "\tp = key - 1;\n")]),
    ("rule: an empty start name allowed", "src/opl_core.c", [("\treturn *p && *p != ';';", "\treturn 1;")]),
    ("rule: 1024 bytes of SYSTEM.CNF read", "src/opl_core.c", [("\tint size = n < OPL_CNF_MAX - 1 ? n : OPL_CNF_MAX - 1, i;", "\tint size = n < OPL_CNF_MAX ? n : OPL_CNF_MAX, i;"),
                                                              ("\tchar b[OPL_CNF_MAX], key", "\tchar b[OPL_CNF_MAX + 1], key")]),
    ("rule: a tab is not white space", "src/opl_core.c", [("(c >= '\\t' && c <= '\\r')", "(c >= '\\n' && c <= '\\r')")]),
    ("rule: the raw header ignored (2048 always)", "src/opl_core.c", [("\thdr = opl_raw_hdr(h);", "\thdr = 0;")]),
    ("rule: raw modes swapped (mode 1 at +24)", "src/opl_core.c", [("\treturn s[15] == 1 ? 16 : 24;", "\treturn s[15] == 1 ? 24 : 16;")]),
    ("rule: a ZISO image needs a volume", "src/opl_core.c", [('\tif (!memcmp(h, "ZISO", 4))\n\t\treturn 1;', "\t(void)0;")]),
    ("rule: every layout tried (disc_id's way, not OPL's)", "src/opl_core.c",
     [("\tn = disc_cnf(ctx, rd, hdr ? 2352 : 2048, hdr, cnf, sizeof cnf);",
       "\tn = disc_cnf(ctx, rd, 2048, 0, cnf, sizeof cnf);\n\tif (n == -1)\n\t\tn = disc_cnf(ctx, rd, 2352, 24, cnf, sizeof cnf);\n\tif (n == -1)\n\t\tn = disc_cnf(ctx, rd, 2352, 16, cnf, sizeof cnf);\n\t(void)hdr;")]),
    ("rule: the raw header's sync bytes not checked", "src/opl_core.c", [("\tfor (i = 1; i < 11; i++)\n\t\tif (s[i] != 0xFF)", "\tfor (i = 1; i < 1; i++)\n\t\tif (s[i] != 0xFF)")]),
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
     [('        if [ "$WANT_O" = "$X" ] || [ "$HAVE_O" = "$X" ]; then echo "lr_opl_${V}_$T: that is a superseded build ($s): refused"; exit 1; fi\n', "")]),
    ("build_app.sh: 0.86.1's opl3f A01 build not refused", "build_app.sh", [('    [ "$T" = hw ] && SUPERS="$SUPERS lr_opl_3f_hw"\n', "")]),
    ("build_app.sh: the ship set's SHA256SUMS not read", "build_app.sh",
     [('    grep -q "^$HAVE_O .*lr_opl_${V}_$T.bin" "$OPL_SHIP/SHA256SUMS" || { echo "the ship set\'s SHA256SUMS does not list lr_opl_${V}_$T.bin as $HAVE_O"; exit 1; }\n', "")]),
    # 0.87: the A01 helper (G12)
    ("build_app.sh: the A01 helper back to 0.86.1's opl3f", "build_app.sh",
     [('for k in "g5:gx:4n" "hw:hw:4"; do', 'for k in "g5:gx:4n" "hw:hw:3f"; do'), ('opl/carrier/out/release_087}', 'opl/carrier/out/release_087_a01}')]),
    ("opl_core.c: the A01 pin back to 0.86.1's opl3f", "src/opl_core.c",
     [('"dd6e20b1fa216f525624c0e818adde23e9e8fca10e0427d99f03123a72892c98"', '"6280d1516c291da8b85bdcde24c899e22951167d1a5661cf354158ec99c6f254"')]),
    ("opl_core.c: the A01 pin back to the 0.86 opl3e", "src/opl_core.c",
     [('"dd6e20b1fa216f525624c0e818adde23e9e8fca10e0427d99f03123a72892c98"', '"f27a496c9fd6cc87e5ee49f701b82cecb96dc2934f8b5dce96a9c3fee792ab13"')]),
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
        # 0.87: the second judge, the fork's own rule code against the copy's port (host/opl_rule_diff.sh)
        d = subprocess.run(["bash", os.path.join(HERE, "opl_rule_diff.sh"), "20000"], capture_output=True, text=True,
                           env=dict(os.environ, OPL_RULE_SRC=src), timeout=900)
        last = (d.stdout.strip().split("\n") or [""])[-1]
        if d.returncode == 1 and "different" in last:
            return "KILLED", "by the fork diff: " + last, [ln for ln in d.stdout.split("\n") if ln.startswith("DIFF")]
        if d.returncode == 0 and "0 different" in last:
            return "SURVIVED", "", []
        return "BROKEN", "the fork diff: exit %d %s" % (d.returncode, last[:120]), []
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
