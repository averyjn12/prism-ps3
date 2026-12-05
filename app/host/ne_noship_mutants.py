"""0.90 (Bananafuzzbuddy 12-04): planted bugs for the no-SELF Prism (ne_noship_test.c), each run against host/ne_test.sh. ne_mutants.py's
rules: the clean baseline first, abort unless it passes; a KILL only on the test's own FAIL (exit 1); anything else BROKEN.
usage: python ne_noship_mutants.py"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.dirname(HERE), "src")
WSL_HOST = "/path/to/PS3 software/lr/app/host"

MUTANTS = [
    ("Q1", "ne_gate.c", "\t\treturn ship ? NE_ROW_INSTALL : NE_ROW_ABSENT;", "\t\treturn NE_ROW_INSTALL;",
     "Install offered with no SELF packed"),
    ("Q2", "ne_gate.c", "\t\treturn ship ? NE_ROW_UPDATE : NE_ROW_REMOVE;", "\t\treturn ship ? NE_ROW_UPDATE : NE_ROW_NONE;",
     "an older NE in flash, no SELF: Remove not offered (a tester cannot go back to stock)"),
    ("Q3", "ne_gate.c", "\tif (ne == NE_INSTALLED)\n\t\treturn NE_ROW_REMOVE;", "\tif (ne == NE_INSTALLED)\n\t\treturn ship ? NE_ROW_REMOVE : NE_ROW_NONE;",
     "Remove gated on the SELF being packed"),
    ("Q4", "ne_prism.c", "\tif (p_read(NE_SRC_SELF, &self, &sn))\n\t{", "\tif (p_read(NE_SRC_SELF, &self, &sn) && 0)\n\t{",
     "Install goes on with no SELF (to the flash swap)"),
]


def run(src):
    wsrc = "/mnt/" + src[0].lower() + src[2:].replace("\\", "/")
    r = subprocess.run(["wsl", "-d", "PSBBN", "--", "bash", WSL_HOST + "/ne_test.sh", wsrc], capture_output=True, text=True,
                       env=dict(os.environ, MSYS_NO_PATHCONV="1"))
    v = "FAIL" if r.returncode == 1 else "PASS" if r.returncode == 0 else "BROKEN"
    return v, "".join(l + "\n" for l in r.stdout.splitlines() if l.startswith(("FAIL", "BROKEN")))[:240]


def tree():
    d = tempfile.mkdtemp(prefix="ne_noship_mut_", dir=os.path.dirname(HERE))
    shutil.copytree(SRC, os.path.join(d, "src"))
    return d


def main():
    d = tree()
    v, t = run(os.path.join(d, "src"))
    shutil.rmtree(d)
    print("baseline: %s" % v, flush=True)
    if v != "PASS":
        sys.exit("ABORT: the clean tree does not pass\n" + t)
    res = {}
    for mid, f, old, new, why in MUTANTS:
        d = tree()
        p = os.path.join(d, "src", f)
        s = open(p, encoding="latin1").read()
        if s.count(old) != 1:
            res[mid] = "BROKEN"
            print("%s  BROKEN  pattern count %d" % (mid, s.count(old)))
            shutil.rmtree(d)
            continue
        open(p, "w", encoding="latin1", newline="").write(s.replace(old, new))
        v, t = run(os.path.join(d, "src"))
        shutil.rmtree(d)
        res[mid] = "KILLED" if v == "FAIL" else "SURVIVED" if v == "PASS" else "BROKEN"
        print("%s  %-8s %s\n      %s" % (mid, res[mid], why, t.strip().split("\n")[0][:200]), flush=True)
    k = sum(1 for v in res.values() if v == "KILLED")
    print("%d/%d killed; %s" % (k, len(res), {m: v for m, v in res.items() if v != "KILLED"}))
    return 0 if k == len(res) else 1


if __name__ == "__main__":
    sys.exit(main())
