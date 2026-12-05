/* Prism's face over the XMB at start-up: src/xmb_face.c on the PC, against an in-memory console disk that fails at
 * every step in turn. Run by host/xmb_test.sh, which also writes xmb_expected.h: step5.py's BLOCK and BLOCK_EARLY,
 * taken from lr/vshplug/tools/step5.py itself (not from the code under test), and the real files' sha256 for the pins.
 *
 * The stand-in disk: files and folders by path; every op that reads or changes something is numbered, and a run can make
 * op k FAIL (an error return; a failing write leaves half the bytes), CORRUPT (a write reports success and keeps one byte
 * changed), or CRASH before op k (the power goes: nothing after it happens; the next start runs xmb_recover). A rename
 * onto a name that is there fails (the code must never rely on rename replacing a file).
 * Exit 0 = every check passed; 1 = a check FAILED. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "xmb_face.h"
#include "xmb_pins.h"
#include "sha256.h"
#include "xmb_expected.h"	/* STEP5_BLOCK, STEP5_BLOCK_EARLY, WANT_MODULE_SHA/SIZE, WANT_FONT_SHA/SIZE */

static int checks, fails;

static void ok(const char *what, int good, const char *detail)
{
	checks++;
	if (!good)
	{
		fails++;
		printf("FAIL %s: %s\n", what, detail);
	}
}

/* ------------------------------------------------------------------ the stand-in disk */
#define NF	64
typedef struct
{
	char key[200];
	unsigned char *d;
	unsigned long long n;
	int used, dir;
} mf_t;
static mf_t mf[NF];
static int opn, fail_at, corrupt_at, crash_at, nwrites, nops, vsh_reads;
static int rename_replaces;	/* 1: a rename onto a name that is there replaces it (the console's rule is not known) */
static jmp_buf crash_jb;

static mf_t *find(const char *k)
{
	int i;

	for (i = 0; i < NF; i++)
		if (mf[i].used && !strcmp(mf[i].key, k))
			return &mf[i];
	return NULL;
}

static void put(const char *k, const void *d, unsigned long long n, int dir)
{
	mf_t *f = find(k);
	int i;

	for (i = 0; i < NF && !f; i++)
		if (!mf[i].used)
			f = &mf[i];
	free(f->d);
	snprintf(f->key, sizeof f->key, "%s", k);
	f->d = malloc(n ? n : 1);
	if (n)
		memcpy(f->d, d, n);
	f->n = n;
	f->used = 1;
	f->dir = dir;
}

static void drop(mf_t *f)
{
	free(f->d);
	memset(f, 0, sizeof *f);
}

static void reset(void)
{
	int i;

	for (i = 0; i < NF; i++)
		drop(&mf[i]);
	opn = fail_at = corrupt_at = crash_at = nwrites = nops = vsh_reads = 0;
}

/* 1 = this op fails */
static int step(void)
{
	opn++;
	if (crash_at && opn == crash_at)
		longjmp(crash_jb, 1);
	return fail_at && opn == fail_at;
}

static int f_read(const char *p, unsigned char **d, unsigned long long *n)
{
	mf_t *f;

	nops++;
	*d = NULL;
	*n = 0;
	if (step())
		return -1;
	f = find(p);
	if (!f || f->dir)
		return -1;
	if (!strcmp(p, XMB_VSH))
		vsh_reads++;
	*d = malloc(f->n ? f->n : 1);
	memcpy(*d, f->d, f->n);
	*n = f->n;
	return 0;
}

static int f_size(const char *p, unsigned long long *n)
{
	mf_t *f = find(p);

	nops++;
	if (!f || f->dir)
		return -1;
	*n = f->n;
	return 0;
}

static int f_write(const char *p, const unsigned char *d, unsigned long long n)
{
	int bad;
	mf_t *f;

	nops++;
	nwrites++;
	bad = step();
	if (!strncmp(p, "/dev_flash", 10))
		return -1;
	if (bad)
	{
		put(p, d, n / 2, 0);	/* half written */
		return -1;
	}
	put(p, d, n, 0);
	if (corrupt_at && opn == corrupt_at && n)
	{
		f = find(p);
		f->d[n / 2] ^= 0x5A;
	}
	return 0;
}

static int f_rename(const char *a, const char *b)
{
	mf_t *f;

	nops++;
	nwrites++;
	if (step())
		return -1;
	f = find(a);
	if (!f || (find(b) && !rename_replaces))
		return -1;
	if (find(b) && find(b) != f)
		drop(find(b));
	snprintf(f->key, sizeof f->key, "%s", b);
	return 0;
}

static int f_unlink(const char *p)
{
	mf_t *f;

	nops++;
	nwrites++;
	if (step())
		return -1;
	f = find(p);
	if (!f || f->dir)
		return -1;
	drop(f);
	return 0;
}

static int f_rmdir(const char *p)
{
	mf_t *f;

	nops++;
	nwrites++;
	if (step())
		return -1;
	f = find(p);
	if (!f || !f->dir)
		return -1;
	drop(f);
	return 0;
}

static int f_exists(const char *p)
{
	nops++;
	return find(p) != NULL;
}

/* ------------------------------------------------------------------ the console */
#define VSH_N		5000
#define MOD_N		3001
#define FONT_N		2049
static unsigned char vsh[VSH_N], mod[MOD_N], font[FONT_N];
static char vsh_sha[65], mod_sha[65], font_sha[65];
static xmb_vsh_t table[] = { { VSH_N, vsh_sha, "the test VSH" }, { 0, 0, 0 } };
static const xmb_pins_t pins = { table, mod_sha, MOD_N, font_sha, FONT_N };
static const xmb_ops_t ops = { &pins, f_read, f_size, f_write, f_rename, f_unlink, f_rmdir, f_exists, NULL };

static void hex_of(const void *d, unsigned long long n, char out[65])
{
	sha256_t s;
	unsigned char h[32];

	sha256_init(&s);
	sha256_add(&s, d, n);
	sha256_end(&s, h);
	sha256_hex(h, out);
}

static void fill(unsigned char *d, int n, unsigned seed)
{
	int i;

	for (i = 0; i < n; i++)
	{
		seed = seed * 1103515245u + 12345u;
		d[i] = (unsigned char)(seed >> 16);
	}
}

enum { WM_NONE, WM_PLUGIN, WM_LIST };

/* a console: vsh 0 = the tested one, 1 = missing, 2 = another size, 3 = same size, other bytes */
static void console(int vshk, int wm)
{
	reset();
	if (vshk == 0)
		put(XMB_VSH, vsh, VSH_N, 0);
	else if (vshk == 2)
		put(XMB_VSH, vsh, VSH_N - 1, 0);
	else if (vshk == 3)
	{
		unsigned char v2[VSH_N];

		memcpy(v2, vsh, VSH_N);
		v2[1234] ^= 1;
		put(XMB_VSH, v2, VSH_N, 0);
	}
	put(XMB_SRC_MODULE, mod, MOD_N, 0);
	put(XMB_SRC_FONT, font, FONT_N, 0);
	put("/dev_hdd0/plugins", "", 0, 1);
	put("/dev_hdd0/tmp", "", 0, 1);
	if (wm == WM_PLUGIN)
		put(XMB_WM_PLUGIN, "SCE", 3, 0);
	if (wm == WM_LIST)
		put("/dev_hdd0/boot_plugins.txt", "/dev_hdd0/plugins/webftp_server.sprx\n", 37, 0);
}

static void script(const char *t)
{
	if (t)
		put(XMB_SCRIPT, t, strlen(t), 0);
}

/* the script's bytes, NUL-ended, or NULL when there is none */
static char *script_now(void)
{
	static char b[XMB_SCRIPT_MAX + 1];
	mf_t *f = find(XMB_SCRIPT);

	if (!f)
		return NULL;
	memcpy(b, f->d, f->n);
	b[f->n] = 0;
	return b;
}

static int is_text(const char *want)
{
	const char *s = script_now();

	if (!want)
		return s == NULL;
	return s && strlen(s) == strlen(want) && !strcmp(s, want);
}

static int file_is(const char *p, const unsigned char *d, unsigned long long n)
{
	mf_t *f = find(p);

	return f && !f->dir && f->n == n && !memcmp(f->d, d, n);
}

static int temps_left(void)
{
	return find(XMB_SCRIPT_NEW) || find(XMB_SCRIPT_OLD) || find(XMB_MODULE XMB_TMP_SUFFIX) || find(XMB_FONT XMB_TMP_SUFFIX);
}

static int face_files(void)
{
	return file_is(XMB_MODULE, mod, MOD_N) && file_is(XMB_FONT, font, FONT_N);
}

/* everything on the disk, as one string (to see that nothing changed) */
static void snap(char out[65])
{
	sha256_t s;
	unsigned char h[32];
	int i, j, order[NF], n = 0;

	for (i = 0; i < NF; i++)
		if (mf[i].used)
			order[n++] = i;
	for (i = 1; i < n; i++)
		for (j = i; j > 0 && strcmp(mf[order[j - 1]].key, mf[order[j]].key) > 0; j--)
		{
			int t = order[j];

			order[j] = order[j - 1];
			order[j - 1] = t;
		}
	sha256_init(&s);
	for (i = 0; i < n; i++)
	{
		sha256_add(&s, mf[order[i]].key, strlen(mf[order[i]].key) + 1);
		sha256_add(&s, &mf[order[i]].dir, sizeof(int));
		sha256_add(&s, mf[order[i]].d, mf[order[i]].n);
	}
	sha256_end(&s, h);
	sha256_hex(h, out);
}

/* ------------------------------------------------------------------ the texts */
#define USER_CRLF	"echo first\r\nwait 5\r\n/mount.ps3/unmount\r\n"
#define USER_LF		"echo first\nwait 5\n/mount.ps3/unmount\n"
#define USER_CRLF_NOEND	"echo first\r\nwait 5"
#define USER_LF_NOEND	"echo first\nwait 5"
#define OTHER_BLOCKS	"# PRISM-AUTOSTART begin: x\r\ncopy a=b\r\n# PRISM-AUTOSTART end\r\n# PRISM-APP-SETUP begin\nmap x=y\n# PRISM-APP-SETUP end\n"

static char *cat(const char *a, const char *b, const char *c)
{
	static char buf[4][8192];
	static int k;
	char *o = buf[k++ & 3];

	snprintf(o, 8192, "%s%s%s", a, b, c ? c : "");
	return o;
}

static int do_on(void)
{
	char m[256];

	return xmb_on(&ops, xmb_gate(&ops), 0, m, sizeof m);
}

static int do_off(void)
{
	char m[256];

	return xmb_off(&ops, m, sizeof m);
}

/* ------------------------------------------------------------------ the tests */
static void t_block_text(void)
{
	ok("T01 the block is step5.py's BLOCK_EARLY, byte for byte", !strcmp(xmb_block_early, STEP5_BLOCK_EARLY),
		"xmb_block_early differs from tools/step5.py BLOCK_EARLY");
	console(0, WM_PLUGIN);
	ok("T02 On with no autoexec.bat: returns 0", do_on() == 0, "On failed");
	ok("T02 On with no autoexec.bat: the file is the block alone", is_text(STEP5_BLOCK_EARLY), script_now() ? script_now() : "(none)");
	ok("T02 the module and the font are in place, as shipped", face_files(), "not both there");
	ok("T02 state on", xmb_state(&ops) == 1, "state not on");
	console(0, WM_PLUGIN);
	script("");
	ok("T03 On with an empty autoexec.bat: the block alone", do_on() == 0 && is_text(STEP5_BLOCK_EARLY), "not the block alone");
	console(0, WM_PLUGIN);
	script(USER_CRLF);
	do_on();
	ok("T04 On, CRLF file of the user's: their bytes first, unchanged, then the block", is_text(cat(USER_CRLF, STEP5_BLOCK_EARLY, 0)),
		script_now() ? script_now() : "(none)");
	console(0, WM_PLUGIN);
	script(USER_LF);
	do_on();
	ok("T05 On, LF file: their bytes unchanged, then the block (CRLF)", is_text(cat(USER_LF, STEP5_BLOCK_EARLY, 0)), "differs");
	console(0, WM_PLUGIN);
	script(USER_CRLF_NOEND);
	do_on();
	ok("T06 On, CRLF file, no line end at the end: CRLF added, then the block", is_text(cat(USER_CRLF_NOEND, "\r\n", STEP5_BLOCK_EARLY)), "differs");
	console(0, WM_PLUGIN);
	script(USER_LF_NOEND);
	do_on();
	ok("T07 On, LF file, no line end at the end: LF added, then the block", is_text(cat(USER_LF_NOEND, "\n", STEP5_BLOCK_EARLY)), "differs");
	console(0, WM_PLUGIN);
	script(OTHER_BLOCKS);
	do_on();
	ok("T08 On next to Prism's OTHER blocks (AUTOSTART, APP-SETUP): they stay, byte for byte", is_text(cat(OTHER_BLOCKS, STEP5_BLOCK_EARLY, 0)), "differs");
	do_off();
	ok("T08 Off next to them: they stay, byte for byte", is_text(OTHER_BLOCKS), script_now() ? script_now() : "(none)");
}

static void t_old_form(void)
{
	/* step5.py's plain block ("wait user") between the user's lines */
	console(0, WM_PLUGIN);
	script(cat("echo a\r\n", STEP5_BLOCK, "echo b\r\n"));
	do_on();
	ok("T10 On over step5's old block: it goes, the user's lines stay in order, the early block at the end",
		is_text(cat("echo a\r\necho b\r\n", STEP5_BLOCK_EARLY, 0)), script_now() ? script_now() : "(none)");
	console(0, WM_PLUGIN);
	script(cat("echo a\r\n", STEP5_BLOCK, "echo b\r\n"));
	put(XMB_MODULE, mod, MOD_N, 0);
	ok("T11 Off takes step5's OLD (wait user) block out: the user's lines only", do_off() == 0 && is_text("echo a\r\necho b\r\n"),
		script_now() ? script_now() : "(none)");
	console(0, WM_PLUGIN);
	script(cat("echo a\n", STEP5_BLOCK_EARLY, "echo b\n"));
	ok("T12 Off takes the EARLY block out from the middle: the user's lines only", do_off() == 0 && is_text("echo a\necho b\n"), "differs");
	console(0, WM_PLUGIN);
	script(STEP5_BLOCK);
	put(XMB_MODULE, mod, MOD_N, 0);
	put(XMB_FONT, font, FONT_N, 0);
	put(XMB_MARKER, "", 0, 1);
	do_off();
	ok("T13 Off when our (old) block was all the file held: the file is deleted", is_text(NULL), "autoexec.bat still there");
	ok("T13 ... and the module, the font and the marker are gone", !find(XMB_MODULE) && !find(XMB_FONT) && !find(XMB_MARKER), "a file left behind");
	console(0, WM_PLUGIN);
	script(cat("\r\n", STEP5_BLOCK_EARLY, "\r\n"));
	do_off();
	ok("T14 Off when only blank lines are left: the file is deleted (step5.py remove)", is_text(NULL), "autoexec.bat still there");
	console(0, WM_PLUGIN);
	script("echo a\r\n" XMB_BEGIN ": broken\r\n/loadprx.ps3?prx=" XMB_MODULE "\r\n");
	{
		char before[65], after[65];

		snap(before);
		ok("T15 On with a begin line and no end line: refused", do_on() == -3, "not refused");
		snap(after);
		ok("T15 ... and nothing on the disk changed", !strcmp(before, after), "the disk changed");
	}
}

static void t_idempotent(void)
{
	char a[65], b[65];

	console(0, WM_PLUGIN);
	script(USER_CRLF);
	do_on();
	snap(a);
	nwrites = 0;
	ok("T20 On, On: the second returns 0", do_on() == 0, "second On failed");
	snap(b);
	ok("T20 On, On: the second writes nothing, the disk is the same", nwrites == 0 && !strcmp(a, b), "the second On wrote");
	do_off();
	snap(a);
	nwrites = 0;
	ok("T21 Off, Off: the second returns 0", do_off() == 0, "second Off failed");
	snap(b);
	ok("T21 Off, Off: the second writes nothing, the disk is the same", nwrites == 0 && !strcmp(a, b), "the second Off wrote");
	ok("T22 On then Off: the user's CRLF file is back, byte for byte", is_text(USER_CRLF), "differs");
	console(0, WM_PLUGIN);
	script(USER_LF);
	do_on();
	do_off();
	ok("T23 On then Off: the user's LF file is back, byte for byte", is_text(USER_LF), "differs");
	ok("T24 after Off: no module, font, marker or temporary file", !find(XMB_MODULE) && !find(XMB_FONT) && !find(XMB_MARKER) && !temps_left(),
		"a file left behind");
	console(0, WM_PLUGIN);
	put(XMB_MARKER, "", 0, 1);
	do_on();
	ok("T25 On removes a stale marker folder (else the face would never load)", !find(XMB_MARKER), "marker still there");
}

static void t_gate(void)
{
	/* Bananafuzzbuddy 12-04: no webMAN = a BLOCK (On refused); a vsh.self not in the table = a WARNING (On after a yes) */
	static const struct { int vshk, wm, want; const char *what; } g[] = {
		{ 1, WM_PLUGIN, XG_VSH, "no vsh.self" }, { 2, WM_PLUGIN, XG_VSH, "vsh.self another size" },
		{ 3, WM_PLUGIN, XG_VSH, "vsh.self the right size, another sha256" }, { 0, WM_NONE, XG_WEBMAN, "no webMAN MOD" },
		{ 3, WM_NONE, XG_WEBMAN, "no webMAN MOD, untested vsh.self" },
		{ 0, WM_PLUGIN, XG_OK, "webMAN's plugin file" }, { 0, WM_LIST, XG_OK, "webMAN in the boot plugin list only" },
	};
	char what[200], a[65], b[65], m[256];
	unsigned i;

	for (i = 0; i < sizeof g / sizeof g[0]; i++)
	{
		int r, t;
		xmb_view_t v;

		console(g[i].vshk, g[i].wm);
		script(USER_CRLF);
		r = xmb_gate(&ops);
		snprintf(what, sizeof what, "T30 gate, %s: %d", g[i].what, g[i].want);
		ok(what, r == g[i].want, "another answer");
		if (g[i].vshk == 2)
			ok("T31 a vsh.self of another size is not hashed (not read at all)", vsh_reads == 0, "it was read");
		/* the row pressed while off: the question (nothing written), or with no webMAN the reason (nothing written) */
		snap(a);
		xmb_visit(&ops, &v);
		nwrites = 0;
		t = xmb_toggle(&ops, &v, m, sizeof m);
		snap(b);
		snprintf(what, sizeof what, "T32 the row pressed while off (%s): %s, nothing written", g[i].what,
			g[i].want == XG_WEBMAN ? "no question, the reason" : "the On question");
		ok(what, nwrites == 0 && !strcmp(a, b) && !v.on && (g[i].want == XG_WEBMAN ? t != XMB_ASK && !strcmp(m, xmb_gate_why(XG_WEBMAN))
			&& strstr(m, "webMAN MOD") : t == XMB_ASK), m);
		if (g[i].want == XG_VSH)
		{
			nwrites = 0;
			r = xmb_on(&ops, XG_VSH, 0, m, sizeof m);
			snap(b);
			snprintf(what, sizeof what, "T33 untested VSH (%s): On without the yes is refused, nothing written", g[i].what);
			ok(what, r != 0 && nwrites == 0 && !strcmp(a, b), m);
			r = xmb_confirm(&ops, &v, m, sizeof m);
			snprintf(what, sizeof what, "T34 untested VSH (%s): after the yes, On (the user's lines, then the block)", g[i].what);
			ok(what, r == 0 && v.on && is_text(cat(USER_CRLF, STEP5_BLOCK_EARLY, 0)) && face_files(), m);
		}
		else if (g[i].want == XG_WEBMAN)
		{
			int r2;

			nwrites = 0;
			r = xmb_on(&ops, XG_WEBMAN, 1, m, sizeof m);
			r2 = xmb_confirm(&ops, &v, m, sizeof m);
			snap(b);
			snprintf(what, sizeof what, "T33 no webMAN (%s): On refused even with a yes, nothing written", g[i].what);
			ok(what, r != 0 && r2 != 0 && nwrites == 0 && !strcmp(a, b) && !v.on, m);
		}
		else
		{
			r = xmb_confirm(&ops, &v, m, sizeof m);
			ok("T34 tested VSH: the yes turns it on, and the message says how L1 keeps it off",
				r == 0 && v.on && strstr(m, XMB_L1_LINE) != NULL, m);
		}
	}
	ok("T39 the L1 line is Bananafuzzbuddy's, word for word", !strcmp(XMB_L1_LINE, "Hold L1 while signing in to keep the face off for that start."),
		XMB_L1_LINE);
	ok("T39 the warning says what happens (the coordinator's words, 12-04)", !strcmp(XMB_WARN_LINE, "Only tested on 4.93 CEX Cobra 8.5 (Evilnat). "
		"On other system software it may freeze the XMB at start-up. If that happens, restart; if it happens again, hold L1 while "
		"signing in, then turn it off here."), XMB_WARN_LINE);
	/* Off works whatever the gate says */
	{
		xmb_view_t v;

		console(0, WM_PLUGIN);
		script(USER_CRLF);
		do_on();
		find(XMB_VSH)->d[77] ^= 1;	/* the system software changed */
		xmb_visit(&ops, &v);
		ok("T35 face on, the VSH now untested: shown on", v.on == 1 && v.gate == XG_VSH, "not shown on");
		xmb_toggle(&ops, &v, m, sizeof m);
		ok("T35 ... and the row takes it OFF at once: the user's file back, the files gone", !v.on && is_text(USER_CRLF) && !find(XMB_MODULE)
			&& !find(XMB_FONT), m);
		console(0, WM_NONE);
		script(cat(USER_LF, STEP5_BLOCK, 0));
		put(XMB_MODULE, mod, MOD_N, 0);
		xmb_visit(&ops, &v);
		xmb_toggle(&ops, &v, m, sizeof m);
		ok("T36 Off with no webMAN (On blocked), old block: taken out", is_text(USER_LF) && !find(XMB_MODULE), m);
	}
	/* one hash per visit */
	{
		xmb_view_t v;

		console(0, WM_PLUGIN);
		xmb_visit(&ops, &v);
		xmb_toggle(&ops, &v, m, sizeof m);
		xmb_confirm(&ops, &v, m, sizeof m);
		ok("T37 visit, press, yes: on", v.on == 1, m);
		xmb_toggle(&ops, &v, m, sizeof m);
		xmb_toggle(&ops, &v, m, sizeof m);
		xmb_confirm(&ops, &v, m, sizeof m);
		ok("T37 a visit, four presses and two yeses read vsh.self once", vsh_reads == 1, "read more than once");
	}
	/* a start that hung: the marker is there, nothing loads; shown "stopped", and On (after its question) loads it again */
	{
		xmb_view_t v;

		console(3, WM_PLUGIN);
		script(USER_CRLF);
		xmb_visit(&ops, &v);
		xmb_confirm(&ops, &v, m, sizeof m);
		put(XMB_MARKER, "", 0, 1);
		xmb_visit(&ops, &v);
		ok("T38 marker left by a start that hung: shown stopped, not on", xmb_state(&ops) == 2 && v.stopped && !v.on, "not stopped");
		nwrites = 0;
		ok("T38 ... the row asks (nothing written)", xmb_toggle(&ops, &v, m, sizeof m) == XMB_ASK && nwrites == 0, m);
		xmb_confirm(&ops, &v, m, sizeof m);
		ok("T38 ... and the yes turns it on again: the marker gone", v.on && !v.stopped && !find(XMB_MARKER), m);
	}
}

static void t_pins(void)
{
	static const xmb_vsh_t real[] = { XMB_VSH_TABLE };
	char m[256];

	ok("T40 xmb_pins.h: the module pin is lr/vshplug build/mod39/mod39.sprx", !strcmp(XMB_PIN_MODULE, WANT_MODULE_SHA)
		&& XMB_PIN_MODULE_SIZE == WANT_MODULE_SIZE, XMB_PIN_MODULE);
	ok("T40 xmb_pins.h: the font pin is build/face/font_cov.bin", !strcmp(XMB_PIN_FONT, WANT_FONT_SHA) && XMB_PIN_FONT_SIZE == WANT_FONT_SIZE,
		XMB_PIN_FONT);
	ok("T41 the VSH table: the E01's 4.93 CEX Cobra 8.5 vsh.self, 3136560 bytes, 4135c4a5...", real[0].size == 3136560ULL && real[0].sha
		&& !strcmp(real[0].sha, "4135c4a5afa2e1ea59676685319d52ef51aa9df1b48b532b098309b922e471d6") && real[1].sha == NULL, "differs");
	/* a shipped file that is not the pinned build: refused before anything is written */
	console(0, WM_PLUGIN);
	find(XMB_SRC_MODULE)->d[9] ^= 1;
	nwrites = 0;
	ok("T42 a shipped module that is not the pinned build: On refused, nothing written", do_on() == -2 && nwrites == 0 && is_text(NULL), "not refused");
	console(0, WM_PLUGIN);
	find(XMB_SRC_FONT)->n--;
	nwrites = 0;
	ok("T42 a shipped font of another size: On refused, nothing written", do_on() == -2 && nwrites == 0, "not refused");
	/* the default */
	ok("T43 XMB_FACE_DEFAULT_ON is 0 (Off until the user turns it on)", XMB_FACE_DEFAULT_ON == 0, "it is not 0");
	console(0, WM_PLUGIN);
	nops = 0;
	xmb_default(&ops, XMB_FACE_DEFAULT_ON, m, sizeof m);
	ok("T43 the start with the default: nothing asked, nothing written", nops == 0 && is_text(NULL) && !find(XMB_DEFAULT_DONE), "it did something");
	xmb_default(&ops, 1, m, sizeof m);
	ok("T44 default on (flipped): the first start turns it on once", xmb_state(&ops) == 1 && find(XMB_DEFAULT_DONE), m);
	do_off();
	xmb_default(&ops, 1, m, sizeof m);
	ok("T44 ... and a user's Off is not undone at the next start", xmb_state(&ops) == 0 && is_text(NULL), "turned on again");
}

/* ------------------------------------------------------------------ faults */
static int run_on(void)
{
	char m[256];

	return xmb_on(&ops, XG_OK, 0, m, sizeof m);
}

static void t_faults(void)
{
	const char *old = cat("echo a\r\n", STEP5_BLOCK, "echo b\r\n"), *want = cat("echo a\r\necho b\r\n", STEP5_BLOCK_EARLY, 0);
	char oldc[8192], wantc[8192], d[300];
	int total;
	volatile int k, mode;

	snprintf(oldc, sizeof oldc, "%s", old);
	snprintf(wantc, sizeof wantc, "%s", want);
	/* On: how many ops a clean run takes */
	console(0, WM_PLUGIN);
	script(oldc);
	opn = 0;
	run_on();
	total = opn;
	ok("T50 a clean On ends as wanted", is_text(wantc) && face_files(), "differs");
	for (mode = 0; mode < 3; mode++)
		for (k = 1; k <= total + 1; k++)
		{
			volatile int r = 0, crashed = 0;
			const char *s;

			console(0, WM_PLUGIN);
			script(oldc);
			if (mode == 0)
				fail_at = k;
			else if (mode == 1)
				corrupt_at = k;
			else
				crash_at = k;
			if (setjmp(crash_jb) == 0)
				r = run_on();
			else
				crashed = 1;
			fail_at = corrupt_at = crash_at = 0;
			s = script_now();
			snprintf(d, sizeof d, "%s at op %d: r=%d, autoexec.bat %s", mode == 0 ? "fail" : mode == 1 ? "corrupt" : "crash", k, r,
				!s ? "MISSING" : !strcmp(s, oldc) ? "old" : !strcmp(s, wantc) ? "new" : "OTHER");
			/* a crash between the two renames leaves no autoexec.bat, the old one whole under its aside name: the next
			 * start's recover puts it back (T54) */
			ok("T51 On, one fault: autoexec.bat is the old file or the new one, whole (or, after a crash, the old one aside)",
				(s && (!strcmp(s, oldc) || !strcmp(s, wantc))) || (crashed && !s && file_is(XMB_SCRIPT_OLD, (const unsigned char *)oldc, strlen(oldc))), d);
			if (!crashed && r != 0)
				ok("T52 On that failed: autoexec.bat is the old file", s && !strcmp(s, oldc), d);
			if (s && !strcmp(s, wantc))
				ok("T53 our block is in only with the pinned module and font in place", face_files(), d);
			xmb_recover(&ops);
			s = script_now();
			ok("T54 after the next start's recover: old or new, whole, and no temporary file", s && (!strcmp(s, oldc) || !strcmp(s, wantc))
				&& !temps_left(), d);
		}
	/* Off */
	console(0, WM_PLUGIN);
	script(oldc);
	run_on();
	opn = 0;
	do_off();
	total = opn;
	for (mode = 0; mode < 3; mode++)
		for (k = 1; k <= total + 1; k++)
		{
			volatile int r = 0, crashed = 0;
			const char *s;

			console(0, WM_PLUGIN);
			script(oldc);
			run_on();
			if (mode == 0)
				fail_at = opn + k;
			else if (mode == 1)
				corrupt_at = opn + k;
			else
				crash_at = opn + k;
			if (setjmp(crash_jb) == 0)
				r = do_off();
			else
				crashed = 1;
			fail_at = corrupt_at = crash_at = 0;
			s = script_now();
			snprintf(d, sizeof d, "Off, %s at op %d: r=%d, autoexec.bat %s", mode == 0 ? "fail" : mode == 1 ? "corrupt" : "crash", k, r,
				!s ? "MISSING" : !strcmp(s, "echo a\r\necho b\r\n") ? "user" : !strcmp(s, wantc) ? "on" : "OTHER");
			ok("T55 Off, one fault: autoexec.bat is the on file or the user's, whole (or, after a crash, the on file aside)",
				(s && (!strcmp(s, wantc) || !strcmp(s, "echo a\r\necho b\r\n"))) || (crashed && !s && file_is(XMB_SCRIPT_OLD, (const unsigned char *)wantc, strlen(wantc))), d);
			xmb_recover(&ops);
			s = script_now();
			ok("T55 Off, one fault, then recover: the on file or the user's, whole", s && (!strcmp(s, wantc) || !strcmp(s, "echo a\r\necho b\r\n")), d);
			if (!crashed && r == 0)
				ok("T56 Off that returned 0: the user's lines, no face file", s && !strcmp(s, "echo a\r\necho b\r\n") && !find(XMB_MODULE)
					&& !find(XMB_FONT), d);
			xmb_recover(&ops);
			ok("T57 Off then recover: no temporary file", !temps_left(), d);
		}
}

int main(void)
{
	fill(vsh, VSH_N, 1);
	fill(mod, MOD_N, 2);
	fill(font, FONT_N, 3);
	hex_of(vsh, VSH_N, vsh_sha);
	hex_of(mod, MOD_N, mod_sha);
	hex_of(font, FONT_N, font_sha);
	t_block_text();
	t_old_form();
	t_idempotent();
	t_gate();
	t_pins();
	t_faults();
	rename_replaces = 1;	/* the fault runs again with renames that replace: nothing may rely on either rule */
	t_faults();
	printf("xmb_test: %d checks, %d FAILED\n", checks, fails);
	return fails ? 1 : 0;
}
