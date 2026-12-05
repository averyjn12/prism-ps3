/* Prism on non-BC consoles: the NE netemu on the console (ne_prism.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ppu-lv2.h>
#include <lv2/sysfs.h>
#include "ne_prism.h"
#include "ne_install.h"
#include "ne_cfg.h"
#include "ne_pins.h"
#include "webman.h"

static const char *const ne_older[] = { NE_PIN_NE16, NE_PIN_NE17, NE_PIN_NE18, NULL };	/* bench builds, and ne18 (test pkgs only) */
static const ne_pins_t ne_pins = { NE_PIN_STOCK, NE_PIN_CURRENT, ne_older };

static int p_read(const char *path, unsigned char **d, unsigned long long *n)
{
	sysFSStat st;
	s32 fd;
	u64 got = 0, at = 0;

	*d = NULL;
	if (sysFsStat(path, &st) != 0)
		return -1;
	*d = malloc(st.st_size ? st.st_size : 1);
	if (!*d)
		return -1;
	if (sysFsOpen(path, SYS_O_RDONLY, &fd, NULL, 0) != 0)
	{
		free(*d);
		*d = NULL;
		return -1;
	}
	while (at < (u64)st.st_size)
	{
		if (sysFsRead(fd, *d + at, (u64)st.st_size - at, &got) != 0 || got == 0)
			break;
		at += got;
	}
	sysFsClose(fd);
	if (at != (u64)st.st_size)
	{
		free(*d);
		*d = NULL;
		return -1;
	}
	*n = at;
	return 0;
}

static int p_write(const char *path, const unsigned char *d, unsigned long long n)
{
	s32 fd;
	u64 w = 0, at = 0;

	if (sysFsOpen(path, SYS_O_WRONLY | SYS_O_CREAT | SYS_O_TRUNC, &fd, NULL, 0) != 0)
		return -1;
	while (at < n)
	{
		if (sysFsWrite(fd, d + at, n - at, &w) != 0 || w == 0)
			break;
		at += w;
	}
	sysFsClose(fd);
	return at == n ? 0 : -1;
}

/* lv2 sys_fs_rename (syscall 812: Mamba lv2/include/lv2/syscall.h SYS_CELLFSRENAME); PSL1GHT has no wrapper */
static s32 sc_rename(const char *a, const char *b)
{
	lv2syscall2(812, (u64)(unsigned long)a, (u64)(unsigned long)b);
	return_to_user_prog(s32);
}

static int p_rename(const char *a, const char *b)
{
	return sc_rename(a, b) == 0 ? 0 : -1;
}

static int p_unlink(const char *p)
{
	return sysFsUnlink(p) == 0 ? 0 : -1;
}

static int p_exists(const char *p)
{
	sysFSStat st;

	return sysFsStat(p, &st) == 0;
}

static int p_mkdir(const char *p)
{
	if (p_exists(p))
		return 0;
	return sysFsMkdir(p, 0777) == 0 ? 0 : -1;
}

/* webMAN mounts the flash partition writable at /dev_blind (lr/netemu/tools/ne_bench.py, on the E01 and the slim) */
static int p_blind(int on)
{
	char resp[256];
	int i;

	if (wm_get(on ? "/dev_blind?1" : "/dev_blind?0", resp, sizeof resp) != 200)
		return -1;
	if (!on)
		return 0;
	for (i = 0; i < 20 && !p_exists("/dev_blind/ps2emu"); i++)
		usleep(100000);
	return p_exists("/dev_blind/ps2emu") ? 0 : -1;
}

static void p_log(const char *line)
{
	FILE *f = fopen(NE_INSTALL_LOG, "a");

	if (f)
	{
		fprintf(f, "%s\n", line);
		fclose(f);
	}
}

static const ne_ops_t ops = { &ne_pins, p_read, p_write, p_rename, p_unlink, p_exists, p_mkdir, p_blind, p_log };

int ne_prism_state(void)
{
	return ne_state(&ops);
}

int ne_ship_seen;	/* 0.90 */

int ne_prism_shipped(void)
{
	return p_exists(NE_SRC_SELF);
}

/* src to dst unless dst already holds the same bytes; 0 = dst holds them */
static int copy_same(const char *src, const char *dst)
{
	unsigned char *a = NULL, *b = NULL;
	unsigned long long an = 0, bn = 0;
	int r = -1;

	if (p_read(src, &a, &an))
		return -1;
	if (!p_read(dst, &b, &bn) && bn == an && !memcmp(a, b, an))
		r = 0;
	else if (!p_write(dst, a, an))
	{
		free(b);
		b = NULL;
		r = !p_read(dst, &b, &bn) && bn == an && !memcmp(a, b, an) ? 0 : -1;
	}
	free(a);
	free(b);
	return r;
}

int ne_prism_install(char *msg, int n)
{
	unsigned char *self = NULL;
	unsigned long long sn = 0;
	int r, bad = 0;
	char m2[200];

	p_log("--- Prism: Install PS2 netemu");
	if (p_read(NE_SRC_SELF, &self, &sn))
	{
		snprintf(msg, n, "PS2 netemu is not in this version of Prism: nothing was written.");	/* 0.90: none is shipped */
		return -1;
	}
	r = ne_install(&ops, self, sn, msg, n);
	free(self);
	if (r < 0)
		return r;
	/* what netemu starts need on the hard disk: the stand-in disc a USB game is served through, and the patches */
	sysFsUnlink(NE_BENCH_MARK);	/* 12-03: and no bench marker (ne_install.h) */
	sysFsMkdir("/dev_hdd0/PS2ISO", 0777);
	if (copy_same(NE_SRC_CARRIER, NE_CARRIER))
		bad = 1, p_log("could not copy the launcher image to " NE_CARRIER);
	if (copy_same(NE_SRC_CHT, NE_CHT))
		bad = 1, p_log("could not copy the patches to " NE_CHT);
	if (bad)
	{
		snprintf(m2, sizeof m2, "%s, but a file it needs could not be copied to the hard disk (prism_ne_install.log)", msg);
		snprintf(msg, n, "%s", m2);
	}
	return r;
}

int ne_prism_remove(char *msg, int n)
{
	int r;

	p_log("--- Prism: Remove PS2 netemu");
	r = ne_remove(&ops, msg, n);
	if (r >= 0)
		sysFsUnlink(NE_CFG_FILE);	/* nothing left for the module (it reads no cfg on stock netemu anyway) */
	return r;
}

int ne_prism_recover(char *msg, int n)
{
	return ne_recover(&ops, msg, n);
}

int ne_online_on(void)
{
	return !p_exists(NE_ONLINE_OFF);
}

int ne_online_set(int on)
{
	if (!on)
	{
		FILE *f = fopen(NE_ONLINE_OFF, "w");

		if (!f)
			return -1;
		fputs("1\n", f);
		fclose(f);
		return p_exists(NE_ONLINE_OFF) ? 0 : -1;
	}
	sysFsUnlink(NE_ONLINE_OFF);
	return p_exists(NE_ONLINE_OFF) ? -1 : 0;
}
