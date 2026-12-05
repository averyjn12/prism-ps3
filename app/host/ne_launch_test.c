/* Prism on non-BC consoles: src/launch.c's launch_prepare on the PC, for a session's condition (12-03): on a BC
 * console the new launch.c must do EXACTLY what 0.87's did. Built twice by host/ne_launch_test.sh against the same
 * stand-in console: once with lr/app_ne/base_087/src/launch.c (0.87), once with lr/app_ne/src/launch.c.
 *   ne_launch_test bc   every start on every BC configuration: the full event list (each file written, with its
 *                       content's checksum; each unlink / mkdir / chmod; each webMAN URL; each module load / exec), the
 *                       result, the spawn, and the files left. The script diffs the two builds' outputs: no difference.
 *   ne_launch_test ne   (new build) the netemu starts on a non-BC console: PASS / FAIL lines.
 * The stand-in: files in memory (sysFs* and fopen, as host/opl_test.c), webMAN's answers set per case. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <lv2/sysfs.h>
#include "games.h"
#include "launch.h"
#include "check.h"
#if __has_include("ne_gate.h")
#define NEW_TREE 1
#include "ne_install.h"
#include "ne_cfg.h"
#endif

/* ------------------------------------------------------------------ events */
static char ev[400][330];
static int n_ev;

static void evt(const char *fmt, ...)
{
	va_list ap;

	if (n_ev >= 400)
		return;
	va_start(ap, fmt);
	vsnprintf(ev[n_ev++], sizeof ev[0], fmt, ap);
	va_end(ap);
}

static unsigned sum(const unsigned char *d, size_t n)
{
	unsigned s = 2166136261u;
	size_t i;

	for (i = 0; i < n; i++)
		s = (s ^ d[i]) * 16777619u;
	return s;
}

/* ------------------------------------------------------------------ files in memory */
#define MF	64
typedef struct
{
	char path[320];
	unsigned char *d;
	size_t n;
	int used;
} mf_t;
static mf_t mf[MF];

static mf_t *mf_find(const char *p)
{
	int i;

	for (i = 0; i < MF; i++)
		if (mf[i].used && !strcmp(mf[i].path, p))
			return &mf[i];
	return NULL;
}

static mf_t *mf_put(const char *p, const void *d, size_t n)
{
	mf_t *f = mf_find(p);
	int i;

	for (i = 0; i < MF && !f; i++)
		if (!mf[i].used)
			f = &mf[i];
	free(f->d);
	snprintf(f->path, sizeof f->path, "%s", p);
	f->d = malloc(n ? n : 1);
	memcpy(f->d, d, n);
	f->n = n;
	f->used = 1;
	return f;
}

static void mf_reset(void)
{
	int i;

	for (i = 0; i < MF; i++)
	{
		free(mf[i].d);
		memset(&mf[i], 0, sizeof mf[i]);
	}
	n_ev = 0;
}

/* a directory exists when it is a prefix of a file, or was made */
static int mf_isdir(const char *p)
{
	size_t n = strlen(p);
	int i;

	for (i = 0; i < MF; i++)
		if (mf[i].used && !strncmp(mf[i].path, p, n) && mf[i].path[n] == '/')
			return 1;
	return 0;
}

typedef struct
{
	mf_t *f;
	size_t pos;
	int w, used;
} fd_t;
static fd_t fds[32];

s32 sysFsOpen(const char *p, s32 fl, s32 *fd, const void *a, u64 an)
{
	int i, w = (fl & (SYS_O_WRONLY | SYS_O_RDWR)) != 0;
	mf_t *f = mf_find(p);

	(void)a;
	(void)an;
	if (w)
	{
		evt("sysFsOpen-w %s", p);
		if (!f || (fl & SYS_O_TRUNC))
			f = mf_put(p, "", 0);
	}
	else if (!f)
		return -1;
	for (i = 3; i < 32 && fds[i].used; i++)
		;
	fds[i] = (fd_t){ f, 0, w, 1 };
	*fd = i;
	return 0;
}

s32 sysFsRead(s32 fd, void *b, u64 len, u64 *got)
{
	fd_t *x = &fds[fd];
	size_t k = x->f->n - x->pos < len ? x->f->n - x->pos : len;

	memcpy(b, x->f->d + x->pos, k);
	x->pos += k;
	*got = k;
	return 0;
}

s32 sysFsWrite(s32 fd, const void *b, u64 len, u64 *w)
{
	fd_t *x = &fds[fd];

	if (x->pos + len > x->f->n)
	{
		x->f->d = realloc(x->f->d, x->pos + len);
		x->f->n = x->pos + len;
	}
	memcpy(x->f->d + x->pos, b, len);
	x->pos += len;
	*w = len;
	return 0;
}

s32 sysFsLseek(s32 fd, s64 off, s32 wh, u64 *pos)
{
	fds[fd].pos = wh == 0 ? (size_t)off : wh == 1 ? fds[fd].pos + off : fds[fd].f->n + off;
	*pos = fds[fd].pos;
	return 0;
}

s32 sysFsClose(s32 fd)
{
	if (fds[fd].w)
		evt("sysFsClose %s: %zu bytes, sum %08x", fds[fd].f->path, fds[fd].f->n, sum(fds[fd].f->d, fds[fd].f->n));
	fds[fd].used = 0;
	return 0;
}

s32 sysFsStat(const char *p, sysFSStat *st)
{
	mf_t *f = mf_find(p);

	memset(st, 0, sizeof *st);
	if (f)
	{
		st->st_size = f->n;
		st->st_mode = 0100666;
		return 0;
	}
	if (mf_isdir(p))
	{
		st->st_mode = 040777;
		return 0;
	}
	return -1;
}

s32 sysFsUnlink(const char *p)
{
	mf_t *f = mf_find(p);

	evt("sysFsUnlink %s -> %d", p, f ? 0 : -1);
	if (!f)
		return -1;
	free(f->d);
	memset(f, 0, sizeof *f);
	return 0;
}

s32 sysFsMkdir(const char *p, s32 m)
{
	evt("sysFsMkdir %s %o", p, m);
	return 0;
}

s32 sysFsChmod(const char *p, s32 m)
{
	evt("sysFsChmod %s %o", p, m);
	return 0;
}

s32 sysFsOpendir(const char *p, s32 *fd)
{
	(void)p;
	(void)fd;
	return -1;
}

s32 sysFsGetDirectoryEntries(s32 fd, sysFSDirectoryEntry *e, u32 size, u32 *count)
{
	(void)fd;
	(void)e;
	(void)size;
	*count = 0;
	return -1;
}

s32 sysFsClosedir(s32 fd)
{
	(void)fd;
	return 0;
}

/* fopen over the same files (launch.c is built with -Dfopen=fake_fopen) */
typedef struct
{
	mf_t *f;
	size_t pos;
	int w;
	char path[320];
} ck_t;

static ssize_t ck_read(void *c, char *b, size_t n)
{
	ck_t *k = c;
	size_t m = k->f->n - k->pos < n ? k->f->n - k->pos : n;

	memcpy(b, k->f->d + k->pos, m);
	k->pos += m;
	return (ssize_t)m;
}

static ssize_t ck_write(void *c, const char *b, size_t n)
{
	ck_t *k = c;

	if (k->pos + n > k->f->n)
	{
		k->f->d = realloc(k->f->d, k->pos + n);
		k->f->n = k->pos + n;
	}
	memcpy(k->f->d + k->pos, b, n);
	k->pos += n;
	return (ssize_t)n;
}

static int ck_seek(void *c, off64_t *off, int wh)
{
	ck_t *k = c;

	k->pos = wh == SEEK_SET ? (size_t)*off : wh == SEEK_CUR ? k->pos + (size_t)*off : k->f->n + (size_t)*off;
	*off = (off64_t)k->pos;
	return 0;
}

static int ck_close(void *c)
{
	ck_t *k = c;
	char t[200];
	size_t i, j = 0;

	if (k->w)
	{
		for (i = 0; i < k->f->n && j < sizeof t - 3; i++)
			if (k->f->d[i] == '\n')
				t[j++] = '|';
			else if (k->f->d[i] >= ' ' && k->f->d[i] < 127)
				t[j++] = (char)k->f->d[i];
		t[j] = 0;
		evt("fclose %s: %zu bytes, sum %08x [%s]", k->path, k->f->n, sum(k->f->d, k->f->n), t);
	}
	free(k);
	return 0;
}

FILE *fake_fopen(const char *p, const char *mode)
{
	cookie_io_functions_t io = { ck_read, ck_write, ck_seek, ck_close };
	mf_t *f = mf_find(p);
	ck_t *k;
	int w = strchr(mode, 'w') || strchr(mode, 'a');

	if (w)
	{
		evt("fopen %s %s", p, mode);
		if (!f || strchr(mode, 'w'))
			f = mf_put(p, "", 0);
	}
	else if (!f)
		return NULL;
	k = calloc(1, sizeof *k);
	k->f = f;
	k->w = w;
	k->pos = strchr(mode, 'a') ? f->n : 0;
	snprintf(k->path, sizeof k->path, "%s", p);
	return fopencookie(k, mode, io);
}

/* ------------------------------------------------------------------ the rest of the console */
check_t chk;
game_t games[N_PLAT][MAX_GAMES];
int n_games[N_PLAT];
static int wm_status = 200, poke_rc = 0;
#ifdef NEW_TREE
static int online = 1;
#endif

s32 sysGetCurrentTime(u64 *s, u64 *ns)
{
	*s = 1000;
	*ns = 0;
	return 0;
}

s32 sysModuleLoad(u32 id)
{
	evt("sysModuleLoad %x", id);
	return 0;
}

int cellGameExecGame(unsigned int type, const char *dir, unsigned int o, unsigned int mc, unsigned int ed, unsigned int ud)
{
	(void)o;
	(void)mc;
	(void)ed;
	(void)ud;
	evt("cellGameExecGame %u %s", type, dir);
	return 0;
}

void wm_urlenc(char *out, int n, const char *path)
{
	int j = 0;

	for (; *path && j < n - 4; path++)
		if ((*path >= 'A' && *path <= 'Z') || (*path >= 'a' && *path <= 'z') || (*path >= '0' && *path <= '9') || strchr("/._-", *path))
			out[j++] = *path;
		else
			j += snprintf(out + j, (size_t)(n - j), "%%%02X", (unsigned char)*path);
	out[j] = 0;
}

int wm_get(const char *url, char *resp, int resp_n)
{
	evt("wm_get %s -> %d", url, wm_status);
	if (resp_n > 0)
		resp[0] = 0;
	return wm_status;
}

int wm_poke(void)
{
	evt("wm_poke -> %d", poke_rc);
	return poke_rc;
}

int ps2cap_send(void)
{
	evt("ps2cap_send");
	return 0;
}

int card_lun_for(int s)
{
	evt("card_lun_for %d", s);
	return s;
}

int ps1sd_card_game(const void *g)
{
	return ((const game_t *)g)->where == 1 || ((const game_t *)g)->where == 0;
}

int ps1sd_prepare(const void *g, char *why, int wn)
{
	(void)why;
	(void)wn;
	evt("ps1sd_prepare %s", ((const game_t *)g)->path);
	return 0;
}

int ps3sd_card_game(const void *g)
{
	return ((const game_t *)g)->where == 1 || ((const game_t *)g)->where == 0;
}

int ps3sd_prepare(const void *g, char *why, int wn)
{
	(void)why;
	(void)wn;
	evt("ps3sd_prepare %s", ((const game_t *)g)->path);
	return 0;
}

int pspsd_mounted(const char *path)
{
	(void)path;
	return 0;
}

int sfo_get(const u8 *d, int n, const char *key, char *out, int out_n)
{
	(void)d;
	(void)n;
	(void)key;
	if (out_n > 0)
		out[0] = 0;
	return -1;
}

#ifdef NEW_TREE
/* check.c's model table (its family rule, verbatim) */
int model_family(int code)
{
	static const int fam[] = { 0, 1, 2, 2, 3, 3, 3, 3 };

	if (code >= 0 && code <= 7)
		return fam[code];
	return code > 0x07 ? 3 : 0;
}

int ne_online_on(void)
{
	return online;
}

/* 12-03: ne_direct.c's verdict (its own test is ne_direct_test.c): 1 = a start block that passes the checks */
static int direct_ok;

int ne_direct_ready(void)
{
	evt("ne_direct_ready -> %d", direct_ok);
	return direct_ok;
}

/* 12-03 (test3 on the slim): the file the NE module copies the start file into (ne_direct_fs_test.c tests the real one) */
int ne_direct_prepare(void)
{
	evt("ne_direct_prepare");
	return 0;
}
#endif

/* ------------------------------------------------------------------ the cases */
static game_t game(const char *path, int kind, int where, const char *id)
{
	game_t g;

	memset(&g, 0, sizeof g);
	snprintf(g.path, sizeof g.path, "%s", path);
	snprintf(g.name, sizeof g.name, "%s", strrchr(path, '/') ? strrchr(path, '/') + 1 : path);
	snprintf(g.shown, sizeof g.shown, "%s", g.name);
	snprintf(g.id, sizeof g.id, "%s", id);
	g.kind = (u8)kind;
	g.where = (u8)where;
	return g;
}

static void console(int model, int ps2_ok, int wm_req)
{
	int i;

	mf_reset();
	memset(&chk, 0, sizeof chk);
	chk.done = 1;
	chk.cobra = 1;
	chk.cobra_bcd = 0x0850;
	chk.model = model;
	chk.a01 = model == 1;
	chk.emu = 1;
	chk.wm = 1;
	chk.wm_req = wm_req;
	chk.wm_autoplay = 0;
	chk.ps2_ok = ps2_ok;
	chk.fw_num = 493;
	snprintf(chk.fw, sizeof chk.fw, "4.93 CEX");
#ifdef NEW_TREE
	chk.nonbc = model_family(model) == 3;	/* as check_console */
	chk.ne = NE_MISSING;
	online = 1;
	direct_ok = 0;
#endif
	wm_status = 200;
	poke_rc = 0;
	for (i = 0; i < 32; i++)
		fds[i].used = 0;
	mf_put("/dev_hdd0/PS2ISO/Prism Launcher.iso", "CARRIER", 7);
	mf_put("/dev_hdd0/PS2ISO/MGS3D2.ISO", "MGS", 3);
	mf_put("/dev_hdd0/PS2ISO/Tiny Tees.iso", "TT", 2);
	mf_put("/dev_usb001/PS2ISO/MGS3D2.ISO", "MGS", 3);
	mf_put("/dev_hdd0/PS3ISO/Game.iso", "PS3", 3);
	mf_put("/dev_hdd0/PSPISO/Game.iso", "PSP", 3);
	mf_put("/dev_hdd0/PSXISO/Game.bin", "PS1", 3);
	mf_put("/dev_hdd0/GAMES/BLUS00000/PS3_GAME/PARAM.SFO", "SFO", 3);
}

static int case_r;
static spawn_t case_sp;
static char case_why[300];

static void run(const char *name, int plat, game_t g, int print)
{
	int i;

	memset(&case_sp, 0, sizeof case_sp);
	case_why[0] = 0;
	case_r = launch_prepare(plat, &g, &case_sp, case_why, sizeof case_why);
	if (!print)
		return;
	printf("== %s\n", name);
	for (i = 0; i < n_ev; i++)
		printf("  %s\n", ev[i]);
	printf("  r=%d why=[%s] self=[%s] ps2=%d psp=%d ppsspp=%d\n", case_r, case_why, case_sp.self, case_sp.ps2, case_sp.psp, case_sp.ppsspp);
	for (i = 0; i < MF; i++)
		if (mf[i].used)
			printf("  file %s %zu %08x\n", mf[i].path, mf[i].n, sum(mf[i].d, mf[i].n));
}

static void bc(void)
{
	static const struct
	{
		int model, ps2_ok, wm_req;
		const char *what;
	} cs[] = {
		{ 0x03, 1, 1, "CECHE, PS2 ready" }, { 0x01, 1, 1, "CECHA (A01), PS2 ready" }, { 0x03, 0, 1, "CECHE, PS2 not ready" },
		{ 0x00, 1, 1, "model unknown" }, { 0x03, 1, 0, "CECHE, webMAN Lite (no request file)" }, { 0x02, 1, 1, "CECHC" },
		{ -1, 0, 1, "model not read" },
	};
	unsigned c;
	char name[200];

	for (c = 0; c < sizeof cs / sizeof cs[0]; c++)
	{
#define RUN(label, plat, g) do { console(cs[c].model, cs[c].ps2_ok, cs[c].wm_req); snprintf(name, sizeof name, "%s / %s", cs[c].what, label); run(name, plat, g, 1); } while (0)
		RUN("PS2 HDD DVD", P_PS2, game("/dev_hdd0/PS2ISO/MGS3D2.ISO", 0, 2, "SLUS_212.43"));
		RUN("PS2 HDD CD", P_PS2, game("/dev_hdd0/PS2ISO/Tiny Tees.iso", 1, 2, "SLUS_999.01"));
		RUN("PS2 HDD raw CD", P_PS2, game("/dev_hdd0/PS2ISO/Tiny Tees.iso", 2, 2, "SLUS_999.01"));
		RUN("PS2 card SD", P_PS2, game("/PS2ISO/GAME.ISO", 0, 1, "SLUS_000.01"));
		RUN("PS2 USB FAT32", P_PS2, game("/dev_usb001/PS2ISO/MGS3D2.ISO", 0, 4, "SLUS_212.43"));
		RUN("PS2 disc in the drive", P_PS2, game("/dev_bdvd", 4, 11, "SLUS_212.43"));
		RUN("PS3 HDD ISO", P_PS3, game("/dev_hdd0/PS3ISO/Game.iso", 0, 2, "BLUS00000"));
		RUN("PS3 HDD folder", P_PS3, game("/dev_hdd0/GAMES/BLUS00000", 3, 2, "BLUS00000"));
		RUN("PSP HDD ISO", P_PSP, game("/dev_hdd0/PSPISO/Game.iso", 0, 2, "ULUS00000"));
		RUN("PS1 HDD", P_PS1, game("/dev_hdd0/PSXISO/Game.bin", 0, 2, "SLUS_000.02"));
	}
}

#ifdef NEW_TREE
static int checks, fails;

static void ok(const char *what, int good)
{
	int i;

	checks++;
	if (good)
		return;
	fails++;
	printf("FAIL %s: r=%d why=[%s]\n", what, case_r, case_why);
	for (i = 0; i < n_ev; i++)
		printf("    %s\n", ev[i]);
}

static int has(const char *s)
{
	int i;

	for (i = 0; i < n_ev; i++)
		if (strstr(ev[i], s))
			return 1;
	return 0;
}

/* the index of the first event containing s, or -1 */
static int at(const char *s)
{
	int i;

	for (i = 0; i < n_ev; i++)
		if (strstr(ev[i], s))
			return i;
	return -1;
}

static const char *cfg_now(void)
{
	static char t[1100];
	mf_t *f = mf_find(NE_CFG_FILE);

	if (!f)
		return NULL;
	memcpy(t, f->d, f->n);
	t[f->n] = 0;
	return t;
}

static void ne(void)
{
	const char *c;

	/* an HDD game, online: mode=net for exactly that file, then the mount, then webMAN's press */
	console(0x08, 0, 1);
	chk.ne = NE_INSTALLED;
	run("", P_PS2, game("/dev_hdd0/PS2ISO/MGS3D2.ISO", 0, 2, "SLUS_212.43"), 0);
	c = cfg_now();
	ok("hdd online: started (r 0, quit to the XMB, nothing spawned)", case_r == 0 && !case_sp.self[0] && !case_sp.ps2);
	ok("hdd online: the cfg is mode=net for that file", c && !strcmp(c, "mode=net\ncarrier=/dev_hdd0/PS2ISO/MGS3D2.ISO\nid=SLUS_212.43\nsmap=1\ndma=1\n"));
	ok("hdd online: written before the mount, the mount is the ISO itself, then the request, then the poke",
		at("fclose " NE_CFG_FILE) >= 0 && at("fclose " NE_CFG_FILE) < at("wm_get /mount_ps3/dev_hdd0/PS2ISO/MGS3D2.ISO")
		&& at("wm_get /mount_ps3") < at("fclose /dev_hdd0/tmp/wm_request") && at("fclose /dev_hdd0/tmp/wm_request") < at("wm_poke"));
	ok("hdd online: no BC hand-over (ps2cap) and no card trigger", !has("ps2cap_send") && !has("prism_lr.cfg") && !has("prism_a01.cfg"));

	/* an HDD game, online off: no cfg at all (a stale one removed), stock netemu */
	console(0x08, 0, 1);
	chk.ne = NE_INSTALLED;
	online = 0;
	mf_put(NE_CFG_FILE, "mode=iso\n", 9);
	run("", P_PS2, game("/dev_hdd0/PS2ISO/MGS3D2.ISO", 0, 2, "SLUS_212.43"), 0);
	ok("hdd online off: started, the stale cfg removed, none written", case_r == 0 && !cfg_now() && !has("fclose " NE_CFG_FILE) && has("wm_get /mount_ps3/dev_hdd0/PS2ISO/MGS3D2.ISO"));
	ok("hdd online off: the module's copy file still prepared, before the mount",
		at("ne_direct_prepare") >= 0 && at("ne_direct_prepare") < at("wm_get /mount_ps3"));

	/* a USB game: served through Prism Launcher.iso */
	console(0x09, 0, 1);
	chk.ne = NE_INSTALLED;
	run("", P_PS2, game("/dev_usb001/PS2ISO/MGS3D2.ISO", 0, 4, "SLUS_212.43"), 0);
	c = cfg_now();
	ok("usb: the cfg serves the stick's file through the carrier", case_r == 0 && c && !strcmp(c,
		"mode=iso\niso=/PS2ISO/MGS3D2.ISO\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\nwait=20000\ntest=0\nid=SLUS_212.43\nsmap=1\ndma=1\n"));
	/* 12-03, the slim: without test=0 the module times six 16 MB reads in setup (21 s for the first) and netemu quits
	 * with 80028F17 */
	ok("usb: the module's speed test is turned off (test=0)", c && strstr(c, "\ntest=0\n"));
	ok("usb: the carrier is mounted, not the stick's file", has("wm_get /mount_ps3/dev_hdd0/PS2ISO/Prism%20Launcher.iso") && !has("/mount_ps3/dev_usb"));

	/* 12-03, the slim: the NE bench's marker file, left from the 12-02 run, made the module sleep ~10.8 s in netemu's
	 * first disc open and netemu quit with 80028F17. Prism deletes it before the mount. */
	console(0x09, 0, 1);
	chk.ne = NE_INSTALLED;
	mf_put(NE_BENCH_MARK, "\0\0\0\0", 4);
	run("", P_PS2, game("/dev_usb001/PS2ISO/MGS3D2.ISO", 0, 4, "SLUS_212.43"), 0);
	ok("a bench marker left on the disk: deleted before the mount", case_r == 0 && !mf_find(NE_BENCH_MARK)
		&& at("sysFsUnlink " NE_BENCH_MARK " -> 0") >= 0 && at("sysFsUnlink " NE_BENCH_MARK " -> 0") < at("wm_get /mount_ps3"));

	/* 12-03 (Bananafuzzbuddy: no XMB between Prism and the game): with this console's start block there (ne_direct_ready), the
	 * game is mounted and the cfg written, then main.c sends the block (spawn.ps2); webMAN is given no start request */
	console(0x09, 0, 1);
	chk.ne = NE_INSTALLED;
	direct_ok = 1;
	run("", P_PS2, game("/dev_usb001/PS2ISO/MGS3D2.ISO", 0, 4, "SLUS_212.43"), 0);
	ok("direct, usb: the hand-over is asked for (ps2), nothing to spawn", case_r == 0 && case_sp.ps2 == 1 && !case_sp.self[0]);
	ok("direct, usb: cfg and mount as for the XMB route, before the block is looked at",
		cfg_now() && strstr(cfg_now(), "\ntest=0\n") && at("fclose " NE_CFG_FILE) >= 0
		&& at("fclose " NE_CFG_FILE) < at("wm_get /mount_ps3/dev_hdd0/PS2ISO/Prism%20Launcher.iso")
		&& at("wm_get /mount_ps3") < at("ne_direct_ready -> 1"));
	ok("direct, usb: no webMAN start request and no poke", !has("fclose /dev_hdd0/tmp/wm_request") && !has("wm_poke"));
	console(0x08, 0, 1);
	chk.ne = NE_INSTALLED;
	direct_ok = 1;
	run("", P_PS2, game("/dev_hdd0/PS2ISO/MGS3D2.ISO", 0, 2, "SLUS_212.43"), 0);
	ok("direct, hdd online: mode=net cfg, the ISO mounted, the hand-over asked for, no request",
		case_r == 0 && case_sp.ps2 == 1 && cfg_now() && !strncmp(cfg_now(), "mode=net\n", 9)
		&& has("wm_get /mount_ps3/dev_hdd0/PS2ISO/MGS3D2.ISO") && !has("wm_poke"));
	/* the fallback main.c takes when the block is not sent or lv2 refuses: the XMB route, cfg and mount kept */
	n_ev = 0;
	{
		char w[200];
		int r = ne_launch_xmb(&case_sp, w, sizeof w);

		ok("direct refused: the XMB route (request, poke, quit), the cfg kept", r == 0 && case_sp.ps2 == 0 && !case_sp.self[0]
			&& has("fclose /dev_hdd0/tmp/wm_request") && has("wm_poke") && cfg_now());
	}
	/* no start block yet (a console's first PS2 start): the XMB route, as before */
	console(0x09, 0, 1);
	chk.ne = NE_INSTALLED;
	run("", P_PS2, game("/dev_usb001/PS2ISO/MGS3D2.ISO", 0, 4, "SLUS_212.43"), 0);
	ok("no start block: the XMB route (no hand-over, request + poke)", case_r == 0 && case_sp.ps2 == 0 && has("wm_poke"));
	/* 12-03, test3 on the slim: the module copies the start file at netemu's init into a file Prism makes; Prism makes
	 * it at EVERY netemu start (this XMB one included, or the next start has nothing to read), before the mount */
	ok("no start block: the module's copy file prepared, before the mount (so the next start can be direct)",
		at("ne_direct_prepare") >= 0 && at("ne_direct_prepare") < at("wm_get /mount_ps3"));

	/* refusals: nothing mounted, no cfg left */
	console(0x09, 0, 1);
	chk.ne = NE_INSTALLED;
	run("", P_PS2, game("/dev_usb001/PS2ISO/GONE.ISO", 0, 4, "SLUS_212.43"), 0);
	ok("usb game gone from the stick: refused (-61), nothing mounted, no cfg", case_r == -61 && !has("wm_get") && !cfg_now());
	console(0x09, 0, 1);
	chk.ne = NE_INSTALLED;
	mf_find("/dev_hdd0/PS2ISO/Prism Launcher.iso")->used = 0;
	run("", P_PS2, game("/dev_usb001/PS2ISO/MGS3D2.ISO", 0, 4, "SLUS_212.43"), 0);
	ok("carrier missing: refused (-62), nothing mounted, no cfg", case_r == -62 && !has("wm_get") && !cfg_now());
	/* game_t.path is 208 bytes, under the module's 255: a path cannot be too long here (ne_cfg_test covers -2).
	 * A serial the module cannot take is left out, and the game still starts */
	console(0x08, 0, 1);
	chk.ne = NE_INSTALLED;
	run("", P_PS2, game("/dev_hdd0/PS2ISO/MGS3D2.ISO", 0, 2, "SL US;1"), 0);
	c = cfg_now();
	ok("an odd serial: left out of the cfg, the game still starts", case_r == 0 && c && !strstr(c, "id="));
	console(0x08, 0, 1);
	chk.ne = NE_INSTALLED;
	wm_status = 500;
	run("", P_PS2, game("/dev_hdd0/PS2ISO/MGS3D2.ISO", 0, 2, "SLUS_212.43"), 0);
	ok("webMAN refuses the mount: not started, the cfg taken back", case_r != 0 && !cfg_now() && !has("wm_poke"));
	console(0x08, 0, 1);
	chk.ne = NE_INSTALLED;
	poke_rc = -1;
	run("", P_PS2, game("/dev_hdd0/PS2ISO/MGS3D2.ISO", 0, 2, "SLUS_212.43"), 0);
	ok("webMAN does not answer the poke: -42, the request and the cfg taken back", case_r == -42 && !cfg_now() && !mf_find("/dev_hdd0/tmp/wm_request"));

	/* not installed (the stock netemu): launch.c does not take the netemu route (main.c refuses first; ne_gate) */
	console(0x08, 0, 1);
	chk.ne = NE_STOCK;
	run("", P_PS2, game("/dev_hdd0/PS2ISO/MGS3D2.ISO", 0, 2, "SLUS_212.43"), 0);
	ok("non-BC, netemu not installed: no netemu start (no cfg written)", !has("fclose " NE_CFG_FILE));
	/* an older NE build in flash (a session's review): its module may not read this cfg (ne17: mode=net is off) */
	console(0x08, 0, 1);
	chk.ne = NE_OLDER;
	run("", P_PS2, game("/dev_hdd0/PS2ISO/MGS3D2.ISO", 0, 2, "SLUS_212.43"), 0);
	ok("non-BC, an older NE build: no netemu start until Update (no cfg written)", !has("fclose " NE_CFG_FILE));
	/* a card game on non-BC: 0.87's path (no netemu) */
	console(0x08, 0, 1);
	chk.ne = NE_INSTALLED;
	run("", P_PS2, game("/PS2ISO/GAME.ISO", 0, 1, "SLUS_000.01"), 0);
	ok("non-BC card game: not the netemu route (no cfg)", !has("fclose " NE_CFG_FILE));
	printf("ne_launch: %d checks, %d failed\n", checks, fails);
}
#endif

int main(int argc, char **argv)
{
	if (argc > 1 && !strcmp(argv[1], "bc"))
	{
		bc();
		return 0;
	}
#ifdef NEW_TREE
	if (argc > 1 && !strcmp(argv[1], "ne"))
	{
		ne();
		return fails ? 1 : 0;
	}
#endif
	fprintf(stderr, "usage: ne_launch_test bc|ne\n");
	return 2;
}
