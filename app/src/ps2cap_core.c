/* See ps2cap_core.h. No console calls here: host/ps2cap_test.py builds this file on the PC. */
#include <string.h>
#include "ps2cap_core.h"
#include "sha256.h"

/* ps2_emu's unpack of the received block into its struct 0x500d68, which the kind-2 rebuild runs backwards.
 * Source: lr/research/ps2_block_per_console_2026-11-29.md section 9.1.2, "The unpack, which is also the rebuild table"
 * (ps2_emu.elf 0x1f7d8-0x1f9fc). host/ps2cap_test.py reads the same instructions out of ps2_emu.elf itself and fails if
 * this table differs from them. slot: see ps2cap_core.h. */
const ps2cap_map_t ps2cap_hw_map[] = {
	{ 0x000, 8,     0x040, 8 },	/* clock (std) */
	{ 0x008, 2,     0x070, 4 },	/* product code (stw) */
	{ 0x00A, 1,     0x074, 4 },	/* enter button (stw) */
	{ 0x00B, 1,     0x048, 4 },	/* boot type (stw) */
	{ 0x00C, 0x20,  0x04C, 0 },	/* title ID */
	{ 0x02C, 1,     0x06C, 4 },	/* virtual HDD (stw) */
	{ 0x02D, 1,     0x078, 4 },	/* language (stw) */
	{ 0x02E, 2,     0x080, 4 },	/* time zone (stw, sign-extended) */
	{ 0x030, 1,     0x07C, 4 },	/* summer time (stw) */
	{ 0x031, 1,     0x098, 8 },	/* net device (std) */
	{ 0x032, 0x21,  0x0A0, 0 },	/* Wi-Fi SSID */
	{ 0x053, 1,     0x0C8, 8 },	/* Wi-Fi security (std) */
	{ 0x054, 0x41,  0x0D0, 0 },	/* Wi-Fi key */
	{ 0x098, 0x80,  0x21C, 0 },	/* paired-controller records */
	{ 0x118, 2,     0x084, 4 },	/* colour space (stw) */
	{ 0x11A, 2,     0x088, 4 },	/* video-mode bits (stw) */
	{ 0x11C, 1,     0x08C, 4 },	/* video port (stw) */
	{ 0x11D, 1,     0x090, 4 },	/* sound type (stw) */
	{ 0x11E, 0x100, 0x118, 0 },	/* both memory card slot names */
	{ 0x220, 4,     0x038, 4 },	/* screensaver start */
	{ 0x224, 1,     0x829, 1 },	/* network enabled */
	{ 0x225, 1,     0x828, 1 },	/* AOSS flag */
	{ 0x226, 0x188, 0x6A0, 0 },	/* AOSS SSIDs and keys */
	{ 0x3AE, 1,     0x82A, 1 },	/* IP mode */
	{ 0x3AF, 4,     0x82C, 4 },	/* IP address */
	{ 0x3B3, 4,     0x830, 4 },	/* netmask */
	{ 0x3B7, 4,     0x834, 4 },	/* default route */
	{ 0x3BB, 1,     0x82B, 1 },	/* DNS mode */
	{ 0x3BC, 4,     0x838, 4 },	/* primary DNS */
	{ 0x3C0, 4,     0x83C, 4 },	/* secondary DNS */
	{ 0x3C4, 4,     0x840, 4 },	/* bt setting, u32 */
	{ 0x3C8, 4,     0x844, 4 },	/* bt setting, u8 + u16 */
	{ 0x3CC, 0x80,  0x848, 0 },	/* PPPoE user name */
	{ 0x44C, 0x80,  0x8C8, 0 },	/* PPPoE password */
	{ 0x4CC, 1,     0x948, 1 },	/* upscaler */
	{ 0x4CD, 1,     0x949, 1 },	/* smoothing */
	{ 0x4CE, 1,     0x94A, 1 },	/* RGB range */
	{ 0x4D0, 0x10,  0x950, 0 },	/* u64 + release-target flag */
	{ 0x4E0, 1,     0x960, 1 },	/* pad vibration */
	{ 0x4E4, 4,     0x964, 4 },	/* console auto-off */
	{ 0x4E8, 1,     0x968, 1 },	/* pad auto-off */
};
const int ps2cap_hw_map_n = (int)(sizeof ps2cap_hw_map / sizeof ps2cap_hw_map[0]);

void ps2cap_hw_rebuild(const u8 *st, u8 *blk)
{
	int i;

	memset(blk, 0, PS2CAP_BLK_SZ);
	for (i = 0; i < ps2cap_hw_map_n; i++)
	{
		const ps2cap_map_t *m = &ps2cap_hw_map[i];
		unsigned at = m->st + (m->slot > m->len ? m->slot - m->len : 0);

		if (m->blk + m->len <= PS2CAP_BLK_SZ && at + m->len <= PS2CAP_HW_SZ)
			memcpy(blk + m->blk, st + at, m->len);
	}
}

static u64 be64(const u8 *p)
{
	u64 v = 0;
	int i;

	for (i = 0; i < 8; i++)
		v = (v << 8) | p[i];
	return v;
}

int ps2cap_block(const u8 *file, u8 *blk)
{
	const u8 *pay = file + PS2CAP_PAY;

	if (file[1] == PS2CAP_KIND_GX)
	{
		memcpy(blk, pay, PS2CAP_BLK_SZ);
		return PS2CAP_KIND_GX;
	}
	if (file[1] == PS2CAP_KIND_HW)
	{
		/* ps2_emu sets struct+0x10 bit 1 when service 10 came in, and its init zeroes +0x40 (the clock) */
		if (!(be64(pay + 0x10) & 2) || !be64(pay + 0x40))
			return -2;
		ps2cap_hw_rebuild(pay, blk);
		return PS2CAP_KIND_HW;
	}
	return file[1] ? -1 : 0;
}

static void fail(char *failed, int n, int *k, const char *name)
{
	int len = (int)strlen(failed);

	(*k)++;
	if (len + (len ? 2 : 0) + (int)strlen(name) < n)
	{
		if (len)
			strcat(failed, ", ");
		strcat(failed, name);
	}
}

/* a slot name: all zero (empty), or printable up to a NUL inside the field, zero after it, a plain file name that is a
 * file in /dev_hdd0/savedata/vmc */
static const char *slot_bad(const u8 *f, ps2cap_vmc_fn vmc)
{
	char name[0x81];
	int i, end = -1;

	for (i = 0; i < 0x80; i++)
		if (f[i] == 0)
		{
			end = i;
			break;
		}
	if (end == 0)
	{
		for (i = 1; i < 0x80; i++)
			if (f[i])
				return "junk-after-nul";
		return NULL;	/* empty */
	}
	if (end < 0)
		return "no-nul";
	for (i = 0; i < end; i++)
		if (f[i] < 0x20 || f[i] > 0x7E)
			return "not-printable";
	for (i = end + 1; i < 0x80; i++)
		if (f[i])
			return "junk-after-nul";
	memcpy(name, f, (size_t)end);
	name[end] = 0;
	if (strchr(name, '/') || !strcmp(name, ".") || !strcmp(name, ".."))
		return "not-a-file-name";
	if (!vmc || !vmc(name))
		return "no-such-file";
	return NULL;
}

/* 11-29 (owner's session): a comparison with the LIVE settings is a warning, logged with a leading '~' and not counted.
 * The language numbering (paf +0x38 against sysUtil) is inferred (research open item 3), and so is part of the netCtl
 * mapping. A false mismatch would refuse every Prism PS2 start on that console, and a fresh XMB capture could not cure
 * it: on a Spanish console, say, the A01 tester's. A REAL mismatch only means the settings are from the last XMB start.
 * What stays a refusal: a block that is not well formed (the 18:54 bench capture's junk), and a card file that is not
 * there (the A01 tester's own fault). */
static void warn(char *failed, int n, const char *name)
{
	int dummy = 0;
	char w[48];

	w[0] = '~';
	strncpy(w + 1, name, sizeof w - 2);
	w[sizeof w - 1] = 0;
	fail(failed, n, &dummy, w);
}

int ps2cap_check(const u8 *blk, const ps2cap_live_t *lv, ps2cap_vmc_fn vmc, char *failed, int n)
{
	int k = 0, s;
	const char *why;
	char nm[40];

	failed[0] = 0;
	if (!(blk[0x08] | blk[0x09]))
		fail(failed, n, &k, "product");
	/* well formed: the network device is wired or wireless, the IP mode DHCP, static or PPPoE (research section 2) */
	if (blk[0x31] > 1)
		fail(failed, n, &k, "net-device-range");
	if (blk[0x3AE] > 2)
		fail(failed, n, &k, "net-ipmode-range");
	if (!lv->lang_ok)
		warn(failed, n, "language(unread)");
	else if (blk[0x2D] != (u8)lv->lang)
		warn(failed, n, "language");
	if (!lv->tz_ok)
		warn(failed, n, "timezone(unread)");
	else if ((s16)((blk[0x2E] << 8) | blk[0x2F]) != (s16)lv->tz)
		warn(failed, n, "timezone");
	if (lv->net_ok)
	{
		/* the device and the IP mode as netCtl has them; and a network part that is really there for the console's
		   mode (a static address, a wireless SSID): an XMB start whose builder skipped the network section has none */
		if (blk[0x31] != (u8)lv->net_dev)
			warn(failed, n, "net-device");
		if (blk[0x3AE] != (u8)lv->net_ip)
			warn(failed, n, "net-ipmode");
		if ((lv->net_ip == 1 && !(blk[0x3AF] | blk[0x3B0] | blk[0x3B1] | blk[0x3B2])) || (lv->net_dev == 1 && !blk[0x32]))
			warn(failed, n, "net-missing");
	}
	for (s = 0; s < 2; s++)
		if ((why = slot_bad(blk + (s ? 0x19E : 0x11E), vmc)) != NULL)
		{
			strcpy(nm, s ? "slot2:" : "slot1:");
			strcat(nm, why);
			fail(failed, n, &k, nm);
		}
	return k;
}

void ps2cap_reset(u8 *blk, u64 now_s)
{
	int i;

	for (i = 0; i < 8; i++)
		blk[i] = (u8)(now_s >> (56 - 8 * i));
	blk[0x0B] = 0;
	memset(blk + 0x0C, 0, 0x20);
	blk[0x2C] = 0;
	memset(blk + 0x4D0, 0, 8);
}

void ps2cap_rows(const u8 *blk, u8 rows[PS2CAP_ROWS][32])
{
	int r;

	for (r = 0; r < PS2CAP_ROWS; r++)
	{
		sha256_t s;
		int len = PS2CAP_BLK_SZ - 16 * r < 16 ? PS2CAP_BLK_SZ - 16 * r : 16;

		sha256_init(&s);
		sha256_add(&s, blk + 16 * r, (unsigned long long)len);
		sha256_end(&s, rows[r]);
	}
}
