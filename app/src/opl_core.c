/* See opl_core.h. No console calls here: host/opl_test.py builds this file on the PC. */
#include <stdio.h>
#include <string.h>
#include "opl_core.h"

/* gxemu: lr/opl/carrier/out/release_086 (SHIPSET_086.md section 1), served OPL's menu and GTA SA on the E01 (11-28,
 * 11-29). hwemu: 0.86.1, opl3f from release_087_a01 (SHIPSET_087_A01.md): the CECHA01 tester's 0.86 log (11-29) showed
 * the A01 emulator reading 16 sectors from the one asked for (16 commands, the card's MBR served from window 15: no
 * games) and our SET_ADDRESS reaching its Bluetooth (no pads). Its HDD copy keeps the 0.86 file name: opl_files()
 * replaces any file there that is not this build. build_app.sh refuses a package whose helpers are not these, or whose
 * pins (lr/out/lr_opl_3e_g5.tested, lr_opl_3f_hw.tested) say otherwise, and refuses the superseded opl3c and opl3e-A01. */
static const opl_helper_t helpers[2] = {
	{ OPL_GX, "/dev_hdd0/game/PRSM00001/USRDIR/setup/prism_opl_gx.bin", "/dev_hdd0/tmp/prism_opl3e_gx.bin",
	  "/dev_flash/ps2emu/ps2gxemu_stage2.bin", "/dev_hdd0/tmp/prism_lr.cfg",
	  "5ecf33baf7fbe8737a1760fdf21196a3d126aee82140d8995a0414c97f416960" },
	{ OPL_HW, "/dev_hdd0/game/PRSM00001/USRDIR/setup/prism_opl_hw.bin", "/dev_hdd0/tmp/prism_opl3e_hw.bin",
	  "/dev_flash/ps2emu/ps2hwemu_stage2.bin", "/dev_hdd0/tmp/prism_a01.cfg",
	  "6280d1516c291da8b85bdcde24c899e22951167d1a5661cf354158ec99c6f254" },
};

int opl_emu_for(int family, int ps2_ok)
{
	if (!ps2_ok)
		return OPL_NONE;
	/* family 3 = netemu (no PS2 hardware); 0 = a model not read: which emulator Cobra runs is not known, so neither */
	return family == 2 ? OPL_GX : family == 1 ? OPL_HW : OPL_NONE;
}

const opl_helper_t *opl_helper(int emu)
{
	return emu == OPL_GX ? &helpers[0] : emu == OPL_HW ? &helpers[1] : NULL;
}

int opl_trigger(char out[OPL_TRIG_SZ], int lun)
{
	int n;

	if (lun < 0 || lun > 2)
		return -1;
	memset(out, '\n', OPL_TRIG_SZ);
	n = snprintf(out, OPL_TRIG_SZ, "PRISMLR1\nmode=opl\nlun=%d\n", lun);
	out[n] = '\n';	/* snprintf's 0 back to the padding */
	return 0;
}

static int lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

int opl_is_carrier(const char *path)
{
	const char *leaf = strrchr(path, '/'), *w = OPL_ISO_NAME;

	leaf = leaf ? leaf + 1 : path;
	for (; *leaf && *w; leaf++, w++)
		if (lower((unsigned char)*leaf) != lower((unsigned char)*w))
			return 0;
	return !*leaf && !*w;
}

int opl_lun_of(const game_t *g)
{
	const char *p = g->path;

	if (g->kind != KIND_OPL || strncmp(p, "opl:lun=", 8) || p[8] < '0' || p[8] > '2' || p[9])
		return -1;
	return p[8] - '0';
}

int opl_add_entries(game_t *list, int n, int max, int emu, u64 size)
{
	static const char *const where[3] = { "Memory Stick", "SD card", "CompactFlash" };
	int s, i;

	if (emu != OPL_GX && emu != OPL_HW)
		return n;
	for (s = 0; s < 3 && n < max; s++)
	{
		int has = 0;
		game_t *g;

		for (i = 0; i < n && !has; i++)
			if (list[i].where == 1 && list[i].slot == s && list[i].kind < 4)
				has = 1;
		if (!has)
			continue;
		g = &list[n++];
		memset(g, 0, sizeof *g);
		/* the name is what the app and the XMB face show (the face reads it from GAMES_LIST, and knows nothing of the
		   console): on a CECHA / CECHB it says that OPL has not run on one */
		snprintf(g->name, sizeof g->name, "OPL (%s)%s", where[s], emu == OPL_HW ? ", untested on CECHA/CECHB" : "");
		snprintf(g->path, sizeof g->path, OPL_PATH_FMT, s);
		g->kind = KIND_OPL;
		g->where = 2;		/* the carrier is on the hard disk; the games are on the card in g->slot */
		g->slot = (u8)s;
		g->size = size;
	}
	return n;
}
