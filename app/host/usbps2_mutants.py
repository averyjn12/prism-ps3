"""0.87: plant one bug at a time in src/usbps2.c and run host/usbps2_test.sh on each (USBPS2=<mutant>), in WSL:
  python3 host/usbps2_mutants.py
A kill is the suite's own FAIL verdict (exit 1). A build that fails or a script that ends BROKEN (exit 2) is BROKEN,
never a kill. The unmutated file runs first; the run stops unless it passes."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "..", "src", "usbps2.c")
W = "/tmp/usbps2_mut"
os.makedirs(W, exist_ok=True)
orig = open(SRC, encoding="utf-8").read()

MUT = [
    ("CD folder misspelt", '{ "PS2ISO", "DVD", "CD" }', '{ "PS2ISO", "DVD", "CDX" }'),
    ("hidden names listed", "!name[0] || name[0] == '.' ||", "!name[0] ||"),
    ("empty files listed", "if (!name || is_dir || !size ||", "if (!name || is_dir ||"),
    ("folders listed", "if (!name || is_dir || !size ||", "if (!name || !size ||"),
    (".bin not listed", 'return ends_ci(name, ".iso") || ends_ci(name, ".bin");', 'return ends_ci(name, ".iso");'),
    ("extension case-sensitive", "if (lower((unsigned char)s[n - m + i]) != lower((unsigned char)e[i]))", "if (s[n - m + i] != e[i])"),
    ("port 8 accepted by make", "if (port < 0 || port > 7 ||", "if (port < 0 || port > 8 ||"),
    ("a cut path accepted", "if (r < 0 || r >= n)", "if (r < 0 || r > n)"),
    ("any folder accepted by make", " || dir_index(dir, strlen(dir)) < 0)\n\t\treturn -1;\n\tr = snprintf", ")\n\t\treturn -1;\n\tr = snprintf"),
    ("port 8 accepted by path_ok", "path[10] < '0' || path[10] > '7'", "path[10] < '0' || path[10] > '8'"),
    ("a subfolder accepted", "if (!s || s == d || !s[1] || strchr(s + 1, '/') ||", "if (!s || s == d || !s[1] ||"),
    ("any folder accepted by path_ok", " || dir_index(d, (size_t)(s - d)) < 0)\n\t\treturn 0;", ")\n\t\treturn 0;"),
    ("dir_of off by one", "if (!split(path, &dl, &nm) || dl + 1 > (size_t)n)", "if (!split(path, &dl, &nm) || dl > (size_t)n)"),
    ("kind guess on DVD", "dir_index(dir, strlen(dir)) == 2 ? 1 : 0", "dir_index(dir, strlen(dir)) == 1 ? 1 : 0"),
    ("take skips the name rules", "\tif (!usbps2_name_ok(name, size, is_dir))\n\t\treturn -1;\n\treturn usbps2_make_path", "\treturn usbps2_make_path"),
    ("folder prefix matches", "\t\tif (m != len)\n\t\t\tcontinue;\n", ""),
    ("rel one past the slash", "return at ? path + at : NULL;", "return at ? path + at + 1 : NULL;"),
    ("name_of keeps the folder", "return split(path, &dl, &nm) ? nm : NULL;", "return split(path, &dl, &nm) ? path + 12 : NULL;"),
]


def run(path):
    env = dict(os.environ, USBPS2=path)
    r = subprocess.run(["bash", os.path.join(HERE, "usbps2_test.sh")], env=env, capture_output=True, text=True)
    return r.returncode, r.stdout


rc, out = run(SRC)
if rc != 0:
    print(out)
    sys.exit("BASELINE FAILED: rc %d" % rc)
print("baseline: pass")
killed = survived = broken = 0
for k, (name, a, b) in enumerate(MUT, 1):
    if orig.count(a) != 1:
        print("M%02d %-30s BROKEN: the planted text is not there exactly once (%d)" % (k, name, orig.count(a)))
        broken += 1
        continue
    p = os.path.join(W, "m%02d_usbps2.c" % k)
    open(p, "w", encoding="utf-8").write(orig.replace(a, b))
    rc, out = run(p)
    fails = [l for l in out.splitlines() if l.startswith("FAIL")]
    if rc == 1 and fails:
        killed += 1
        print("M%02d %-30s killed: %s" % (k, name, fails[0][6:90]))
    elif rc == 0:
        survived += 1
        print("M%02d %-30s SURVIVED" % (k, name))
    else:
        broken += 1
        print("M%02d %-30s BROKEN (rc %d): %s" % (k, name, rc, out.strip().splitlines()[-1][:100] if out.strip() else ""))
print("mutants: %d killed, %d survived, %d broken of %d" % (killed, survived, broken, len(MUT)))
sys.exit(0 if survived == 0 and broken == 0 else 1)
