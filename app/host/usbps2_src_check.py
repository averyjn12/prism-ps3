"""0.87: the console-only halves of PS2-on-a-USB-drive, checked in the source (they call sysFs / the storage driver,
so they do not run on the PC; host/usbps2_test.c runs the rules they call). usbps2_src_check.py <src dir>.
PASS / FAIL a line; exit 1 on any FAIL, 2 when a function it reads is not found (a check that cannot look is BROKEN,
never a pass)."""
import os
import re
import sys

SRC = sys.argv[1]
fails = 0


def rd(n):
    return open(os.path.join(SRC, n), encoding="utf-8", errors="replace").read()


def body(text, head):
    i = text.find(head)
    if i < 0:
        print("BROKEN: not found: " + head)
        sys.exit(2)
    j = text.find("{", i)
    d = 0
    for k in range(j, len(text)):
        if text[k] == "{":
            d += 1
        elif text[k] == "}":
            d -= 1
            if d == 0:
                return text[j:k + 1]
    print("BROKEN: no end: " + head)
    sys.exit(2)


def check(what, ok):
    global fails
    print(("PASS  " if ok else "FAIL  ") + what)
    fails += not ok


def has(s, pat):
    return re.search(pat, s, re.S) is not None


def order(s, *pats):
    at = -1
    for p in pats:
        m = re.compile(p, re.S).search(s, at + 1)
        if not m:
            return False
        at = m.start()
    return True


g = rd("games.c")
gs = body(g, "void games_scan(void)")
check("games.c games_scan: for every USB port (3..10) scan_fs_ps2 runs on each of usbps2_dirs (PS2ISO, DVD, CD)",
      has(gs, r"for \(i = 3; i <= 10; i\+\+\)\s*\{[^}]*for \(k = 0; k < USBPS2_NDIRS; k\+\+\)\s*\{\s*snprintf\(p, sizeof p, \"%s/%s\", dev_path\[i\], usbps2_dirs\[k\]\);\s*scan_fs_ps2\(p, \(int\)i\);"))
check("games.c games_scan: the hard disk's PS2ISO is still scanned", "scan_fs_ps2(\"/dev_hdd0/PS2ISO\", 2);" in gs)
cb = body(g, "static int ps2x_cb(void *arg, const char *name, uint64_t size, int is_dir)")
check("games.c ps2x_cb: full list checked, then usbps2_take decides and builds the path, the OPL carrier left out, all before a slot is taken",
      order(cb, r"n_games\[P_PS2\] >= MAX_GAMES \|\| usbps2_take\(x->port, x->dir, name, size, is_dir, p, sizeof p\) \|\| opl_is_carrier\(name\)\)\s*return 0;",
            r"g = &games\[P_PS2\]\[n_games\[P_PS2\]\+\+\];"))
check("games.c ps2x_cb: where = 3 + port, exfat = 1, the path as built, the folder's kind guess",
      has(cb, r"g->where = \(u8\)\(3 \+ x->port\);") and has(cb, r"g->exfat = 1;") and has(cb, r"snprintf\(g->path, sizeof\(g->path\), \"%s\", p\);")
      and has(cb, r"g->kind = \(u8\)usbps2_kind_guess\(x->dir\);"))
check("games.c ps2x_cb: the path buffer is game_t's own size (a path that fits there is never cut)",
      has(cb, r"char p\[sizeof\(\(\(game_t \*\)0\)->path\)\];"))
ids = body(g, "static void usbps2_ids(int port, int from, FILE *lg)")
check("games.c usbps2_ids: that port's device, lr_fs_open_exfat on usbps2_rel, disc_id with the card's rules, detached at the end",
      order(ids, r"lr_fs_forget\(\);", r"fsport_attach\(usb_dev\(port\)\)", r"lr_fs_mount\(\)", r"usbps2_rel\(g->path\)",
            r"lr_fs_open_exfat\(rel, &size\)", r"disc_id\(NULL, rd_card, g->id, &cd, &raw\) == -1 \|\| raw\)\s*g->kind = 2;", r"fsport_detach\(\);"))
sc = body(g, "static void scan_ps3_cards(void)")
check("games.c scan_ps3_cards: on a USB port only (d >= 3), every usbps2_dirs folder listed into ps2x_cb with port d - 3",
      has(sc, r"if \(d >= 3\)\s*\{[^}]*x2\.port = d - 3;\s*for \(k = 0; k < USBPS2_NDIRS; k\+\+\)\s*\{\s*x2\.dir = usbps2_dirs\[k\];\s*exw_list\(&dv, usbps2_dirs\[k\], ps2x_cb, &x2, why, sizeof why\);"))
check("games.c scan_ps3_cards: the IDs are read after exc_close (one reader on the drive at a time), from this drive's first new game",
      order(sc, r"n2 = n_games\[P_PS2\]", r"ps2x_cb", r"exc_close\(\);", r"if \(d >= 3\)\s*usbps2_ids\(d - 3, n2, lg\);"))
check("games.c: the card scan (scan_ps2) is untouched by this: still LR_GAME_DIR paths, where 1",
      has(body(g, "static void scan_ps2(void)"), r"snprintf\(g->path, sizeof\(g->path\), \"%s/%s\", LR_GAME_DIR, nm\);\s*g->where = 1;"))

m = rd("manage.c")
pl = m[m.find("if (plat == P_PS2 && g->where >= 3 && g->where <= 10)"):]
pl = pl[:pl.find("if (plat == P_PS2 && g->where == 1 && g->exfat)")]
check("manage.c plan: a USB PS2 game outside PS2ISO / DVD / CD refused first (usbps2_path_ok), before the exFAT branch",
      order(pl, r"if \(!usbps2_path_ok\(g->path\)\)\s*\{[^}]*return -6;", r"if \(g->exfat\)\s*\{\s*del_exfat = 1;\s*n_del = 1;\s*del_bytes = g->size;\s*return 0;"))
check("manage.c plan: the FAT32 one still lists its file and companions (add_file)", "add_file(g->path);" in pl)
ed = body(m, "static int exfat_delete(int plat, const game_t *g, char *msg, int n)")
check("manage.c exfat_delete: a USB PS2 game: its folder and name from the path (usbps2_dir_of / usbps2_name_of), refused when not one",
      has(ed, r"int usb = plat == P_PS2 && g->where >= 3 && g->where <= 10;") and
      has(ed, r"if \(usbps2_dir_of\(g->path, udir, sizeof udir\) \|\| !\(nm = usbps2_name_of\(g->path\)\)\)\s*\{[^}]*return -1;") and
      has(ed, r"usubs\[0\] = usubs\[1\] = udir;\s*subs = usubs;"))
check("manage.c exfat_delete: the USB port's device for a USB game, the slot for a card's",
      has(ed, r"card_dev = plat == P_PS2 && !usb \? slot_storage\(g->slot\) : game_raw_dev\(g\);"))
check("manage.c exfat_delete: deletes nm (the full name), never parts for a USB game",
      has(ed, r"r = exw_delete\(&dv, subs\[d\], nm, why, sizeof why\);") and has(ed, r"if \(!usb && r == -1 && !strcmp\(why, \"no file with that name is there\"\)\)"))
gf = body(m, "int game_files(int plat, const game_t *g, char (*out)[256], int max)")
check("manage.c game_files: no file list for any exFAT game (GameOS cannot open them; del_list would be empty)",
      has(gf, r"^\{\s*char why\[160\];\s*int i;\s*if \(g->exfat\)\s*return 0;"))

r = rd("rip.c")
check("rip.c usb_raw_ps2: exfat and where 3..10", has(body(r, "static int usb_raw_ps2(const game_t *g)"), r"return g->exfat && g->where >= 3 && g->where <= 10;"))
check("rip.c raw_ps2: PS2, not a disc, on a card or usb_raw_ps2",
      has(body(r, "static int raw_ps2(int plat, const game_t *g)"), r"return plat == P_PS2 && g->kind < 4 && \(g->where == 1 \|\| usb_raw_ps2\(g\)\);"))
orp = body(r, "static int open_raw_ps2(const game_t *g, u64 *size)")
check("rip.c open_raw_ps2: USB: game_raw_dev, usbps2_rel, lr_fs_open_exfat; a card: its slot, its path, lr_fs_open",
      has(orp, r"const char \*rel = usb_raw_ps2\(g\) \? usbps2_rel\(g->path\) : g->path;") and
      has(orp, r"fsport_attach\(usb_raw_ps2\(g\) \? game_raw_dev\(g\) : slot_storage\(g->slot\)\)") and
      has(orp, r"usb_raw_ps2\(g\) \? lr_fs_open_exfat\(rel, size\) : lr_fs_open\(rel, size\)") and has(orp, r"if \(!rel\)\s*return LR_E_NOFILE;"))
check("rip.c same_on_card and copy_card_ps2 open through open_raw_ps2 (no slot-only attach left)",
      "open_raw_ps2(g, &size)" in body(r, "static int same_on_card(const game_t *g, const char *file, u64 fsize)")
      and "open_raw_ps2(g, &size)" in body(r, "static int copy_card_ps2(const game_t *g, char *msg, int msg_n)")
      and "fsport_attach(slot_storage(g->slot))" not in body(r, "static int copy_card_ps2(const game_t *g, char *msg, int msg_n)")
      and "fsport_attach(slot_storage(g->slot))" not in body(r, "static int same_on_card(const game_t *g, const char *file, u64 fsize)"))
ccp = body(r, "static int copy_card_ps2(const game_t *g, char *msg, int msg_n)")
check("rip.c copy_card_ps2: a USB game goes to the hard disk whatever was chosen, before the same-card and exFAT branches",
      order(ccp, r"if \(!cd_to\.dir\[0\] \|\| \(usb_raw_ps2\(g\) && cd_to\.kind != CD_HDD\)\)\s*cd_hdd\(&cd_to\);",
            r"cd_to\.slot == g->slot", r"if \(cd_to\.kind == CD_EXF\)\s*return copy_card_exfat"))
cg = body(r, "int copy_game(unsigned (*pad)(void), int plat, const game_t *g, char *msg, int msg_n)")
check("rip.c copy_game: raw_ps2 routes to copy_card_ps2; a USB game: cd_hdd, no card scan or chooser",
      has(cg, r"if \(raw_ps2\(plat, g\)\)") and has(cg, r"if \(usb_raw_ps2\(g\)\)\s*cd_hdd\(&cd_to\);[^\n]*\n\s*else\s*\{\s*cd_scan\(g->slot\);"))
cgs = body(r, "int copy_games(")
check("rip.c copy_games: raw_ps2 counted, USB ones apart; mixed batches refused; USB batches: the hard disk only",
      has(cgs, r"if \(raw_ps2\(plat, &list\[k\]\)\)\s*\{\s*card\+\+;\s*usbx \+= usb_raw_ps2\(&list\[k\]\);") and
      has(cgs, r"if \(usbx && usbx != card\)\s*\{[^}]*return -1;") and has(cgs, r"if \(!usbx\)\s*cd_scan\(-1\);\s*if \(!usbx && n_cdl > 1\)")
      and has(cgs, r"if \(usbx\)\s*cd_hdd\(&cd_to\);\s*else\s*cd_to = cdl\[0\];"))

mn = rd("main.c")
check("main.c start: a PS2 game on a USB drive (FAT32 or exFAT) is still refused, before any PS2 start",
      order(mn, r"if \(plat == P_PS2 && g->kind < 4 && g->where >= 3 && g->where <= 10\)\s*\{[^}]*return 0;",
            r"if \(plat == P_PS2 && g->kind < 4 && g->where != 2 && !ps2_ready"))
print("source: %d failed" % fails)
sys.exit(1 if fails else 0)
