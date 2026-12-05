"""Planted bugs for face_lists_test (2026-11-28): each plant goes into a COPY of face_shim.c / face_app.c / the app's
screens.c (build/lists_mut), the test is built and run on it, and a plant counts as caught only on the test's own
"FAILED" line with exit 1 (a build error or a crash is BROKEN, never a kill). The clean copies run first; the set
stops unless they pass.  python face/face_lists_mutants.py"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APP = os.path.normpath(os.path.join(HERE, "..", "app", "src"))
MUT = os.path.join(HERE, "build", "lists_mut")
SRC = {"shim": os.path.join(HERE, "face", "face_shim.c"), "app": os.path.join(HERE, "face", "face_app.c"),
       "screens": os.path.join(APP, "screens.c")}
ENV = {"shim": "FACE_SHIM", "app": "FACE_APP", "screens": "APP_SCREENS"}

PLANTS = [
    ("webMAN's path compared undecoded", "shim",
     "url_decode(dec[k], sizeof dec[k], w.path);", 'snprintf(dec[k], sizeof dec[k], "%s", w.path);'),
    ("a game webMAN lacks not marked for the app", "shim", "g->exfat |= FACE_VIA_APP;", ";"),
    ("via count not kept", "shim", "(*via)++;", ";"),
    ("webMAN's games added even when the app has them", "shim",
     "if (i < n_games[p] || n_games[p] >= MAX_GAMES)", "if (n_games[p] >= MAX_GAMES)"),
    ("a tab after the path accepted", "shim",
     "if (k != LIST_FIELDS || f[LIST_FIELDS - 1] + len[LIST_FIELDS - 1] != e)", "if (k != LIST_FIELDS)"),
    ("the header not checked", "shim", 'memcmp(list, "PRISMGAMES1\\t", 12)', "0"),
    ("a CR line end kept in the path", "shim", "le = e > s && e[-1] == '\\r' ? e - 1 : e;", "le = e;"),
    ("a match across platforms", "shim", "if (wplat[k] == p && !used[k] && !strcmp(dec[k], g->path))",
     "if (wplat[k] >= 0 && !used[k] && !strcmp(dec[k], g->path))"),
    ("a long name cut, not refused", "shim", "if (n + 1 > cap)\n\t\treturn 0;", "if (n + 1 > cap)\n\t\tn = cap - 1;"),
    ("a matched game keeps the app's path", "shim",
     'snprintf(g->path, sizeof g->path, "%s", (const char *)r + SL_TEXT + r[SL_PATH_POS] + 10);', ";"),
    ("the last line (no line end) dropped", "shim", "if (!e)\n\t\t\te = end;", "if (!e)\n\t\t\tbreak;"),
    # 11-28: "plat 4..9 accepted" (v[0] > 9) was BROKEN, not killed: the test indexes games[7] and dies (rc 139). The
    # guard is load-bearing, and only a crash shows its absence; this plant moves the same bound the other way.
    ("the last platform (PSP) refused", "shim", "if (v[0] >= N_PLAT ||", "if (v[0] >= N_PLAT - 1 ||"),
    ("an empty path accepted", "shim", "|| len[9] == 0 ||", "||"),
    ("a via game given webMAN's type", "app",
     "*type = FACE_TYPE_APP | (unsigned)p;	/* the app starts it, and counts it then */\n\t\t\t\tcontinue;", ";"),
    ("a via game counted by the face", "app",
     "*type = FACE_TYPE_APP | (unsigned)p;	/* the app starts it, and counts it then */",
     "*type = FACE_TYPE_APP | (unsigned)p; played_mark(p, g->name, 0);"),
    ("Right wraps at six tiles", "screens",
     "home_sel = home_sel < ui_home_tiles - 1 ? home_sel + 1 : 0;", "home_sel = home_sel < TILES - 1 ? home_sel + 1 : 0;"),
    ("Left wraps at six tiles", "screens",
     "home_sel = home_sel ? home_sel - 1 : ui_home_tiles - 1;", "home_sel = home_sel ? home_sel - 1 : TILES - 1;"),
    ("ui_home_go not kept to the tiles shown", "screens",
     "home_sel = tile >= 0 && tile < ui_home_tiles ? tile : 0;", "home_sel = tile;"),
    # 11-29 (mod31): a PSP game in both lists goes to the app, and webMAN's copy of it is not added again
    ("mod31: a PSP game webMAN also lists sent back to webMAN (mod30's way)", "shim",
     "if (k < count && p != P_PSP) {", "if (k < count) {"),
    ("mod31: a matched game's webMAN record not marked used (its copy added a second time)", "shim",
     "used[k] = 1;", ";"),
    ("mod31: every matched game sent to the app, not only PSP", "shim",
     "if (k < count && p != P_PSP) {", "if (k < count && 0) {"),
    ("mod31: the wrong platform sent to the app (PS3 for PSP)", "shim", "p != P_PSP", "p != P_PS3"),
]


def wsl_path(p):
    p = os.path.abspath(p).replace("\\", "/")
    return "/mnt/" + p[0].lower() + p[2:]


def run(files):
    env = " ".join("%s=%s" % (ENV[k], "'" + wsl_path(v) + "'") for k, v in files.items())
    cmd = "%s bash '%s'" % (env, wsl_path(os.path.join(HERE, "face", "face_lists_test.sh")))
    r = subprocess.run(["wsl", "-d", "PSBBN", "--", "bash", "-c", cmd], capture_output=True, text=True,
                       env=dict(os.environ, MSYS_NO_PATHCONV="1"))
    return r.returncode, r.stdout + r.stderr


def main():
    if os.path.isdir(MUT):
        shutil.rmtree(MUT)
    os.makedirs(MUT)
    clean = {}
    for k, p in SRC.items():
        clean[k] = os.path.join(MUT, "clean_" + os.path.basename(p))
        shutil.copy(p, clean[k])
    rc, out = run(clean)
    last = out.strip().splitlines()[-1] if out.strip() else ""
    print("clean copies: rc %d, %s" % (rc, last))
    if rc != 0 or " 0 FAILED" not in last:
        print(out)
        sys.exit("the clean copies do not pass: stop")
    killed = survived = broken = 0
    for i, (name, which, a, b) in enumerate(PLANTS, 1):
        s = open(SRC[which], encoding="utf-8").read()
        if s.count(a) != 1:
            print("%2d BROKEN   %s (anchor found %d times)" % (i, name, s.count(a)))
            broken += 1
            continue
        mp = os.path.join(MUT, "m%02d_%s" % (i, os.path.basename(SRC[which])))
        open(mp, "w", encoding="utf-8", newline="\n").write(s.replace(a, b))
        files = dict(clean)
        files[which] = mp
        rc, out = run(files)
        failed = [ln for ln in out.splitlines() if ln.startswith("FAILED")]
        summary = [ln for ln in out.splitlines() if ln.endswith("FAILED") and "passed" in ln]
        if rc == 1 and failed and summary:
            killed += 1
            print("%2d killed   %s  <- %s" % (i, name, failed[0][8:]))
        elif rc == 0:
            survived += 1
            print("%2d SURVIVED %s" % (i, name))
        else:
            broken += 1
            print("%2d BROKEN   %s (rc %d)\n%s" % (i, name, rc, "\n".join(out.splitlines()[-8:])))
    print("%d killed, %d survived, %d broken of %d" % (killed, survived, broken, len(PLANTS)))
    sys.exit(0 if survived == 0 and broken == 0 else 1)


if __name__ == "__main__":
    main()
