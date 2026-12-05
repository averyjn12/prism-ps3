/* 0.90 (Bananafuzzbuddy 12-04: "i don't want to convert anyone's netemu's into mine"): a Prism that carries NO NE netemu
 * (build_app.sh NE_SHIP=0). Run by ne_test.sh.
 *   1. the SETTINGS netemu row (ne_gate.c ne_row), every state: without the SELF, Install / Update are never offered
 *      ("not in this version"), and Remove IS offered wherever an NE netemu (this Prism's or an older one) is in flash;
 *   2. src/ne_prism.c itself, on a stand-in disk with no USRDIR/setup/ps2_netemu_ne.self: Install refuses, and writes
 *      nothing, asks webMAN for nothing (no /dev_blind) and makes no lv2 call (no rename). Calibrated: with a SELF on the
 *      disk the same counters see Install read it.
 * Remove itself (ne_remove over NE_INSTALLED and NE_OLDER) needs no SELF; ne_install_test.c covers it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lv2/sysfs.h>
#include "ne_gate.h"
#include "ne_install.h"
#include "ne_prism.h"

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

/* ---- the stand-in disk: a few files; every open for writing, mkdir, unlink, webMAN request and lv2 call counted ---- */
#define NF	8
static struct { char path[200]; unsigned char *d; u64 n; int used; } mf[NF];
static struct { int f; u64 pos; } fds[16];
static int n_wopen, n_mkdir, n_unlink, n_wm, n_sc, n_self_reads;

static int find(const char *p)
{
	int i;

	for (i = 0; i < NF; i++)
		if (mf[i].used && !strcmp(mf[i].path, p))
			return i;
	return -1;
}

static void put(const char *p, const void *d, u64 n)
{
	int i = find(p);

	if (i < 0)
		for (i = 0; mf[i].used; i++)
			;
	free(mf[i].d);
	snprintf(mf[i].path, sizeof mf[i].path, "%s", p);
	mf[i].d = malloc(n ? n : 1);
	memcpy(mf[i].d, d, n);
	mf[i].n = n;
	mf[i].used = 1;
}

static void clear(void)
{
	int i;

	for (i = 0; i < NF; i++)
	{
		free(mf[i].d);
		memset(&mf[i], 0, sizeof mf[i]);
	}
	n_wopen = n_mkdir = n_unlink = n_wm = n_sc = n_self_reads = 0;
}

s32 sysFsOpen(const char *path, s32 oflags, s32 *fd, const void *arg, u64 argsize)
{
	int f = find(path), i;

	(void)arg;
	(void)argsize;
	if ((oflags & 3) != SYS_O_RDONLY)
		n_wopen++;
	if (f < 0)
		return -1;	/* nothing is ever created here */
	if (!strcmp(path, NE_SRC_SELF))
		n_self_reads++;
	for (i = 3; i < 16 && fds[i].f; i++)
		;
	fds[i].f = f + 1;
	fds[i].pos = 0;
	*fd = i;
	return 0;
}

s32 sysFsRead(s32 fd, void *ptr, u64 len, u64 *nread)
{
	int f = fds[fd].f - 1;
	u64 n = mf[f].n > fds[fd].pos ? mf[f].n - fds[fd].pos : 0;

	if (n > len)
		n = len;
	memcpy(ptr, mf[f].d + fds[fd].pos, n);
	fds[fd].pos += n;
	*nread = n;
	return 0;
}

s32 sysFsWrite(s32 fd, const void *ptr, u64 size, u64 *written)
{
	(void)fd;
	(void)ptr;
	(void)size;
	*written = 0;
	return -1;
}

s32 sysFsClose(s32 fd)
{
	fds[fd].f = 0;
	return 0;
}

s32 sysFsStat(const char *path, sysFSStat *st)
{
	int f = find(path);

	if (f < 0)
		return -1;
	memset(st, 0, sizeof *st);
	st->st_size = mf[f].n;
	return 0;
}

s32 sysFsMkdir(const char *path, s32 mode)
{
	(void)path;
	(void)mode;
	n_mkdir++;
	return -1;
}

s32 sysFsUnlink(const char *path)
{
	(void)path;
	n_unlink++;
	return -1;
}

s32 sysFsChmod(const char *path, s32 mode)
{
	(void)path;
	(void)mode;
	return 0;
}

long noship_syscall(int n, unsigned long a, unsigned long b)
{
	(void)n;
	(void)a;
	(void)b;
	n_sc++;
	return -1;
}

int wm_get(const char *url, char *resp, int resp_n)
{
	(void)url;
	(void)resp;
	(void)resp_n;
	n_wm++;
	return -1;
}

int main(void)
{
	static const struct { int cobra, ne, ship, want; } rows[] = {
		{ 0, NE_STOCK, 0, NE_ROW_NONE }, { 0, NE_INSTALLED, 0, NE_ROW_NONE }, { 0, NE_STOCK, 1, NE_ROW_NONE },
		{ 1, NE_STOCK, 0, NE_ROW_ABSENT }, { 1, NE_STOCK, 1, NE_ROW_INSTALL },
		{ 1, NE_INSTALLED, 0, NE_ROW_REMOVE }, { 1, NE_INSTALLED, 1, NE_ROW_REMOVE },
		{ 1, NE_OLDER, 0, NE_ROW_REMOVE }, { 1, NE_OLDER, 1, NE_ROW_UPDATE },
		{ 1, NE_UNKNOWN, 0, NE_ROW_NONE }, { 1, NE_UNKNOWN, 1, NE_ROW_NONE },
		{ 1, NE_MISSING, 0, NE_ROW_NONE }, { 1, NE_MISSING, 1, NE_ROW_NONE },
	};
	char msg[300], d[200];
	unsigned i;
	int r;

	for (i = 0; i < sizeof rows / sizeof rows[0]; i++)
	{
		r = ne_row(rows[i].cobra, rows[i].ne, rows[i].ship);
		snprintf(d, sizeof d, "cobra %d, netemu %d, SELF %s: row %d, want %d", rows[i].cobra, rows[i].ne, rows[i].ship ? "packed" : "NOT packed",
			r, rows[i].want);
		ok("N1 the netemu row", r == rows[i].want, d);
		if (!rows[i].ship)
			ok("N2 no SELF packed: Install / Update never offered", r != NE_ROW_INSTALL && r != NE_ROW_UPDATE, d);
	}
	ok("N3 no SELF packed, this Prism's NE in flash: Remove still offered", ne_row(1, NE_INSTALLED, 0) == NE_ROW_REMOVE, "not offered");
	ok("N3 no SELF packed, an older NE in flash: Remove offered (a tester goes back to stock)", ne_row(1, NE_OLDER, 0) == NE_ROW_REMOVE,
		"not offered");

	/* ne_prism.c on a disk without the SELF (the flash holds something: Install must not even look) */
	clear();
	put("/dev_flash/ps2emu/ps2_netemu.self", "SCE\0flash", 9);
	put(NE_SRC_CARRIER, "carrier", 7);
	ok("N4 no SELF packed: ne_prism_shipped() says so", ne_prism_shipped() == 0, "it says shipped");
	msg[0] = 0;
	r = ne_prism_install(msg, sizeof msg);
	snprintf(d, sizeof d, "r=%d, opens for writing %d, mkdir %d, unlink %d, webMAN requests %d, lv2 calls %d: %s", r, n_wopen, n_mkdir, n_unlink,
		n_wm, n_sc, msg);
	ok("N5 no SELF packed: Install refuses", r < 0, d);
	ok("N5 ... and writes nothing, asks webMAN for nothing (no /dev_blind), makes no lv2 call", n_wopen == 0 && n_mkdir == 0 && n_unlink == 0
		&& n_wm == 0 && n_sc == 0, d);
	ok("N5 ... and says the netemu is not in this version", strstr(msg, "not in this version") != NULL, msg);
	/* calibration: the same counters, with a SELF on the disk */
	clear();
	put(NE_SRC_SELF, "SCE\0ne", 6);
	put("/dev_flash/ps2emu/ps2_netemu.self", "SCE\0flash", 9);
	ok("N6 calibration: with a SELF on the disk, ne_prism_shipped() sees it", ne_prism_shipped() == 1, "not seen");
	ne_prism_install(msg, sizeof msg);
	ok("N6 calibration: with a SELF on the disk, Install reads it (the counters see the disk)", n_self_reads == 1, msg);
	printf("ne_noship_test: %d checks, %d FAILED\n", checks, fails);
	return fails ? 1 : 0;
}
