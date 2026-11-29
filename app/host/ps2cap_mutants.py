"""0.86: planted faults for host/ps2cap_test.py, in WSL:

    python3 host/ps2cap_mutants.py [--holdout FILE.json] [--only N,M]

Each mutant is one planted fault in a COPY of src/ (a text replacement that must match exactly once, or the mutant is
BROKEN: it did not plant). The suite then runs on the copy (--src). A mutant counts as KILLED only on the suite's own
FAIL lines (exit 1 with at least one FAIL line); a build error, a crash or a missing summary (exit 2) is BROKEN, never a
kill; exit 0 is a SURVIVOR. The unmutated copy runs first and must pass every check, or nothing is judged.
--holdout runs a list of [label, file, [[old, new], ...]] written by someone who had not read the checks."""
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.normpath(os.path.join(HERE, "..", "src"))
W = "/tmp/prism_ps2cap_mut"

MUTANTS = [
    # the spec's six
    ("rebuild table: 0x224 and 0x225 swapped", "ps2cap_core.c",
     [("{ 0x224, 1,     0x829, 1 },", "{ 0x224, 1,     0x828, 1 },"), ("{ 0x225, 1,     0x828, 1 },", "{ 0x225, 1,     0x829, 1 },")]),
    ("per-launch reset skipped", "ps2cap.c", [("\tps2cap_reset(blk, sec);\n", "\t(void)sec;\n")]),
    ("'P' not written", "ps2cap.c", [("p = file_put(0, 'P');", "p = 0;")]),
    ("syscall 379 called with no capture", "ps2cap.c",
     [("\tif (!load(\"send\", blk, &kind))\n\t\treturn PS2CAP_NOT_SENT;", "\tif (!load(\"send\", blk, &kind))\n\t\tkind = 0;")]),
    ("validation accepts anything (the 18:54 capture too)", "ps2cap_core.c", [("\treturn k;\n}\n\nvoid ps2cap_reset", "\treturn 0;\n}\n\nvoid ps2cap_reset")]),
    ("logcopy takes prism_block.bin", "logcopy.c",
     [('!(ends(e[i].name, ".log") || ends(e[i].name, ".cfg"))', '!(ends(e[i].name, ".log") || ends(e[i].name, ".cfg") || ends(e[i].name, ".bin"))')]),
    # more of the same kind
    ("validation: the network checks dropped", "ps2cap_core.c", [("\tif (lv->net_ok)\n\t{", "\tif (0)\n\t{")]),
    ("validation: the slot checks dropped", "ps2cap_core.c", [("\tfor (s = 0; s < 2; s++)", "\tfor (s = 0; s < 0; s++)")]),
    ("validation: net-missing dropped", "ps2cap_core.c", [("\t\t\twarn(failed, n, \"net-missing\");", "\t\t\t(void)0;")]),
    # 11-29: live-settings mismatches are warnings; the structural range checks refuse
    ("validation: a live mismatch refuses again (warning counted)", "ps2cap_core.c",
     [("\t\twarn(failed, n, \"language\");", "\t\tfail(failed, n, &k, \"language\");")]),
    ("validation: the net device range check dropped", "ps2cap_core.c", [("\tif (blk[0x31] > 1)", "\tif (0)")]),
    ("validation: the IP mode range check dropped", "ps2cap_core.c", [("\tif (blk[0x3AE] > 2)", "\tif (0)")]),
    ("validation: the language check dropped", "ps2cap_core.c", [("\telse if (blk[0x2D] != (u8)lv->lang)", "\telse if (0)")]),
    ("validation: the time zone on its low byte only", "ps2cap_core.c",
     [("\telse if ((s16)((blk[0x2E] << 8) | blk[0x2F]) != (s16)lv->tz)", "\telse if (blk[0x2F] != (u8)lv->tz)")]),
    ("validation: the product check dropped", "ps2cap_core.c", [("\tif (!(blk[0x08] | blk[0x09]))", "\tif (0)")]),
    ("validation: any slot name is a file", "ps2cap_core.c", [("\tif (!vmc || !vmc(name))", "\tif (0)")]),
    ("validation: the printable test dropped", "ps2cap_core.c",
     [("\tfor (i = 0; i < end; i++)\n\t\tif (f[i] < 0x20 || f[i] > 0x7E)\n\t\t\treturn \"not-printable\";", "\t(void)0;")]),
    ("rebuild: the language read from the top of its word", "ps2cap_core.c", [("{ 0x02D, 1,     0x078, 4 }", "{ 0x02D, 1,     0x078, 1 }")]),
    ("kind 2: ps2_emu's block-received guard not tested", "ps2cap_core.c", [("\t\tif (!(be64(pay + 0x10) & 2) || !be64(pay + 0x40))", "\t\tif (0)")]),
    ("reset: the clock not refreshed", "ps2cap_core.c",
     [("\tfor (i = 0; i < 8; i++)\n\t\tblk[i] = (u8)(now_s >> (56 - 8 * i));\n\tblk[0x0B] = 0;", "\t(void)now_s;\n\t(void)i;\n\tblk[0x0B] = 0;")]),
    ("reset: +0x4D0..+0x4D7 kept", "ps2cap_core.c", [("\tmemset(blk + 0x4D0, 0, 8);", "\t(void)0;")]),
    ("reset: 16 bytes at +0x4D0 (the release-target flag lost)", "ps2cap_core.c", [("\tmemset(blk + 0x4D0, 0, 8);", "\tmemset(blk + 0x4D0, 0, 16);")]),
    ("start-up: a missing file is not made", "ps2cap.c", [("if (!there || st.st_size != PS2CAP_FILE_SZ)", "if (there && st.st_size != PS2CAP_FILE_SZ)")]),
    ("start-up: a wrong-size file is kept", "ps2cap.c", [("if (!there || st.st_size != PS2CAP_FILE_SZ)", "if (!there)")]),
    ("'P' cleared although 379 returned 0", "ps2cap.c", [("\tif (r != 0)\n\t{\n\t\t/* refused", "\tif (1)\n\t{\n\t\t/* refused")]),
    ("'P' left set after a refused 379", "ps2cap.c", [("\t\tp = file_put(0, 0);", "\t\tp = 0;")]),
    ("ready() writes 'P'", "ps2cap.c", [("\treturn load(\"check\", blk, &kind);", "\tfile_put(0, 'P');\n\treturn load(\"check\", blk, &kind);")]),
    ("the turnoff file not deleted", "ps2cap.c", [("\tsysFsUnlink(PS2CAP_TURNOFF);", "\t(void)0;")]),
    ("syscall 379 with another op", "ps2cap.c", [("ps2cap_sys_shutdown(0x8202,", "ps2cap_sys_shutdown(0x8201,")]),
    ("a slot name in the log", "ps2cap.c",
     [('plog("%s: kind %d, netCtl %s: %s%s", who, *kind,', 'plog("%s: kind %d %.16s, netCtl %s: %s%s", who, *kind, (const char *)blk + 0x11E,')]),
    ("the block itself in the record", "ps2cap.c", [("\tps2cap_rows(blk, (u8 (*)[32])(sent_rec + 80));", "\tmemcpy(sent_rec + 80, blk, PS2CAP_BLK_SZ);")]),
    ("echo: the record kept after its line", "ps2cap.c", [("\tsysFsUnlink(PS2CAP_SENT);\t/* one line, once */", "\t/* kept */")]),
    ("echo: always 'the same'", "ps2cap.c",
     [("\tif (!memcmp(h, sent_rec + 48, 32))\n\t{\n\t\tplog(\"echo: kind %d, the same", "\tif (1)\n\t{\n\t\tplog(\"echo: kind %d, the same")]),
    ("the template compiled back in", "launch.c", [('#include "ps2cap.h"', '#include "ps2cap.h"\n#include "ps2_block.h"')]),
    # 0.86: the OPL start's send (ps2cap_send_opl): byte 0 and the record are never touched
    ("OPL send: 'P' written", "ps2cap.c",
     [("\t(void)sysFsUnlink(PS2CAP_TURNOFF);\t/* why: ps2cap_send() */", "\t(void)sysFsUnlink(PS2CAP_TURNOFF);\n\tfile_put(0, 'P');")]),
    ("OPL send: byte 0 cleared after a refused 379", "ps2cap.c",
     [('\t\tplog("send-opl: syscall 379 refused (0x%08x); byte 0 left as it was", (u32)rc);', "\t\tfile_put(0, 0);")]),
    ("OPL send: a record made", "ps2cap.c", [("\tps2cap_reset(ob, now);", "\tps2cap_reset(ob, now);\n\tsent_write(k, ob);")]),
    ("OPL send: sent with no capture", "ps2cap.c",
     [('\tif (!load("send-opl", ob, &k))\n\t\treturn PS2CAP_NOT_SENT;', '\tif (!load("send-opl", ob, &k))\n\t\tk = 0;')]),
    ("OPL send: the per-launch reset skipped", "ps2cap.c", [("\tps2cap_reset(ob, now);", "\t(void)now;")]),
    ("OPL send: the turnoff file kept", "ps2cap.c", [("\t(void)sysFsUnlink(PS2CAP_TURNOFF);", "\t(void)0;")]),
    ("OPL send is the normal send ('P' and the record)", "ps2cap.c",
     [('\tif (!load("send-opl", ob, &k))', '\treturn ps2cap_send();\n\tif (!load("send-opl", ob, &k))')]),
    ("OPL send: syscall 379 with another op", "ps2cap.c", [("ps2cap_sys_shutdown(0x8202 /*", "ps2cap_sys_shutdown(0x8201 /*")]),
    ("OPL send: no clock check", "ps2cap.c", [("\tif (ps2cap_sys_time(&now) != 0 || !now)", "\tif (0)")]),
]


def run(label, src):
    env = dict(os.environ, PS2CAP_W=os.path.join(W, "w"))
    try:
        r = subprocess.run(["python3", os.path.join(HERE, "ps2cap_test.py"), "--src", src], capture_output=True, text=True, env=env, timeout=600)
    except subprocess.TimeoutExpired:
        return "BROKEN", "timed out", []
    out = r.stdout.split("\n")
    fl = [ln for ln in out if ln.startswith("FAIL ")]
    summ = any(ln.startswith("ps2cap suite: ") for ln in out)
    if r.returncode == 1 and fl and summ:
        return "KILLED", "%d FAIL line(s)" % len(fl), fl
    if r.returncode == 0 and summ and not fl:
        return "SURVIVED", "", []
    br = [ln for ln in out if ln.startswith("BROKEN")]
    return "BROKEN", "exit %d%s" % (r.returncode, (": " + br[0][:160]) if br else ""), []


def plant(muts_file, pairs, dst):
    p = os.path.join(dst, muts_file)
    t = open(p, newline="").read()
    for old, new in pairs:
        if t.count(old) != 1:
            return "the text to replace occurs %d times in %s" % (t.count(old), muts_file)
        t = t.replace(old, new)
    open(p, "w", newline="").write(t)
    return None


def main():
    muts = MUTANTS
    if "--holdout" in sys.argv:
        muts = [(m[0], m[1], [tuple(x) for x in m[2]]) for m in json.load(open(sys.argv[sys.argv.index("--holdout") + 1]))]
    if "--only" in sys.argv:
        keep = {int(x) for x in sys.argv[sys.argv.index("--only") + 1].split(",")}
        muts = [m for i, m in enumerate(muts, 1) if i in keep]
    shutil.rmtree(W, ignore_errors=True)
    base = os.path.join(W, "src_base")
    shutil.copytree(SRC, base, ignore=shutil.ignore_patterns("shaders"))
    v, why, _ = run("baseline", base)
    print("baseline (unmutated copy): %s %s" % ("every check passed" if v == "SURVIVED" else v, why))
    if v != "SURVIVED":
        print("BASELINE DOES NOT PASS: nothing judged")
        sys.exit(2)
    n = {"KILLED": 0, "SURVIVED": 0, "BROKEN": 0}
    for i, (label, f, pairs) in enumerate(muts, 1):
        d = os.path.join(W, "src_m")
        shutil.rmtree(d, ignore_errors=True)
        shutil.copytree(base, d)
        err = plant(f, pairs, d)
        if err:
            v, why, fl = "BROKEN", "did not plant: " + err, []
        else:
            v, why, fl = run(label, d)
        n[v] += 1
        print("%2d %-8s %s%s" % (i, v, label, (" (" + why + ")") if why else ""), flush=True)
        for ln in fl[:3]:
            print("      " + ln[:150])
    print("planted %d: killed %d, survived %d, broken %d" % (len(muts), n["KILLED"], n["SURVIVED"], n["BROKEN"]))
    sys.exit(0 if n["SURVIVED"] == 0 and n["BROKEN"] == 0 else 1)


main()
