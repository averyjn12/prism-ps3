"""Prism on non-BC consoles: planted bugs in lr/app_ne/src, each run against the host tests (ne_test.sh, ne_launch_test.sh).
a session's conditions (12-03): the clean baseline first, and abort unless it passes; a KILL counts only on a test's own
FAIL (exit 1); a build or run that breaks (exit 3, or anything else) is BROKEN, never a kill.
usage: python ne_mutants.py [ID ...]"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.dirname(HERE), "src")
WSL_HOST = "/path/to/PS3 software/lr/app_ne/host"

# (id, file, old, new, why). Each old must occur exactly once.
MUTANTS = [
    ("P1", "ne_gate.c", "\tif (family != 3)\n\t\treturn NE_ROUTE_NATIVE;", "\tif (family == 3)\n\t\treturn NE_ROUTE_NATIVE;",
     "the non-BC gate inverted (a session): a BC console takes the netemu route"),
    ("P2", "ne_gate.c", "\tif (!installed)\n", "\tif (0)\n", "the installed check skipped (a session), in the gate"),
    ("P3", "launch.c", "chk.ne == NE_INSTALLED, g->kind, g->where, NULL) == NE_ROUTE_NE)",
     "1, g->kind, g->where, NULL) == NE_ROUTE_NE)", "the installed check skipped (a session), in launch.c"),
    ("P4", "ne_install.c", "\tif (o->write(NE_BLIND_NEW, data, n) || !same(o, NE_BLIND_NEW, data, n))",
     "\tif (o->write(NE_BLIND_NEW, data, n))", "a swap that does not verify before replacing the flash file (a session)"),
    ("P5", "ne_install.c", "\tif (k == NE_STOCK || k == NE_INSTALLED || k == NE_OLDER)\n\t{\n\t\t/* the flash file is a good one",
     "\tif (1)\n\t{\n\t\t/* the flash file is a good one", "ne_recover never restores a missing / bad flash file"),
    ("P6", "ne_cfg.c", "\treturn (int)strlen(s) <= max ? 0 : -2;", "\treturn 0;", "a carrier too long for the module, not refused"),
    ("P7", "ne_install.c", "\tif (k == NE_UNKNOWN)\n\t{\n\t\tfree(flash);", "\tif (0)\n\t{\n\t\tfree(flash);",
     "Install over a netemu that is not one Prism knows"),
    ("P8", "launch.c", "\tif (usb && !g->exfat && sysFsStat(g->path, &st) != 0)", "\tif (0)",
     "a USB game no longer on the drive is mounted anyway"),
    ("P9", "ne_install.c", "\tif (k == NE_STOCK && kind_of(o, NE_BACKUP, NULL, NULL) != NE_STOCK)", "\tif (0)",
     "Install from the original keeps no copy of it (Remove has nothing to put back)"),
    ("P10", "launch.c", "chk.ne == NE_INSTALLED, g->kind, g->where, NULL) == NE_ROUTE_NE)",
     "chk.ne >= NE_INSTALLED, g->kind, g->where, NULL) == NE_ROUTE_NE)",
     "an older NE build (a session) taken as installed: Prism starts games its module may not understand"),
    ("P11", "ne_install.c", "\t\tif (!strcmp(hex, p->older[i]))\n\t\t\treturn NE_OLDER;",
     "\t\tif (!strcmp(hex, p->older[i]))\n\t\t\treturn NE_INSTALLED;", "an older NE build reported as this Prism's"),
    # 12-03, the slim run
    ("P12", "ne_cfg.c", "\\nwait=%d\\ntest=0\\n%s%s%s%s\"", "\\nwait=%d\\n%s%s%s%s\"",
     "the module's speed test left on (every USB start quit with 80028F17 on the slim)"),
    ("P13", "launch.c", "\tsysFsUnlink(NE_BENCH_MARK);", "\t;", "a bench marker left on the disk is not deleted"),
    ("P14", "ne_direct_core.c", "\tps2cap_reset(blk, now_s);\n", "",
     "the kept block sent without the per-launch reset (Cobra would not convert it)"),
    ("P15", "ne_direct_core.c", "\tif (file[0x0B] != 3 || memcmp(file + 0x0C, \"--COBRA--\", 10) || file[0x4D0] != 8 || file[0x4D7] != 6)\n\t\treturn -1;\n",
     "", "a file that is not Cobra's netemu conversion taken as a start block"),
    ("P16", "launch.c", "\tif (ne_direct_ready())\n\t{", "\tif (0)\n\t{", "the direct start never used (always the XMB route)"),
    ("P17", "launch.c", "\tsp->ps2 = 0;\n\tsp->self[0] = 0;\t/* quit to the XMB: webMAN presses the disc */",
     "\tsp->self[0] = 0;\t/* quit to the XMB: webMAN presses the disc */", "the XMB fallback still asking for a hand-over"),
    ("P18", "ne_direct.h", "#define NE_DIRECT_ARGS\t\t0x40", "#define NE_DIRECT_ARGS\t\t0x4F0",
     "the BC size (0x4F0) sent with 0x8204, not Cobra's 0x40"),
    # 12-03, test3 on the slim: netemu rewrites Cobra's file during a run; the NE module (ne19) copies it at init
    ("P19", "ne_direct.c", "sysFsOpen(NE_BOOTCOPY, SYS_O_RDONLY", "sysFsOpen(NE_BOOTPARAM, SYS_O_RDONLY",
     "Cobra's file read (rewritten by every run) instead of the module's copy"),
    ("P20", "launch.c", "\tne_direct_prepare();\t/* 12-03", "\t;\t/* 12-03",
     "the copy file never made, so the module has nowhere to copy and every start goes through the XMB"),
    ("P21", "ne_direct.c", "if (sysFsStat(NE_BOOTCOPY, &st) == 0 && st.st_size == NE_BOOTPARAM_SZ)",
     "if (0)", "prepare wipes the module's copy at every start (never a direct start)"),
    ("P22", "ne_direct.c", "\t\tsysFsChmod(NE_BOOTCOPY, 0600);", "\t\t;",
     "the copy file (it will hold the Wi-Fi key and pad pairings) left readable by anyone"),
    # 12-03, a session's review: the wait after a direct-start send had no time limit (power button if lv2 stays up)
    ("P23", "ne_direct.c", "\tfor (ms = 0; ms < NE_DIRECT_WAIT_MS; ms += 100)", "\tfor (ms = 0; ; ms += 100)",
     "the wait after the send has no time limit again (Prism hangs if lv2 takes the call and stays up)"),
    ("P24", "ne_direct.h", "#define NE_DIRECT_WAIT_MS\t15000", "#define NE_DIRECT_WAIT_MS\t0",
     "no wait at all: the XMB route starts while lv2 may still be going down"),
    ("P25", "ne_direct.c", "\tdlog(\"send: lv2 took the call but did not go down", "\tif (0) dlog(\"send: lv2 took the call but did not go down",
     "the time-out is not logged (no trace of why the start went to the XMB)"),
]


def run_tests(src):
    """-> (verdict, tail): PASS / FAIL / BROKEN from the two host scripts on the tree src"""
    wsrc = "/mnt/" + src[0].lower() + src[2:].replace("\\", "/")
    worst, tail = "PASS", ""
    for sh in ("ne_test.sh", "ne_launch_test.sh"):
        r = subprocess.run(["wsl", "-d", "PSBBN", "--", "bash", WSL_HOST + "/" + sh, wsrc], capture_output=True, text=True,
                           env=dict(os.environ, MSYS_NO_PATHCONV="1"))
        if r.returncode == 1:
            v = "FAIL"
            tail += "".join(l + "\n" for l in r.stdout.splitlines() if l.startswith("FAIL"))[:300]
        elif r.returncode == 0:
            v = "PASS"
        else:
            v = "BROKEN"
            tail += r.stdout[-300:]
        worst = "BROKEN" if "BROKEN" in (worst, v) else "FAIL" if "FAIL" in (worst, v) else "PASS"
    return worst, tail


def tree():
    d = tempfile.mkdtemp(prefix="ne_mut_", dir=os.path.dirname(HERE))
    shutil.copytree(SRC, os.path.join(d, "src"))
    return d


def main(ids):
    d = tree()
    v, tail = run_tests(os.path.join(d, "src"))
    shutil.rmtree(d)
    print("baseline: %s" % v, flush=True)
    if v != "PASS":
        print(tail)
        sys.exit("ABORT: the clean tree does not pass")
    res = {}
    for mid, f, old, new, why in MUTANTS:
        if ids and mid not in ids:
            continue
        d = tree()
        p = os.path.join(d, "src", f)
        s = open(p, encoding="latin1").read()
        n = s.count(old)
        if n != 1:
            print("%s  BROKEN  the pattern occurs %d times in %s" % (mid, n, f), flush=True)
            res[mid] = "BROKEN"
            shutil.rmtree(d)
            continue
        open(p, "w", encoding="latin1", newline="").write(s.replace(old, new))
        v, tail = run_tests(os.path.join(d, "src"))
        shutil.rmtree(d)
        res[mid] = "KILLED" if v == "FAIL" else "SURVIVED" if v == "PASS" else "BROKEN"
        print("%s  %-8s %s\n      %s" % (mid, res[mid], why, tail.strip().split("\n")[0][:200] if tail.strip() else ""), flush=True)
    k = sum(1 for v in res.values() if v == "KILLED")
    print("%d/%d killed; %s" % (k, len(res), {m: v for m, v in res.items() if v != "KILLED"}))
    return 0 if k == len(res) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
