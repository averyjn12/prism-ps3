/* Prism on non-BC consoles: src/ne_install.c on the PC, against an in-memory console whose flash fails at every step.
 * Run by host/ne_test.sh.
 *
 * The stand-in:
 *   - /dev_flash/ps2emu/X and /dev_blind/ps2emu/X are ONE file (one partition, two mounts); /dev_flash is read-only;
 *     /dev_blind is there only while blind(1) holds it (webMAN /dev_blind?1);
 *   - every op (read, write, rename, unlink, mkdir, blind) is numbered; a run can make op k FAIL (an error return),
 *     write SHORT (op k reports a whole write but keeps one byte less: a failing flash), or CRASH before op k (the
 *     power goes: nothing after it happens; the next "boot" has /dev_blind closed and runs ne_recover);
 *   - a file renamed onto the flash path that was not read back after its last write is recorded (a session's
 *     "a swap that does not verify before replacing the flash file").
 * Invariants after every fault:
 *   I1  the flash file is the original or the NE file, unless the call said "open Prism again";
 *   I2  ne_recover (no faults) leaves the original or the NE file, readable, with no ne_old / ne_new left;
 *   I3  a clean Install afterwards puts exactly the NE file in place (and Remove the original);
 *   I4  no unverified file was ever renamed onto the flash path. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "ne_install.h"
#include "sha256.h"

static int checks, fails;

static void ok(const char *what, int good, const char *detail)
{
	checks++;
	if (!good)
		fails++;
	if (!good)
		printf("FAIL %s: %s\n", what, detail);
}

/* ------------------------------------------------------------------ the stand-in console */
#define NF	32
typedef struct
{
	char key[160];
	unsigned char *d;
	unsigned long long n;
	int used, verified;
} mf_t;
static mf_t mf[NF];
static int blind_on, opn, fail_at, short_at, crash_at, unverified_renames, blind_refused;
static jmp_buf crash_jb;
static char lastlog[8][200];
static int nlog;

/* "/dev_flash/ps2emu/x" and "/dev_blind/ps2emu/x" -> "FLASH:/ps2emu/x"; ro = 1 for /dev_flash; blind = 1 for /dev_blind */
static const char *key(const char *p, int *ro, int *blind)
{
	static char k[160];

	*ro = *blind = 0;
	if (!strncmp(p, "/dev_flash/", 11))
	{
		*ro = 1;
		snprintf(k, sizeof k, "FLASH:%s", p + 10);
	}
	else if (!strncmp(p, "/dev_blind/", 11))
	{
		*blind = 1;
		snprintf(k, sizeof k, "FLASH:%s", p + 10);
	}
	else
		snprintf(k, sizeof k, "%s", p);
	return k;
}

static mf_t *find(const char *k)
{
	int i;

	for (i = 0; i < NF; i++)
		if (mf[i].used && !strcmp(mf[i].key, k))
			return &mf[i];
	return NULL;
}

static void put(const char *k, const unsigned char *d, unsigned long long n)
{
	mf_t *f = find(k);
	int i;

	if (!f)
		for (i = 0; i < NF && !f; i++)
			if (!mf[i].used)
				f = &mf[i];
	free(f->d);
	snprintf(f->key, sizeof f->key, "%s", k);
	f->d = malloc(n ? n : 1);
	memcpy(f->d, d, n);
	f->n = n;
	f->used = 1;
	f->verified = 0;
}

static void reset(void)
{
	int i;

	for (i = 0; i < NF; i++)
	{
		free(mf[i].d);
		memset(&mf[i], 0, sizeof mf[i]);
	}
	blind_on = opn = fail_at = short_at = crash_at = unverified_renames = nlog = blind_refused = 0;
}

/* 1 = this op fails; a crash leaves through crash_jb before the op happens */
static int step(void)
{
	opn++;
	if (crash_at && opn == crash_at)
		longjmp(crash_jb, 1);
	return fail_at && opn == fail_at;
}

static int t_read(const char *p, unsigned char **d, unsigned long long *n)
{
	int ro, bl;
	mf_t *f = find(key(p, &ro, &bl));

	if (step() || !f || (bl && !blind_on))
		return -1;
	*d = malloc(f->n ? f->n : 1);
	memcpy(*d, f->d, f->n);
	*n = f->n;
	f->verified = 1;
	return 0;
}

static int t_write(const char *p, const unsigned char *d, unsigned long long n)
{
	int ro, bl, sh;
	const char *k = key(p, &ro, &bl);

	sh = short_at && opn + 1 == short_at;
	if (step() || ro || (bl && !blind_on))
		return -1;
	put(k, d, sh && n ? n - 1 : n);
	return 0;
}

static int t_rename(const char *a, const char *b)
{
	int ro, bl, ro2, bl2;
	char ka[160];
	mf_t *f;

	snprintf(ka, sizeof ka, "%s", key(a, &ro, &bl));
	const char *kb = key(b, &ro2, &bl2);
	if (step() || ro || ro2 || ((bl || bl2) && !blind_on) || !(f = find(ka)) || find(kb))
		return -1;
	if (!strcmp(kb, "FLASH:/ps2emu/ps2_netemu.self") && !f->verified)
		unverified_renames++;
	snprintf(f->key, sizeof f->key, "%s", kb);
	return 0;
}

static int t_unlink(const char *p)
{
	int ro, bl;
	mf_t *f = find(key(p, &ro, &bl));

	if (step() || ro || (bl && !blind_on) || !f)
		return -1;
	free(f->d);
	memset(f, 0, sizeof *f);
	return 0;
}

static int t_exists(const char *p)
{
	int ro, bl;
	mf_t *f = find(key(p, &ro, &bl));

	return f && !(bl && !blind_on);
}

static int t_mkdir(const char *p)
{
	(void)p;
	return step() ? -1 : 0;
}

static int t_blind(int on)
{
	if (step() || (on && blind_refused))
		return -1;
	blind_on = on;
	return 0;
}

static void t_log(const char *s)
{
	snprintf(lastlog[nlog++ % 8], sizeof lastlog[0], "%s", s);
}

/* ------------------------------------------------------------------ the files */
#define SZ	6000
static unsigned char STOCK[SZ], NE[SZ + 77], OLDNE[SZ + 33], OTHER[SZ];
static char h_stock[65], h_ne[65], h_old[65];
static const char *older[] = { h_old, NULL };
static ne_pins_t pins = { h_stock, h_ne, older };
static const ne_ops_t ops = { &pins, t_read, t_write, t_rename, t_unlink, t_exists, t_mkdir, t_blind, t_log };

static void hex(const unsigned char *d, unsigned long long n, char out[65])
{
	sha256_t s;
	unsigned char h[32];

	sha256_init(&s);
	sha256_add(&s, d, n);
	sha256_end(&s, h);
	sha256_hex(h, out);
}

/* what /dev_flash/ps2emu holds: 'S' original, 'N' NE, 'O' older NE, 'U' unknown, '-' missing; leftovers counted */
static char flash_is(int *leftovers)
{
	mf_t *f = find("FLASH:/ps2emu/ps2_netemu.self");

	if (leftovers)
		*leftovers = !!find("FLASH:/ps2emu/ne_old.self") + !!find("FLASH:/ps2emu/ne_new.self");
	if (!f)
		return '-';
	if (f->n == sizeof STOCK && !memcmp(f->d, STOCK, f->n))
		return 'S';
	if (f->n == sizeof NE && !memcmp(f->d, NE, f->n))
		return 'N';
	if (f->n == sizeof OLDNE && !memcmp(f->d, OLDNE, f->n))
		return 'O';
	return 'U';
}

static void console(char flash, int with_backup)
{
	reset();
	put("FLASH:/ps2emu/ps2_netemu.self", flash == 'S' ? STOCK : flash == 'N' ? NE : flash == 'O' ? OLDNE : OTHER,
		flash == 'S' ? sizeof STOCK : flash == 'N' ? sizeof NE : flash == 'O' ? sizeof OLDNE : sizeof OTHER);
	if (with_backup)
		put(NE_BACKUP, STOCK, sizeof STOCK);
}

static char msg[300];

static int do_install(void)
{
	return ne_install(&ops, NE, sizeof NE, msg, sizeof msg);
}

static int do_remove(void)
{
	return ne_remove(&ops, msg, sizeof msg);
}

/* ------------------------------------------------------------------ the sweeps */
static int clean_ops(int (*fn)(void), char start, int backup)
{
	console(start, backup);
	fn();
	return opn;
}

static void after_fault(const char *what, int k, int r, char start, char goal)
{
	char d[400], f;
	int left, rr;

	f = flash_is(&left);
	snprintf(d, sizeof d, "op %d: returned %d (%s), flash '%c', leftovers %d", k, r, msg, f, left);
	/* I1: a good file in place, unless the call said a restart repairs it */
	ok(what, f == start || f == goal || (r < 0 && strstr(msg, "open Prism again")), d);
	/* a success is a success: the goal in place and nothing left over (an ne_old the next start deletes is allowed) */
	if (r > 0)
		ok(what, f == goal, d);
	/* I4 */
	ok(what, unverified_renames == 0, "a file not read back after its last write was renamed onto the flash path");
	/* I2: the next start */
	blind_on = 0;
	fail_at = short_at = crash_at = 0;
	rr = ne_recover(&ops, msg, sizeof msg);
	f = flash_is(&left);
	snprintf(d, sizeof d, "op %d: after ne_recover (%d: %s) flash '%c', leftovers %d", k, rr, msg, f, left);
	ok(what, (f == start || f == goal) && left == 0 && rr >= 0, d);
	/* I3: the operation done again, cleanly */
	rr = goal == 'N' ? do_install() : do_remove();
	f = flash_is(&left);
	snprintf(d, sizeof d, "op %d: then again: %d (%s), flash '%c', leftovers %d", k, rr, msg, f, left);
	ok(what, rr >= 0 && f == goal && left == 0 && unverified_renames == 0, d);
}

static void sweep(const char *name, int (*fn)(void), char start, char goal, int backup)
{
	int n = clean_ops(fn, start, backup), k, r;
	char what[120];

	for (k = 1; k <= n + 1; k++)
	{
		snprintf(what, sizeof what, "%s: FAIL at op %d", name, k);
		console(start, backup);
		fail_at = k;
		r = fn();
		after_fault(what, k, r, start, goal);

		snprintf(what, sizeof what, "%s: SHORT write at op %d", name, k);
		console(start, backup);
		short_at = k;
		r = fn();
		after_fault(what, k, r, start, goal);

		snprintf(what, sizeof what, "%s: CRASH before op %d", name, k);
		console(start, backup);
		crash_at = k;
		if (setjmp(crash_jb) == 0)
		{
			r = fn();
			crash_at = 0;
		}
		else
		{
			r = -99;
			snprintf(msg, sizeof msg, "the power went: open Prism again");
		}
		after_fault(what, k, r, start, goal);
	}
	printf("PASS-SWEEP %s: %d ops, every one failed, written short and crashed in turn\n", name, n);
}

int main(void)
{
	int i, r, left;
	char f;

	for (i = 0; i < SZ; i++)
	{
		STOCK[i] = (unsigned char)(i * 7 + 1);
		OTHER[i] = (unsigned char)(i * 13 + 5);
	}
	for (i = 0; i < (int)sizeof NE; i++)
		NE[i] = (unsigned char)(i * 11 + 3);
	for (i = 0; i < (int)sizeof OLDNE; i++)
		OLDNE[i] = (unsigned char)(i * 5 + 9);
	hex(STOCK, sizeof STOCK, h_stock);
	hex(NE, sizeof NE, h_ne);
	hex(OLDNE, sizeof OLDNE, h_old);

	/* the plain cases */
	console('S', 0);
	r = do_install();
	f = flash_is(&left);
	ok("install from the original", r == 1 && f == 'N' && left == 0 && !blind_on && find(NE_BACKUP) && find(NE_BACKUP)->n == sizeof STOCK
		&& !memcmp(find(NE_BACKUP)->d, STOCK, sizeof STOCK), msg);
	r = do_install();
	ok("install again: already there, nothing written", r == 0 && flash_is(NULL) == 'N', msg);
	ok("state: installed", ne_state(&ops) == NE_INSTALLED, "");
	r = do_remove();
	ok("remove: the original back", r == 1 && flash_is(&left) == 'S' && left == 0 && !blind_on, msg);
	r = do_remove();
	ok("remove again: already the original", r == 0 && flash_is(NULL) == 'S', msg);
	ok("state: stock", ne_state(&ops) == NE_STOCK, "");

	console('U', 0);
	i = opn;
	r = do_install();
	ok("install over an unknown netemu: refused, flash untouched, /dev_blind never opened", r == -3 && flash_is(NULL) == 'U' && !blind_on && !find(NE_BACKUP), msg);
	r = do_remove();
	ok("remove over an unknown netemu: refused", r == -3 && flash_is(NULL) == 'U', msg);
	console('S', 0);
	r = ne_install(&ops, OTHER, sizeof OTHER, msg, sizeof msg);
	ok("install of a damaged NE file: refused", r == -1 && flash_is(NULL) == 'S', msg);
	console('O', 0);
	ok("state: an older NE build is NE_OLDER (Update), not NE_INSTALLED", ne_state(&ops) == NE_OLDER, "");
	r = do_install();
	ok("install over an older NE build (no original kept): replaced", r == 1 && flash_is(NULL) == 'N' && !find(NE_BACKUP), msg);
	r = do_remove();
	ok("remove with no original kept: refused, the NE file stays", r == -4 && flash_is(NULL) == 'N', msg);
	console('S', 0);
	put(NE_BACKUP, OTHER, sizeof OTHER);
	r = do_install();
	ok("a damaged backup is replaced by the original before the swap", r == 1 && find(NE_BACKUP)->n == sizeof STOCK && !memcmp(find(NE_BACKUP)->d, STOCK, sizeof STOCK), msg);

	/* ne_recover's own cases */
	console('S', 1);
	ok("recover: nothing to do", ne_recover(&ops, msg, sizeof msg) == 0 && opn < 4, msg);
	console('U', 0);
	ok("recover: an unknown file with no leftovers is left alone", ne_recover(&ops, msg, sizeof msg) == 0 && flash_is(NULL) == 'U' && !blind_on, msg);
	console('S', 1);
	t_blind(1);
	t_unlink("/dev_blind/ps2emu/ps2_netemu.self");
	t_blind(0);
	r = ne_recover(&ops, msg, sizeof msg);
	ok("recover: the flash file gone, the original kept: put back", r == 1 && flash_is(&left) == 'S' && left == 0, msg);
	console('S', 0);
	t_blind(1);
	t_unlink("/dev_blind/ps2emu/ps2_netemu.self");
	t_blind(0);
	r = ne_recover(&ops, msg, sizeof msg);
	ok("recover: the flash file gone and nothing kept: says so (reinstall the CFW)", r == -3 && flash_is(NULL) == '-' && !blind_on, msg);
	console('S', 1);
	put("FLASH:/ps2emu/ne_old.self", STOCK, sizeof STOCK);
	blind_refused = 1;
	r = ne_recover(&ops, msg, sizeof msg);
	ok("recover: webMAN does not open /dev_blind: says so, nothing changed", r == -1 && flash_is(&left) == 'S' && left == 1, msg);

	/* every op of every operation: fails, writes short, crashes */
	sweep("install from the original", do_install, 'S', 'N', 0);
	sweep("install, original already kept", do_install, 'S', 'N', 1);
	sweep("install over an older NE build", do_install, 'O', 'N', 0);
	sweep("remove", do_remove, 'N', 'S', 1);

	printf("ne_install: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
