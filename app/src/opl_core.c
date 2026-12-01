/* See opl_core.h. No console calls here: host/opl_test.py builds this file on the PC. */
#include <stdio.h>
#include <string.h>
#include "opl_core.h"

/* 0.87 (G12, the OPL owner's hand-over lr/opl/HANDOFF_G12_TO_54.md): ONE helper serves every ready card, and OPL lists
 * them all. gxemu: lr_opl_4n_g5 (no GSM), E01 console run 3 12-01 15:56 PASS (both cards listed, Crazy Taxi .bin from CF
 * playing). hwemu: lr_opl_4_hw, PC-gated only; it keeps opl3f's two A01 fixes (the emulator reads 16 sectors from the
 * one asked for, so only the asked sector is a command; nothing on the bus until the emulator's own Bluetooth has a bulk
 * pipe). The HDD copies keep the 0.86 file names: opl_files() replaces any file there that is not this build.
 * build_app.sh refuses a package whose helpers are not these, or whose pins (lr/out/lr_opl_4n_g5.tested,
 * lr_opl_4_hw.tested) say otherwise, and refuses every superseded build (opl3c, opl3e, opl3f). */
static const opl_helper_t helpers[2] = {
	{ OPL_GX, "/dev_hdd0/game/PRSM00001/USRDIR/setup/prism_opl_gx.bin", "/dev_hdd0/tmp/prism_opl3e_gx.bin",
	  "/dev_flash/ps2emu/ps2gxemu_stage2.bin", "/dev_hdd0/tmp/prism_lr.cfg",
	  "37af2057e0f95b3d63629313fe1c70b2c97a2fd00c65f1d4ec2e668f183cda6d" },
	{ OPL_HW, "/dev_hdd0/game/PRSM00001/USRDIR/setup/prism_opl_hw.bin", "/dev_hdd0/tmp/prism_opl3e_hw.bin",
	  "/dev_flash/ps2emu/ps2hwemu_stage2.bin", "/dev_hdd0/tmp/prism_a01.cfg",
	  "dd6e20b1fa216f525624c0e818adde23e9e8fca10e0427d99f03123a72892c98" },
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

int opl_add_entry(game_t *list, int n, int max, int emu, u64 size, int lun)
{
	game_t *g;

	if ((emu != OPL_GX && emu != OPL_HW) || lun < 0 || lun > 2 || n >= max)
		return n;
	g = &list[n++];
	memset(g, 0, sizeof *g);
	/* 0.87 (G12, Bananafuzzbuddy 12-01): ONE entry. OPL shows every ready card's games, so it names no card. The name is what the
	   app and the XMB face show (the face reads it from GAMES_LIST). 0.86's ", untested on CECHA/CECHB" is gone: OPL ran on
	   the A01 tester's CECHA (11-29, 0.86.1) */
	snprintf(g->name, sizeof g->name, "OPL");
	snprintf(g->path, sizeof g->path, OPL_PATH_FMT, lun);
	g->kind = KIND_OPL;
	g->where = 2;		/* the carrier is on the hard disk; the games are on the cards */
	g->slot = (u8)lun;	/* the trigger's lun= (opl_lun_of): the first card read that holds a game OPL lists */
	g->size = size;
	return n;
}

/* ---- 0.87 (G12): which card files OPL for Prism lists. Read from the fork itself (WSL ~/opl_prism, OPL b3a2199 + the
 * G12 diff), 2026-12-01:
 *  - supportbase.c isValidIsoName: the name's last 4 characters are .iso / .zso / .bin, any case. "Old format" =
 *    length >= 17 with '_' at 4, '.' at 8 and 11 (SLUS_209.46.Name.iso): NameLen = length - 16, listed WITHOUT opening
 *    the file. Otherwise length >= 5: NameLen = length - 4. scanForISO skips NameLen > ISO_GAME_NAME_MAX (160).
 *  - scanForISO, a plain name: fileXioMount("iso:") and GetStartupExecName("iso:/SYSTEM.CNF;1") must succeed.
 *  - the iso: mount (modules/isofs/isofs.c ProbeZISO, for ANY extension): "ZISO" at byte 0 = a compressed image;
 *    otherwise the raw-CD header (00 FF x10 00, MSF 00 02 00, mode 1 or 2) = 2352-byte sectors, the 2048 bytes at +16
 *    (mode 1) or +24 (mode 2); otherwise 2048-byte sectors. One layout, never a second try.
 *  - ps2cnf.c ps2cnfGetBootFile (at most 1023 bytes) + supportbase.c GetStartupExecName: below.
 * Folders and split sets are the card reader's part (lr_fs.c lr_fs_list_opl). ---- */

static int c_space(int c)
{
	return c == ' ' || (c >= '\t' && c <= '\r');	/* isspace, "C" locale; a byte >= 0x80 is neither (EE char is signed) */
}

static int c_graph(int c)
{
	return c > ' ' && c < 0x7F;
}

static int ext_is(const char *x, const char *e)
{
	int i;

	for (i = 0; i < 4; i++)
		if (lower((unsigned char)x[i]) != e[i])
			return 0;
	return 1;
}

int opl_name_format(const char *name)
{
	size_t len = strlen(name);

	if (len < 5 || (!ext_is(name + len - 4, ".iso") && !ext_is(name + len - 4, ".zso") && !ext_is(name + len - 4, ".bin")))
		return 0;
	if (len >= 17 && name[4] == '_' && name[8] == '.' && name[11] == '.')
		return len - 16 > OPL_NAME_MAX ? 0 : OPL_FMT_OLD;
	return len - 4 > OPL_NAME_MAX ? 0 : OPL_FMT_PLAIN;
}

static const char cnf_eof;	/* ps2cnf.c's (const char *)-1, "unexpected end of file" */

/* ps2cnf.c CNFGetToken: skip white space, then key must follow exactly */
static const char *cnf_token(const char *p, const char *end, const char *key)
{
	for (; c_space((unsigned char)*p) && p < end; p++)
		;
	for (; *key; key++, p++)
	{
		if (p >= end || !*p)
			return &cnf_eof;
		if (*p != *key)
			return NULL;
	}
	return p;
}

/* ps2cnf.c CNFAdvanceLine */
static const char *cnf_line(const char *p, const char *end)
{
	for (; p < end; p++)
		if (*p == '\n')
			return p + 1 < end ? p + 1 : NULL;
	return NULL;
}

int opl_cnf_boot2(const char *cnf, int n)
{
	char b[OPL_CNF_MAX], key[OPL_CNF_PATH + 1], *k = key;
	const char *p, *start, *end;
	int size = n < OPL_CNF_MAX - 1 ? n : OPL_CNF_MAX - 1, i;

	if (size < 0)
		return 0;
	memcpy(b, cnf, (size_t)size);
	b[size] = 0;
	end = b + size;
	/* ps2cnfGetBootFile: the first line whose first word is BOOT2 (case as written) */
	start = b;
	while ((p = cnf_token(start, end, "BOOT2")) == NULL)
		if (!(start = cnf_line(start, end)))
			return 0;
	if (p == &cnf_eof)
		return 0;
	p = cnf_token(p, end, "=");
	if (p == &cnf_eof || !p)
		return 0;	/* NULL: the fork carries on with a NULL pointer (it checks -1 only): taken as not listed */
	/* CNFGetKey: white space, then the printable run; a byte that is neither stops the copy (the fork's loop spins on it
	   without moving until CNF_PATH_LEN_MAX) */
	for (; c_space((unsigned char)*p); p++)
		;
	if (!*p)
		return 0;
	memset(key, 0, sizeof key);
	for (i = 0; i < OPL_CNF_PATH && *p; i++)
	{
		if (c_graph((unsigned char)*p))
			*k++ = *p++;
		else if (c_space((unsigned char)*p))
			break;
	}
	/* GetStartupExecName: a ':', then past any '\', at least one character before ';' or the end */
	for (p = key; *p != ':'; p++)
		if (!*p)
			return 0;
	for (p++; *p == '\\'; p++)
		;
	return *p && *p != ';';
}

int opl_raw_hdr(const unsigned char s[16])
{
	int i;

	if (s[0] || s[11] || s[12] || s[13] != 2 || s[14] || (s[15] != 1 && s[15] != 2))
		return 0;
	for (i = 1; i < 11; i++)
		if (s[i] != 0xFF)
			return 0;
	return s[15] == 1 ? 16 : 24;
}

int opl_file_listed(const char *name, void *ctx, disc_rd rd)
{
	unsigned char h[16];
	char cnf[OPL_CNF_MAX];
	int f = opl_name_format(name), hdr, n;

	if (f == OPL_FMT_OLD)
		return 1;	/* listed unopened */
	if (f != OPL_FMT_PLAIN || rd(ctx, 0, h, 16))
		return 0;
	if (!memcmp(h, "ZISO", 4))
		return 1;	/* GAP: a compressed image's SYSTEM.CNF needs the ZSO inflater, which the app does not have */
	hdr = opl_raw_hdr(h);
	n = disc_cnf(ctx, rd, hdr ? 2352 : 2048, hdr, cnf, sizeof cnf);
	return n >= 0 && opl_cnf_boot2(cnf, n);
}
