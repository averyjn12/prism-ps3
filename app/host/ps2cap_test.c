/* 0.86 PC test of src/ps2cap.c + src/ps2cap_core.c (the PS2 start block from this console's own XMB,
 * lr/app/PS2_CAPTURE_SPEC.md "PC checks: App"). Run by host/ps2cap_test.py, which also reads ps2_emu's unpack out of
 * ps2_emu.elf (the --map file) and builds this with ps2cap.c's fopen pointed at fake_fopen.
 *
 * The console's files live in MEMORY here (mf_*): nothing a test puts in prism_block.bin is ever written to a disk.
 * The bench captures (--bench) are read from lr/bench and only kept in memory; no value of theirs is printed: every
 * line names a check, never a byte. The live settings, the clock and syscall 379 are stand-ins (fake_*).
 *   ps2cap_test --dump-map                      the app's rebuild table, "blk len st slot" a line
 *   ps2cap_test --map M --bench A B --tpl T      the checks (A = the 18:54 capture, B = the 18:59 one; T = the published,
 *                                                scrubbed template's 0x4F0 bytes) */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lv2/sysfs.h>
#include "ps2cap.h"

static int checks, fails;

static void ok(const char *what, int good, const char *detail)
{
	checks++;
	if (!good)
		fails++;
	printf("%s %s%s%s\n", good ? "PASS" : "FAIL", what, good ? "" : ": ", good ? "" : detail);
}

/* ------------------------------------------------------------------ the console's files, in memory */
#define MAXF	64
typedef struct
{
	char path[300];
	u8 *d;
	size_t n, cap;
	int used, dir;
} mf_t;
static mf_t mf[MAXF];
typedef struct
{
	int f, used, flags;
	size_t pos;
} mfd_t;
static mfd_t mfd[32];

static mf_t *mf_find(const char *p)
{
	int i;

	for (i = 0; i < MAXF; i++)
		if (mf[i].used && !strcmp(mf[i].path, p))
			return &mf[i];
	return NULL;
}

static mf_t *mf_new(const char *p)
{
	int i;

	for (i = 0; i < MAXF; i++)
		if (!mf[i].used)
		{
			memset(&mf[i], 0, sizeof mf[i]);
			mf[i].used = 1;
			snprintf(mf[i].path, sizeof mf[i].path, "%s", p);
			return &mf[i];
		}
	fprintf(stderr, "in-memory file table full\n");
	exit(3);
}

static void mf_grow(mf_t *f, size_t n)
{
	if (n > f->cap)
	{
		f->cap = n + 4096;
		f->d = realloc(f->d, f->cap);
	}
	if (n > f->n)
	{
		memset(f->d + f->n, 0, n - f->n);
		f->n = n;
	}
}

static void mf_put(const char *p, const void *d, size_t n)
{
	mf_t *f = mf_find(p);

	if (!f)
		f = mf_new(p);
	f->n = 0;
	mf_grow(f, n);
	memcpy(f->d, d, n);
}

static void mf_rm(const char *p)
{
	mf_t *f = mf_find(p);

	if (f)
	{
		free(f->d);
		memset(f, 0, sizeof *f);
	}
}

static void mf_reset(void)
{
	int i;

	for (i = 0; i < MAXF; i++)
		if (mf[i].used)
		{
			free(mf[i].d);
			memset(&mf[i], 0, sizeof mf[i]);
		}
	memset(mfd, 0, sizeof mfd);
}

static int mf_isdir(const char *p)
{
	size_t n = strlen(p);
	int i;

	for (i = 0; i < MAXF; i++)
		if (mf[i].used && (mf[i].dir ? !strcmp(mf[i].path, p) : !strncmp(mf[i].path, p, n) && mf[i].path[n] == '/'))
			return 1;
	return 0;
}

s32 sysFsOpen(const char *p, s32 fl, s32 *fd, const void *a, u64 an)
{
	mf_t *f = mf_find(p);
	int i;

	(void)a; (void)an;
	if (f && f->dir)
		return -1;
	if (!f)
	{
		if (!(fl & SYS_O_CREAT))
			return -1;
		f = mf_new(p);
	}
	if (fl & SYS_O_TRUNC)
		f->n = 0;
	for (i = 3; i < 32 && mfd[i].used; i++)
		;
	if (i == 32)
		return -1;
	mfd[i].used = 1;
	mfd[i].f = (int)(f - mf);
	mfd[i].flags = fl;
	mfd[i].pos = 0;
	*fd = i;
	return 0;
}

static mfd_t *fdp(s32 fd)
{
	return fd >= 0 && fd < 32 && mfd[fd].used && mf[mfd[fd].f].used ? &mfd[fd] : NULL;
}

s32 sysFsRead(s32 fd, void *b, u64 len, u64 *got)
{
	mfd_t *d = fdp(fd);
	mf_t *f;
	size_t k;

	*got = 0;
	if (!d || (d->flags & 3) == SYS_O_WRONLY)
		return -1;
	f = &mf[d->f];
	k = d->pos < f->n ? f->n - d->pos : 0;
	if (k > len)
		k = (size_t)len;
	memcpy(b, f->d + d->pos, k);
	d->pos += k;
	*got = k;
	return 0;
}

s32 sysFsWrite(s32 fd, const void *b, u64 len, u64 *w)
{
	mfd_t *d = fdp(fd);
	mf_t *f;

	*w = 0;
	if (!d || (d->flags & 3) == SYS_O_RDONLY)
		return -1;
	f = &mf[d->f];
	if (d->flags & SYS_O_APPEND)
		d->pos = f->n;
	mf_grow(f, d->pos + len);
	memcpy(f->d + d->pos, b, len);
	d->pos += len;
	*w = len;
	return 0;
}

s32 sysFsLseek(s32 fd, s64 off, s32 wh, u64 *pos)
{
	mfd_t *d = fdp(fd);
	s64 at;

	if (!d)
		return -1;
	at = wh == 0 ? off : wh == 1 ? (s64)d->pos + off : (s64)mf[d->f].n + off;
	if (at < 0)
		return -1;
	d->pos = (size_t)at;
	*pos = (u64)at;
	return 0;
}

s32 sysFsClose(s32 fd)
{
	mfd_t *d = fdp(fd);

	if (!d)
		return -1;
	d->used = 0;
	return 0;
}

s32 sysFsStat(const char *p, sysFSStat *st)
{
	mf_t *f = mf_find(p);

	memset(st, 0, sizeof *st);
	if (f && !f->dir)
	{
		st->st_mode = 0100666;
		st->st_size = f->n;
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

	if (!f || f->dir)
		return -1;
	mf_rm(p);
	return 0;
}

s32 sysFsChmod(const char *p, s32 m)
{
	(void)m;
	return mf_find(p) || mf_isdir(p) ? 0 : -1;
}

/* fopen over the same files (ps2cap.c is built with -Dfopen=fake_fopen) */
typedef struct
{
	s32 fd;
} ck_t;

static ssize_t ck_read(void *c, char *b, size_t n)
{
	u64 got = 0;

	return sysFsRead(((ck_t *)c)->fd, b, n, &got) ? -1 : (ssize_t)got;
}

static ssize_t ck_write(void *c, const char *b, size_t n)
{
	u64 w = 0;

	return sysFsWrite(((ck_t *)c)->fd, b, n, &w) ? -1 : (ssize_t)w;
}

static int ck_seek(void *c, off64_t *off, int wh)
{
	u64 pos = 0;

	if (sysFsLseek(((ck_t *)c)->fd, *off, wh, &pos))
		return -1;
	*off = (off64_t)pos;
	return 0;
}

static int ck_close(void *c)
{
	int r = sysFsClose(((ck_t *)c)->fd);

	free(c);
	return r ? -1 : 0;
}

FILE *fake_fopen(const char *p, const char *mode)
{
	cookie_io_functions_t io = { ck_read, ck_write, ck_seek, ck_close };
	int plus = strchr(mode, '+') != NULL;
	s32 fl = mode[0] == 'r' ? (plus ? SYS_O_RDWR : SYS_O_RDONLY)
		: mode[0] == 'w' ? (plus ? SYS_O_RDWR : SYS_O_WRONLY) | SYS_O_CREAT | SYS_O_TRUNC
		: (plus ? SYS_O_RDWR : SYS_O_WRONLY) | SYS_O_CREAT | SYS_O_APPEND;
	ck_t *c = malloc(sizeof *c);

	if (sysFsOpen(p, fl, &c->fd, NULL, 0) != 0)
	{
		free(c);
		return NULL;
	}
	return fopencookie(c, mode, io);
}

/* ------------------------------------------------------------------ the system calls */
static ps2cap_live_t fake_live;
static u64 fake_now;
static s32 fake_time_rc, rc379;
static int n379, p_at_379, turnoff_at_379;
static u16 op_379;
static u64 n_379;
static u8 sent[PS2CAP_BLK_SZ];

void ps2cap_live_read(ps2cap_live_t *lv)
{
	*lv = fake_live;
}

s32 ps2cap_sys_time(u64 *sec)
{
	*sec = fake_now;
	return fake_time_rc;
}

s32 ps2cap_sys_shutdown(u16 op, const void *p, u64 n)
{
	mf_t *f = mf_find(PS2CAP_FILE);

	n379++;
	op_379 = op;
	n_379 = n;
	memcpy(sent, p, n < PS2CAP_BLK_SZ ? n : PS2CAP_BLK_SZ);
	p_at_379 = f && f->n ? f->d[0] : -1;
	turnoff_at_379 = mf_find(PS2CAP_TURNOFF) != NULL;
	return rc379;
}

/* ------------------------------------------------------------------ inputs */
typedef struct
{
	int blk, len, st, slot, sign;
} emap_t;
static emap_t emap[64];
static int n_emap;
static u8 carried[PS2CAP_BLK_SZ];	/* from the emulator's reading, NOT from the app's table */

static int read_map(const char *p)
{
	FILE *f = fopen(p, "r");
	int i;

	if (!f)
		return -1;
	while (n_emap < 64 && fscanf(f, "%x %x %x %x %x", &emap[n_emap].blk, &emap[n_emap].len, &emap[n_emap].st,
		&emap[n_emap].slot, &emap[n_emap].sign) == 5)
		n_emap++;
	fclose(f);
	for (i = 0; i < n_emap; i++)
		memset(carried + emap[i].blk, 1, (size_t)emap[i].len);
	return n_emap > 30 ? 0 : -2;
}

static u32 rng = 1;

static u8 rnd(void)
{
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return (u8)(rng >> 7);
}

/* what ps2_emu does with a received block (its own unpack, read out of ps2_emu.elf): the struct around the fields
 * holds other things (random here), the fields go in at the low end of their slots, the "received" bit is set */
static void emu_unpack(const u8 *blk, u8 *st)
{
	int i;

	for (i = 0; i < PS2CAP_HW_SZ; i++)
		st[i] = rnd();
	for (i = 0; i < n_emap; i++)
	{
		const emap_t *e = &emap[i];

		if (!e->slot)
			memcpy(st + e->st, blk + e->blk, (size_t)e->len);
		else
		{
			memset(st + e->st, e->sign && (blk[e->blk] & 0x80) ? 0xFF : 0, (size_t)(e->slot - e->len));
			memcpy(st + e->st + e->slot - e->len, blk + e->blk, (size_t)e->len);
		}
	}
	st[0x17] |= 2;
}

/* ---- a synthetic capture: random everywhere, sane settings, planted markers in the private fields and the slot
 * name (the privacy check looks for them in the log and the record) */
static const char *const MARK[] = { "PLNT-SSID-7Q2", "PLNT-WIFIKEY-k9Zx41", "PLNT-AOSSKEY-55", "PLNT-PPPOEUSER-3",
	"PLNT-PPPOEPASS-8w", "PLNT_SLOT1.VM2" };
#define SLOT1	"PLNT_SLOT1.VM2"
#define N_MARK	6

static void put_str(u8 *b, int off, int field, const char *s)
{
	memset(b + off, 0, (size_t)field);
	memcpy(b + off, s, strlen(s));
}

static void synth(u8 *b, u32 seed, int wireless)
{
	int i;

	rng = seed * 2654435761u + 1;
	for (i = 0; i < PS2CAP_BLK_SZ; i++)
		b[i] = rnd();
	b[0] |= 0x40;			/* a clock, never 0 */
	b[0x08] = 0x00; b[0x09] = 0x85;	/* product */
	b[0x0A] = 1;
	b[0x0B] = 2;			/* per-launch, planted nonzero: the reset must clear them */
	memcpy(b + 0x0C, "SLUS_000.00 planted title id....", 0x20);
	b[0x2C] = 1;
	b[0x2D] = 4;			/* language */
	b[0x2E] = 0x00; b[0x2F] = 0x3C;	/* +60 min */
	b[0x30] = 0;
	b[0x31] = (u8)(wireless ? 1 : 0);
	put_str(b, 0x32, 0x21, wireless ? MARK[0] : "");
	b[0x53] = (u8)(wireless ? 2 : 0);
	put_str(b, 0x54, 0x41, wireless ? MARK[1] : "");
	put_str(b, 0x11E, 0x80, SLOT1);
	memset(b + 0x19E, 0, 0x80);	/* slot 2 empty */
	b[0x224] = 1;
	b[0x225] = 0x5A;		/* differs from +0x224: a swap of the two is visible */
	memcpy(b + 0x226 + 0x21, MARK[2], strlen(MARK[2]));
	b[0x3AE] = (u8)(wireless ? 0 : 1);	/* DHCP / static */
	if (!wireless)
	{
		b[0x3AF] = 10; b[0x3B0] = 1; b[0x3B1] = 2; b[0x3B2] = 3;
	}
	put_str(b, 0x3CC, 0x80, MARK[3]);
	put_str(b, 0x44C, 0x80, MARK[4]);
	for (i = 0x4D0; i < 0x4D8; i++)
		b[i] = (u8)(0xA0 + i);	/* per-launch, planted */
	b[0x4D8] = 1;			/* release-target flag: kept */
}

static void live_from(const u8 *b)
{
	memset(&fake_live, 0, sizeof fake_live);
	fake_live.lang_ok = 1;
	fake_live.lang = b[0x2D];
	fake_live.tz_ok = 1;
	fake_live.tz = (s16)((b[0x2E] << 8) | b[0x2F]);
	fake_live.net_ok = 1;
	fake_live.net_dev = b[0x31];
	fake_live.net_ip = b[0x3AE];
}

static void vmc_add(const char *name)
{
	char p[300];

	snprintf(p, sizeof p, PS2CAP_VMC_DIR "%s", name);
	mf_put(p, "", 0);
}

static u8 filei[PS2CAP_FILE_SZ];

static void put_file(int kind, const u8 *pay, int len)
{
	memset(filei, 0, sizeof filei);
	filei[1] = (u8)kind;
	if (pay)
		memcpy(filei + PS2CAP_PAY, pay, (size_t)len);
	mf_put(PS2CAP_FILE, filei, sizeof filei);
}

static int file_is(const u8 *want, size_t n)
{
	mf_t *f = mf_find(PS2CAP_FILE);

	return f && f->n == n && !memcmp(f->d, want, n);
}

static void fresh(void)
{
	mf_reset();
	n379 = 0;
	p_at_379 = turnoff_at_379 = -1;
	op_379 = 0;
	n_379 = 0;
	memset(sent, 0, sizeof sent);
	rc379 = (s32)0x80010009;	/* lv2 refuses unless a test says otherwise */
	fake_time_rc = 0;
	fake_now = 0x0000000068FEDCBAULL;
	memset(&fake_live, 0, sizeof fake_live);
	mf_put(PS2CAP_TURNOFF, "", 0);
	mf_t *d = mf_new("/dev_hdd0/savedata/vmc");
	d->dir = 1;
}

static int log_has(const char *s)
{
	mf_t *f = mf_find(PS2CAP_LOG);
	size_t n = strlen(s), i;

	if (!f)
		return 0;
	for (i = 0; i + n <= f->n; i++)
		if (!memcmp(f->d + i, s, n))
			return 1;
	return 0;
}

static void log_clear(void)
{
	mf_rm(PS2CAP_LOG);
}

/* the block Prism should send for capture b: the per-launch fields 0, the clock = now; for kind 2 the bytes
 * ps2_emu drops are 0 too */
static void expect(const u8 *b, int kind2, u8 *out)
{
	int i;

	memcpy(out, b, PS2CAP_BLK_SZ);
	if (kind2)
		for (i = 0; i < PS2CAP_BLK_SZ; i++)
			if (!carried[i])
				out[i] = 0;
	for (i = 0; i < 8; i++)
		out[i] = (u8)(fake_now >> (56 - 8 * i));
	out[0x0B] = 0;
	memset(out + 0x0C, 0, 0x20);
	out[0x2C] = 0;
	memset(out + 0x4D0, 0, 8);
}

static int first_diff(const u8 *a, const u8 *b, int n)
{
	int i;

	for (i = 0; i < n; i++)
		if (a[i] != b[i])
			return i;
	return -1;
}

static char det[300];

static const char *at(const char *what, int off)
{
	snprintf(det, sizeof det, "%s at block +0x%03X", what, off);
	return det;
}

/* ------------------------------------------------------------------ the tests */
static void t_startup(void)
{
	mf_t *f;
	u8 b[PS2CAP_BLK_SZ], z[PS2CAP_FILE_SZ] = { 0 };
	int i, allz;

	fresh();
	ps2cap_startup();
	f = mf_find(PS2CAP_FILE);
	for (i = 0, allz = f != NULL; f && i < (int)f->n; i++)
		if (f->d[i])
			allz = 0;
	ok("start-up: a missing block file is made, 0x1000 bytes, all zero", f && f->n == PS2CAP_FILE_SZ && allz, "missing, or not 0x1000 zero bytes");

	{
		static const size_t wrong[] = { 0x800, 0x1001, 0x10000, 0 };

		for (i = 0; i < 4; i++)
		{
			u8 *junk = malloc(wrong[i] + 1);
			char name[120];

			fresh();
			memset(junk, 0xA5, wrong[i] + 1);
			mf_put(PS2CAP_FILE, junk, wrong[i]);
			free(junk);
			ps2cap_startup();
			snprintf(name, sizeof name, "start-up: a 0x%zX-byte block file is made 0x1000 zero bytes", wrong[i]);
			ok(name, file_is(z, sizeof z), "not remade");
		}
	}

	fresh();
	synth(b, 3, 1);
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	filei[0] = 'P';
	mf_put(PS2CAP_FILE, filei, sizeof filei);
	ps2cap_startup();
	ok("start-up: a 0x1000-byte file is left exactly as it is (kind 1 payload and a 'P')", file_is(filei, sizeof filei), "changed");
	ok("start-up: the log names the kind", log_has("start-up: block file kind 1, byte 0 'P'"), "no such line");
}

/* a valid kind-1 start: everything the spec asks of a send */
static void t_send_gx(void)
{
	u8 b[PS2CAP_BLK_SZ], want[PS2CAP_BLK_SZ], after[PS2CAP_FILE_SZ];
	int r, d, i, kept;

	fresh();
	synth(b, 7, 0);
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	live_from(b);
	vmc_add(SLOT1);
	ok("ready: a valid kind-1 capture is ready", ps2cap_ready() == 1, "not ready");
	ok("ready: writes nothing in the block file", file_is(filei, sizeof filei), "the file changed");
	r = ps2cap_send();
	ok("send: syscall 379 called once, op 0x8202, 0x4F0 bytes", n379 == 1 && op_379 == 0x8202 && n_379 == PS2CAP_BLK_SZ, "not called as the XMB calls it");
	ok("send: 'P' is at +0x000 when syscall 379 is called", p_at_379 == 'P', "byte 0 was not 'P'");
	ok("send: the turnoff file is gone before syscall 379", turnoff_at_379 == 0, "still there");
	expect(b, 0, want);
	d = first_diff(sent, want, PS2CAP_BLK_SZ);
	ok("send: the block sent = the capture with the per-launch fields reset and the clock now", d < 0, at("differs", d));
	ok("send: clock +0x00..+0x07 = syscall 145's seconds, big-endian", !memcmp(sent, want, 8), "not the clock");
	ok("send: +0x0B, +0x0C..+0x2B, +0x2C, +0x4D0..+0x4D7 are 0", !sent[0x0B] && !sent[0x2C] && !memcmp(sent + 0x0C, want + 0x0C, 0x20)
		&& !memcmp(sent + 0x4D0, want + 0x4D0, 8), "a per-launch field kept the capture's value");
	for (i = 0x4D8, kept = 1; i < 0x4E0; i++)
		if (sent[i] != b[i])
			kept = 0;
	ok("send: +0x4D8..+0x4DF (release target ...) kept", kept, "changed");
	ok("send: returns lv2's refusal", r == (s32)0x80010009, "another code");
	memcpy(after, filei, sizeof after);
	ok("send: after a refused 379, +0x000 is 0 again and nothing else changed", file_is(after, sizeof after), "the file is not as it was");
	ok("send: after a refused 379, no record of a sent block is left", !mf_find(PS2CAP_SENT), "record left");
	ok("send: the log says the checks passed", log_has("send: kind 1, netCtl has a network part: all checks passed"), "no such line");

	/* lv2 accepted: 'P' must stay for the helper */
	fresh();
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	live_from(b);
	vmc_add(SLOT1);
	rc379 = 0;
	r = ps2cap_send();
	{
		mf_t *f = mf_find(PS2CAP_FILE);

		ok("send: when syscall 379 returns 0 (going down), 'P' stays at +0x000", r == 0 && f && f->d[0] == 'P', "cleared or not written");
	}
	ok("send: when syscall 379 returns 0, the record of the sent block is kept", mf_find(PS2CAP_SENT) != NULL, "no record");
}

/* 0.86: an OPL start (ps2cap_send_opl): the same block, but byte 0 is never written and no record is made. The OPL
 * helper captures nothing and never clears a 'P', so a 'P' left by it would make the next XMB start capture nothing */
static void t_send_opl(void)
{
	u8 b[PS2CAP_BLK_SZ], s[PS2CAP_HW_SZ], want[PS2CAP_BLK_SZ], rec[8];
	int r, d, k;

	memcpy(rec, "PRSMSNT1", 8);
	for (k = 0; k < 2; k++)
	{
		const char *how = k ? "379 returns 0 (going down)" : "379 refused";

		fresh();
		synth(b, 81, 1);
		put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
		live_from(b);
		vmc_add(SLOT1);
		rc379 = k ? 0 : (s32)0x80010009;
		r = ps2cap_send_opl();
		snprintf(det, sizeof det, "send-opl, %s: syscall 379 called once, op 0x8202, 0x4F0 bytes, lv2's code returned", how);
		ok(det, n379 == 1 && op_379 == 0x8202 && n_379 == PS2CAP_BLK_SZ && r == rc379, "not as the XMB calls it");
		snprintf(det, sizeof det, "send-opl, %s: byte 0 is not 'P' when syscall 379 is called", how);
		ok(det, p_at_379 == 0, "it was written");
		snprintf(det, sizeof det, "send-opl, %s: the file is byte for byte as it was (byte 0 left alone)", how);
		ok(det, file_is(filei, sizeof filei), "the file changed");
		snprintf(det, sizeof det, "send-opl, %s: no record of a sent block", how);
		ok(det, !mf_find(PS2CAP_SENT), "a record");
		expect(b, 0, want);
		d = first_diff(sent, want, PS2CAP_BLK_SZ);
		snprintf(det, sizeof det, "send-opl, %s: the block sent is the one ps2cap_send sends (per-launch fields reset, clock now)", how);
		ok(det, d < 0, at("differs", d));
		snprintf(det, sizeof det, "send-opl, %s: the turnoff file is gone before syscall 379", how);
		ok(det, turnoff_at_379 == 0, "still there");
	}
	ok("send-opl: the log names the OPL send and its checks", log_has("send-opl: kind 1, netCtl has a network part: all checks passed")
		&& log_has("send-opl: kind 1, byte 0 and the record left as they are"), "no such lines");

	/* a stale 'P' (an earlier Prism start whose 379 never came back): an OPL start neither sets nor clears it */
	for (k = 0; k < 2; k++)
	{
		fresh();
		synth(b, 82, 1);
		put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
		filei[0] = 'P';
		mf_put(PS2CAP_FILE, filei, sizeof filei);
		live_from(b);
		vmc_add(SLOT1);
		rc379 = k ? 0 : -5;
		ps2cap_send_opl();
		snprintf(det, sizeof det, "send-opl, a stale 'P', %s: still 'P', the file as it was", k ? "379 returns 0" : "379 refused");
		ok(det, n379 == 1 && p_at_379 == 'P' && file_is(filei, sizeof filei), "changed");
	}

	/* a record left by an earlier normal start stays for its echo line */
	fresh();
	synth(b, 83, 1);
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	live_from(b);
	vmc_add(SLOT1);
	mf_put(PS2CAP_SENT, rec, sizeof rec);
	ps2cap_send_opl();
	{
		mf_t *f = mf_find(PS2CAP_SENT);

		ok("send-opl: a record from an earlier start is left as it is", f && f->n == sizeof rec && !memcmp(f->d, rec, sizeof rec), "changed or gone");
	}

	/* kind 2 */
	fresh();
	synth(b, 84, 1);
	live_from(b);
	vmc_add(SLOT1);
	emu_unpack(b, s);
	put_file(PS2CAP_KIND_HW, s, PS2CAP_HW_SZ);
	ps2cap_send_opl();
	expect(b, 1, want);
	d = first_diff(sent, want, PS2CAP_BLK_SZ);
	ok("send-opl, kind 2: the rebuilt block is sent, byte 0 left alone", n379 == 1 && d < 0 && p_at_379 == 0 && file_is(filei, sizeof filei),
		n379 != 1 ? "not sent" : d >= 0 ? at("differs", d) : "byte 0 written");

	/* no capture, a bad one, no clock: not sent, the file untouched */
	fresh();
	put_file(0, NULL, 0);
	n379 = 0;
	ok("send-opl: no capture: not sent (no syscall 379), the file untouched", ps2cap_send_opl() == PS2CAP_NOT_SENT && n379 == 0
		&& file_is(filei, sizeof filei), "sent");
	fresh();
	synth(b, 85, 1);
	live_from(b);
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);	/* slot 1's card is not in savedata/vmc */
	n379 = 0;
	ok("send-opl: a capture that is not valid: not sent", ps2cap_send_opl() == PS2CAP_NOT_SENT && n379 == 0 && file_is(filei, sizeof filei), "sent");
	fresh();
	synth(b, 86, 1);
	live_from(b);
	vmc_add(SLOT1);
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	fake_time_rc = -1;
	n379 = 0;
	ok("send-opl: no clock: not sent (never a capture's own clock)", ps2cap_send_opl() == PS2CAP_NOT_SENT && n379 == 0, "sent");
}

/* no valid capture: no syscall 379, the file untouched, the caller told */
static void refused2(const char *name, const char *logname, int capture_bad)
{
	int r, untouched;
	char n2[200];

	n379 = 0;
	log_clear();
	r = ps2cap_send();
	untouched = file_is(filei, sizeof filei);
	snprintf(n2, sizeof n2, "%s: not sent (no syscall 379), file untouched", name);
	ok(n2, r == PS2CAP_NOT_SENT && n379 == 0 && untouched, n379 ? "syscall 379 was called" : !untouched ? "the file changed" : "another return");
	if (logname)
	{
		snprintf(n2, sizeof n2, "%s: the log names \"%s\"", name, logname);
		ok(n2, log_has(logname), "not in the log");
	}
	if (capture_bad)
	{
		snprintf(n2, sizeof n2, "%s: not ready either", name);
		ok(n2, ps2cap_ready() == 0, "ready");
	}
}

static void refused(const char *name, const char *logname)
{
	refused2(name, logname, 1);
}

/* 11-29: a live-settings mismatch: sent (syscall 379 once), logged as a warning, and not as a failure */
static void warned(const char *name, const char *logname)
{
	int r;
	char n2[200];

	n379 = 0;
	log_clear();
	r = ps2cap_send();
	snprintf(n2, sizeof n2, "%s: SENT (a warning, not a refusal)", name);
	ok(n2, r != PS2CAP_NOT_SENT && n379 == 1, n379 ? "another return" : "not sent: syscall 379 was not called");
	snprintf(n2, sizeof n2, "%s: the log names the warning %s", name, logname);
	ok(n2, log_has(logname) && log_has("all checks passed; warnings: ") && !log_has("NOT VALID"), "warning not logged, or logged as a failure");
}

static void t_refusals(void)
{
	u8 b[PS2CAP_BLK_SZ], s[PS2CAP_HW_SZ];

	fresh();
	put_file(0, NULL, 0);
	refused("a zero file (kind 0)", "no capture: kind 0");

	fresh();
	n379 = 0;
	ok("a missing file: not sent", ps2cap_send() == PS2CAP_NOT_SENT && n379 == 0 && !mf_find(PS2CAP_FILE), "sent, or the file was made by the send");

	fresh();
	synth(b, 11, 1);
	put_file(3, b, PS2CAP_BLK_SZ);
	live_from(b);
	vmc_add(SLOT1);
	refused("kind 3", "not a kind Prism knows");

#define CASE(label, logname, stmt) do { fresh(); synth(b, 21, 1); live_from(b); vmc_add(SLOT1); stmt; put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ); refused(label, logname); } while (0)
	CASE("product code 0", "failed: product", (b[0x08] = 0, b[0x09] = 0));
	/* 11-29: well formed or not (refusals) */
	CASE("net device out of range", "net-device-range", b[0x31] = 2);
	CASE("IP mode out of range", "net-ipmode-range", b[0x3AE] = 3);
	/* 11-29 (owner's session): against the LIVE settings = a warning ('~', logged) and the game IS sent. The language
	   numbering is inferred; a false mismatch would refuse every start on that console, and no capture could cure it */
#define WCASE(label, logname, stmt) do { fresh(); synth(b, 21, 1); live_from(b); vmc_add(SLOT1); stmt; put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ); warned(label, logname); } while (0)
	WCASE("language differs from sysUtil's", "~language", fake_live.lang = 1);
	WCASE("language not readable", "~language(unread)", fake_live.lang_ok = 0);
	WCASE("time zone differs (high byte only)", "~timezone", fake_live.tz += 256);
	WCASE("time zone differs (sign)", "~timezone", fake_live.tz = -fake_live.tz);
	WCASE("time zone not readable", "~timezone(unread)", fake_live.tz_ok = 0);
	WCASE("net device differs from netCtl's", "~net-device", fake_live.net_dev = 0);
	WCASE("IP mode differs from netCtl's", "~net-ipmode", fake_live.net_ip = 1);
	WCASE("wireless on netCtl, no SSID in the capture", "~net-missing", memset(b + 0x32, 0, 0x21));
	WCASE("static on netCtl, no address in the capture", "~net-missing",
		(b[0x31] = 0, b[0x3AE] = 1, memset(b + 0x3AF, 0, 4), fake_live.net_dev = 0, fake_live.net_ip = 1));
#undef WCASE
	CASE("slot 1: a control byte", "slot1:not-printable", b[0x11E + 3] = 0x07);
	CASE("slot 1: a byte over 0x7E", "slot1:not-printable", b[0x11E + 1] = 0xC3);
	CASE("slot 1: no NUL in 0x80 bytes", "slot1:no-nul", memset(b + 0x11E, 'A', 0x80));
	CASE("slot 1: bytes after the NUL", "slot1:junk-after-nul", b[0x11E + 0x70] = 0x41);
	CASE("slot 1: empty name, junk after it", "slot1:junk-after-nul", (b[0x11E] = 0, b[0x11E + 0x40] = 1));
	CASE("slot 1: a path, not a file name", "slot1:not-a-file-name", put_str(b, 0x11E, 0x80, "../tmp/x.VM2"));
	CASE("slot 1: no such file in savedata/vmc", "slot1:no-such-file", mf_rm(PS2CAP_VMC_DIR SLOT1));
	CASE("slot 1: a folder of that name", "slot1:no-such-file", (mf_rm(PS2CAP_VMC_DIR SLOT1), mf_new(PS2CAP_VMC_DIR SLOT1)->dir = 1));
	/* (holdout H05: a loop that stopped one byte short survived; the field's LAST byte, named and empty) */
	CASE("slot 1: a byte in the field's last place, after the name", "slot1:junk-after-nul", b[0x11E + 0x7F] = 0x41);
	CASE("slot 1: empty, a byte in the field's last place", "slot1:junk-after-nul", (memset(b + 0x11E, 0, 0x80), b[0x11E + 0x7F] = 1));
	CASE("slot 2: junk in an empty slot", "slot2:junk-after-nul", b[0x19E + 5] = 0x33);
	CASE("slot 2: empty, a byte in the field's last place", "slot2:junk-after-nul", b[0x19E + 0x7F] = 2);
	CASE("slot 2: no such file", "slot2:no-such-file", put_str(b, 0x19E, 0x80, "OTHER.VM2"));
#undef CASE
	/* a valid capture, but no clock to send it with: never a capture's own clock */
#define CASE2(label, stmt) do { fresh(); synth(b, 22, 1); live_from(b); vmc_add(SLOT1); stmt; put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ); refused2(label, "the clock could not be read", 0); } while (0)
	CASE2("the clock not readable (syscall 145)", fake_time_rc = -1);
	CASE2("the clock reads 0", fake_now = 0);
#undef CASE2

	/* accepted: both slots empty; a second slot that exists; netCtl with no network part */
	fresh();
	synth(b, 31, 1);
	live_from(b);
	memset(b + 0x11E, 0, 0x100);
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	ok("both slots empty: ready", ps2cap_ready() == 1, "refused");
	fresh();
	synth(b, 32, 1);
	live_from(b);
	vmc_add(SLOT1);
	vmc_add("OTHER.VM2");
	put_str(b, 0x19E, 0x80, "OTHER.VM2");
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	ok("slot 2 named and there: ready", ps2cap_ready() == 1, "refused");
	/* (holdout H04: net-missing reading the SSID one byte off survived a test that cleared the whole SSID) */
	fresh();
	synth(b, 34, 1);
	live_from(b);
	vmc_add(SLOT1);
	put_str(b, 0x32, 0x21, "Z");
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	ok("a one-character SSID is a network part: ready", ps2cap_ready() == 1, "refused");
	fresh();
	synth(b, 35, 0);
	live_from(b);
	vmc_add(SLOT1);
	memset(b + 0x3AF, 0, 4);
	b[0x3B2] = 9;
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	ok("a static address with only its last byte set is a network part: ready", ps2cap_ready() == 1, "refused");
	fresh();
	synth(b, 33, 1);
	live_from(b);
	vmc_add(SLOT1);
	fake_live.net_ok = 0;
	fake_live.net_dev = 0;
	fake_live.net_ip = 2;
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	ok("netCtl has no network part: the network is not compared (ready)", ps2cap_ready() == 1 && log_has("has none (network not compared)"), "refused");

	/* kind 2 with ps2_emu's guard not holding */
	fresh();
	synth(b, 41, 1);
	live_from(b);
	vmc_add(SLOT1);
	emu_unpack(b, s);
	s[0x17] &= (u8)~2;
	put_file(PS2CAP_KIND_HW, s, PS2CAP_HW_SZ);
	refused("kind 2 without the block-received bit", "block-received guard");
	fresh();
	live_from(b);
	vmc_add(SLOT1);
	emu_unpack(b, s);
	memset(s + 0x40, 0, 8);
	put_file(PS2CAP_KIND_HW, s, PS2CAP_HW_SZ);
	refused("kind 2 with a zero clock in the struct", "block-received guard");
}

/* kind 2: the struct as ps2_emu fills it (its own unpack), rebuilt by the app */
static void t_hw(void)
{
	u8 b[PS2CAP_BLK_SZ], s[PS2CAP_HW_SZ], back[PS2CAP_BLK_SZ], want[PS2CAP_BLK_SZ];
	int seed, i, d, worst = -1;

	for (seed = 1; seed <= 40; seed++)
	{
		rng = (u32)seed * 7919u + 3;
		for (i = 0; i < PS2CAP_BLK_SZ; i++)
			b[i] = seed == 40 ? (u8)(i * 37 + 11) : rnd();
		emu_unpack(b, s);
		ps2cap_hw_rebuild(s, back);
		for (i = 0; i < PS2CAP_BLK_SZ; i++)
			want[i] = carried[i] ? b[i] : 0;
		if ((d = first_diff(back, want, PS2CAP_BLK_SZ)) >= 0 && worst < 0)
			worst = d;
	}
	ok("kind 2: 40 blocks through ps2_emu's unpack and back, byte for byte (the dropped bytes 0)", worst < 0, at("differs", worst));

	fresh();
	synth(b, 51, 1);
	live_from(b);
	vmc_add(SLOT1);
	emu_unpack(b, s);
	put_file(PS2CAP_KIND_HW, s, PS2CAP_HW_SZ);
	ps2cap_send();
	expect(b, 1, want);
	d = first_diff(sent, want, PS2CAP_BLK_SZ);
	ok("kind 2: a valid struct is sent as its block, per-launch fields reset", n379 == 1 && d < 0, n379 != 1 ? "not sent" : at("differs", d));
	ok("kind 2: 'P' at +0x000 when syscall 379 is called", p_at_379 == 'P', "not 'P'");
}

/* the two 11-22 bench captures (lr/bench, read only, kept in memory, never printed) */
static int bench_block(const char *path, u8 *b)
{
	static u8 cap[0x10000];
	FILE *f = fopen(path, "rb");
	size_t n;

	if (!f)
		return -1;
	n = fread(cap, 1, sizeof cap, f);
	fclose(f);
	if (n != sizeof cap)
		return -2;
	/* the packet header the helper checks (research 9.1.1) */
	if (cap[0x2F00] != 1 || cap[0x2F01] != 0x10 || memcmp(cap + 0x2F10, "\x01\x00\x04\xF0", 4))
		return -3;
	memcpy(b, cap + 0x2F18, PS2CAP_BLK_SZ);
	memset(cap, 0, sizeof cap);
	return 0;
}

static int slot_name(const u8 *f, char *out)
{
	int i;

	for (i = 0; i < 0x80 && f[i]; i++)
		if (f[i] < 0x20 || f[i] > 0x7E)
			return 0;
	if (i == 0 || i == 0x80)
		return 0;
	memcpy(out, f, (size_t)i);
	out[i] = 0;
	return 1;
}

/* no value of the capture's private fields in a file: every all-nonzero window of w bytes in them */
static int leaks(const u8 *b, const char *path, int w)
{
	static const int priv[][2] = { { 0x032, 0x098 }, { 0x098, 0x118 }, { 0x226, 0x3AE }, { 0x3AE, 0x3C4 }, { 0x3C4, 0x3CC }, { 0x3CC, 0x4CC } };
	mf_t *f = mf_find(path);
	int r, i, j, k, hits = 0;

	if (!f)
		return 0;
	for (r = 0; r < 6; r++)
		for (i = priv[r][0]; i + w <= priv[r][1]; i++)
		{
			for (k = 0; k < w && b[i + k]; k++)
				;
			if (k < w)
				continue;
			for (j = 0; j + w <= (int)f->n; j++)
				if (!memcmp(f->d + j, b + i, (size_t)w))
				{
					hits++;
					break;
				}
		}
	return hits;
}

static void t_bench(const char *p54, const char *p59)
{
	static u8 b54[PS2CAP_BLK_SZ], b59[PS2CAP_BLK_SZ];
	char nm[0x81];
	int r54 = bench_block(p54, b54), r59 = bench_block(p59, b59);
	mf_t *lg;

	ok("bench: both 11-22 captures read (a block packet at +0x2F00)", r54 == 0 && r59 == 0, "a capture is missing or not a block packet");
	if (r54 || r59)
		return;
	/* the live settings as the 18:59 capture has them (a stand-in for the console's own) */
	fresh();
	live_from(b59);
	if (slot_name(b59 + 0x11E, nm))
		vmc_add(nm);
	if (slot_name(b59 + 0x19E, nm))
		vmc_add(nm);
	put_file(PS2CAP_KIND_GX, b59, PS2CAP_BLK_SZ);
	ok("bench: the 18:59 capture is valid on its console", ps2cap_ready() == 1, "refused");
	put_file(PS2CAP_KIND_GX, b54, PS2CAP_BLK_SZ);
	log_clear();
	ok("bench: the 18:54 capture is refused", ps2cap_ready() == 0, "accepted");
	{
		/* which checks (their names only, as the console's log has them) */
		mf_t *l = mf_find(PS2CAP_LOG);
		const u8 *p = l ? memmem(l->d, l->n, "failed: ", 8) : NULL;

		if (p)
		{
			const u8 *e = memchr(p, '\n', (size_t)(l->d + l->n - p));

			printf("INFO bench: the 18:54 capture's %.*s\n", (int)((e ? e : l->d + l->n) - p), (const char *)p);
		}
	}
	ok("bench: ... by a network check", log_has("net-ipmode") || log_has("net-device") || log_has("net-missing"), "no network check failed");
	ok("bench: ... and by the slot 1 check", log_has("slot1:"), "slot 1 passed");
	{
		/* the 18:54 one sent anyway would be refused: no syscall 379 */
		n379 = 0;
		ok("bench: the 18:54 capture is never sent", ps2cap_send() == PS2CAP_NOT_SENT && n379 == 0, "sent");
	}
	/* a real 18:59 start, then privacy: the log and the record hold none of its private bytes */
	put_file(PS2CAP_KIND_GX, b59, PS2CAP_BLK_SZ);
	rc379 = 0;
	ps2cap_send();
	ok("bench: the 18:59 capture is sent", n379 == 1, "not sent");
	ok("bench: no private byte of either capture in the log", !leaks(b59, PS2CAP_LOG, 4) && !leaks(b54, PS2CAP_LOG, 4), "found in the log");
	ok("bench: no private byte run of the 18:59 capture in the record of the sent block", !leaks(b59, PS2CAP_SENT, 8), "found in the record");
	lg = mf_find(PS2CAP_LOG);
	ok("bench: the 18:59 slot names are not in the log", !(slot_name(b59 + 0x11E, nm) && lg && memmem(lg->d, lg->n, nm, strlen(nm))), "a slot name is in the log");
	memset(b54, 0, sizeof b54);
	memset(b59, 0, sizeof b59);
	memset(nm, 0, sizeof nm);
}

/* the published template (scrubbed by ps2_block_public.py): clean, but its slot 1 names a card this console has not */
static void t_template(const char *tpl)
{
	u8 t[PS2CAP_BLK_SZ];
	char nm[0x81];
	FILE *f = fopen(tpl, "rb");
	int n = f ? (int)fread(t, 1, sizeof t, f) : 0;

	if (f)
		fclose(f);
	ok("template: the scrubbed template read", n == PS2CAP_BLK_SZ, "missing");
	if (n != PS2CAP_BLK_SZ)
		return;
	fresh();
	live_from(t);
	put_file(PS2CAP_KIND_GX, t, PS2CAP_BLK_SZ);
	refused("template: its slot-1 card missing from savedata/vmc", "slot1:no-such-file");
	if (slot_name(t + 0x11E, nm))
		vmc_add(nm);
	ok("template: ... and valid once that card is there (so it was the card)", ps2cap_ready() == 1, "still refused");
}

/* the echo: what the helper does after a Prism start, and what Prism makes of it at its next start-up */
static void prism_start(const u8 *b)
{
	live_from(b);
	rc379 = 0;
	n379 = 0;
	ps2cap_send();
}

static void t_echo(void)
{
	u8 b[PS2CAP_BLK_SZ], s1[PS2CAP_BLK_SZ], s[PS2CAP_HW_SZ], want[PS2CAP_BLK_SZ];
	mf_t *f;
	int d, i;

	/* no capture: refused, nothing sent, no record, so no echo can ever make a capture out of the template */
	fresh();
	put_file(0, NULL, 0);
	ps2cap_send();
	ok("echo: with no capture nothing is sent and no record is made", n379 == 0 && !mf_find(PS2CAP_SENT), "sent or recorded");
	ps2cap_startup();
	ps2cap_send();
	ok("echo: ... and the next start is refused the same way (no fake capture)", n379 == 0 && file_is(filei, sizeof filei), "sent");

	/* a: the helper honours 'P' (writes 0 there, nothing else) */
	fresh();
	synth(b, 61, 1);
	vmc_add(SLOT1);
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	prism_start(b);
	memcpy(s1, sent, sizeof s1);
	f = mf_find(PS2CAP_FILE);
	f->d[0] = 0;
	log_clear();
	ps2cap_startup();
	ok("echo: helper honoured 'P': the start-up line says none", log_has("echo: none"), "no such line");
	ok("echo: the record is removed after its one line", !mf_find(PS2CAP_SENT), "still there");
	log_clear();
	ps2cap_startup();
	ok("echo: ... and the line is not written twice", !log_has("echo:"), "written again");
	fake_now += 1000;
	prism_start(b);
	expect(b, 0, want);
	ok("echo: ... the capture is still the XMB's: the next start sends the same settings", n379 == 1 && first_diff(sent, want, PS2CAP_BLK_SZ) < 0, "different");

	/* b: 'P' was lost: the helper saves Prism's own block (kind 1) */
	fresh();
	synth(b, 62, 1);
	vmc_add(SLOT1);
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	prism_start(b);
	memcpy(s1, sent, sizeof s1);
	put_file(PS2CAP_KIND_GX, s1, PS2CAP_BLK_SZ);
	log_clear();
	ps2cap_startup();
	ok("echo: lost 'P', the helper's echo = the block sent: 'the same'", log_has("echo: kind 1, the same as the block Prism sent"), "no such line");
	fake_now += 1000;
	prism_start(b);
	expect(b, 0, want);
	d = first_diff(sent, want, PS2CAP_BLK_SZ);
	ok("echo: a real capture survives a Prism start's echo (valid, same settings, new clock)", n379 == 1 && d < 0, n379 != 1 ? "refused" : at("differs", d));

	/* c: changed in transit */
	fresh();
	synth(b, 63, 1);
	vmc_add(SLOT1);
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	prism_start(b);
	memcpy(s1, sent, sizeof s1);
	s1[0x2D3] ^= 0x01;
	put_file(PS2CAP_KIND_GX, s1, PS2CAP_BLK_SZ);
	log_clear();
	ps2cap_startup();
	ok("echo: a byte changed in transit: the line names its row and only it", log_has("in 1 of 79 16-byte rows: +0x2D0 ("), "not that line");

	/* d: no helper saw the start */
	fresh();
	synth(b, 64, 1);
	vmc_add(SLOT1);
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	prism_start(b);
	log_clear();
	ps2cap_startup();
	ok("echo: 'P' still set at start-up: said so", log_has("'P' is still set"), "no such line");

	/* e: hwemu, 'P' lost: the struct ps2_emu made of Prism's own block (kind 2) */
	fresh();
	synth(b, 65, 1);
	vmc_add(SLOT1);
	emu_unpack(b, s);
	put_file(PS2CAP_KIND_HW, s, PS2CAP_HW_SZ);
	prism_start(b);
	memcpy(s1, sent, sizeof s1);
	emu_unpack(s1, s);
	put_file(PS2CAP_KIND_HW, s, PS2CAP_HW_SZ);
	log_clear();
	ps2cap_startup();
	ok("echo: kind 2, lost 'P': the rebuilt echo is 'the same'", log_has("echo: kind 2, the same as the block Prism sent"), "no such line");

	/* f: a record cut short */
	fresh();
	put_file(0, NULL, 0);
	mf_put(PS2CAP_SENT, "PRSMSNT1", 8);
	ps2cap_startup();
	ok("echo: a short record is dropped, said so", log_has("not whole: dropped") && !mf_find(PS2CAP_SENT), "kept or not said");

	/* privacy: the markers planted in the private fields and the slot name are in no log and no record */
	fresh();
	synth(b, 66, 1);
	vmc_add(SLOT1);
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	prism_start(b);
	{
		mf_t *lg = mf_find(PS2CAP_LOG), *rc = mf_find(PS2CAP_SENT);
		int hit = 0;
		char hex[80];

		for (i = 0; i < N_MARK; i++)
		{
			const char *m = MARK[i];
			int k;

			if (lg && memmem(lg->d, lg->n, m, strlen(m)))
				hit++;
			if (rc && memmem(rc->d, rc->n, m, 6))
				hit++;
			for (k = 0; k < 6; k++)
				sprintf(hex + 2 * k, "%02x", (unsigned char)m[k]);
			if (lg && (memmem(lg->d, lg->n, hex, 12)))
				hit++;
			for (k = 0; k < 6; k++)
				sprintf(hex + 2 * k, "%02X", (unsigned char)m[k]);
			if (lg && (memmem(lg->d, lg->n, hex, 12)))
				hit++;
		}
		ok("privacy: no planted private value or slot name in the log or the record", lg && rc && !hit, !lg || !rc ? "no log or no record" : "found");
		ok("privacy: the record is the size of its hashes, no room for a block", rc && rc->n == 16 + 32 + 32 + PS2CAP_ROWS * 32, "another size");
	}
}

/* The log does not depend on the capture's VALUES: two valid captures that differ in every value (product, language,
 * time zone, network, slot name, private fields) leave the same log, byte for byte, through the same starts, refusals
 * and echo lines. (Holdout H11, the product code put in the log, survived the search for planted markers: a value
 * that is not secret is still a value.) */
static size_t scenario_log(const u8 *b, const char *slot, u8 *out, size_t cap)
{
	u8 s1[PS2CAP_BLK_SZ], st[PS2CAP_HW_SZ];
	mf_t *lg;
	size_t n;

	fresh();
	vmc_add(slot);
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	live_from(b);
	ps2cap_startup();
	ps2cap_ready();
	ps2cap_send();			/* lv2 refuses */
	rc379 = 0;
	ps2cap_send();			/* going down */
	memcpy(s1, sent, sizeof s1);
	s1[0x123] ^= 4;			/* the echo changed in transit, in the same row both times */
	put_file(PS2CAP_KIND_GX, s1, PS2CAP_BLK_SZ);
	ps2cap_startup();
	put_file(PS2CAP_KIND_GX, b, PS2CAP_BLK_SZ);
	fake_live.lang ^= 1;		/* a refusal names its check */
	ps2cap_ready();
	live_from(b);
	emu_unpack(b, st);
	put_file(PS2CAP_KIND_HW, st, PS2CAP_HW_SZ);
	rc379 = (s32)0x80010009;
	ps2cap_send();
	lg = mf_find(PS2CAP_LOG);
	n = lg ? (lg->n < cap ? lg->n : cap) : 0;
	if (n)
		memcpy(out, lg->d, n);
	return n;
}

static void t_nodiff(void)
{
	static u8 la[16384], lb[16384];
	u8 a[PS2CAP_BLK_SZ], b[PS2CAP_BLK_SZ];
	size_t na, nb;
	int d;

	synth(a, 71, 1);			/* wireless, DHCP, product 0x0085, language 4, +60 min */
	synth(b, 72, 0);			/* wired, static */
	b[0x08] = 0x12;
	b[0x09] = 0x34;
	b[0x2D] = 7;
	b[0x2E] = 0xFE;
	b[0x2F] = 0xB6;				/* -330 min */
	put_str(b, 0x11E, 0x80, "QXRW_OTHER.VM2");	/* the same length as SLOT1: a length may be logged */
	na = scenario_log(a, SLOT1, la, sizeof la);
	nb = scenario_log(b, "QXRW_OTHER.VM2", lb, sizeof lb);
	d = na == nb ? first_diff(la, lb, (int)na) : (int)(na < nb ? na : nb);
	snprintf(det, sizeof det, "the two logs differ from byte %d (%zu and %zu bytes)", d, na, nb);
	ok("privacy: two captures that differ in every value leave the same log (no value logged)", na > 200 && na == nb && d < 0, det);
}

int main(int argc, char **argv)
{
	const char *map = NULL, *p54 = NULL, *p59 = NULL, *tpl = NULL;
	int i;

	for (i = 1; i < argc; i++)
	{
		if (!strcmp(argv[i], "--dump-map"))
		{
			for (i = 0; i < ps2cap_hw_map_n; i++)
				printf("%x %x %x %x\n", ps2cap_hw_map[i].blk, ps2cap_hw_map[i].len, ps2cap_hw_map[i].st, ps2cap_hw_map[i].slot);
			return 0;
		}
		if (!strcmp(argv[i], "--map") && i + 1 < argc)
			map = argv[++i];
		else if (!strcmp(argv[i], "--bench") && i + 2 < argc)
		{
			p54 = argv[++i];
			p59 = argv[++i];
		}
		else if (!strcmp(argv[i], "--tpl") && i + 1 < argc)
			tpl = argv[++i];
	}
	if (!map || !p54 || !tpl || read_map(map) != 0)
	{
		printf("BROKEN: an input is missing (--map, --bench, --tpl) or the map is unreadable\n");
		return 2;
	}
	t_startup();
	t_send_gx();
	t_send_opl();	/* 0.86 */
	t_refusals();
	t_hw();
	t_bench(p54, p59);
	t_template(tpl);
	t_echo();
	t_nodiff();
	printf("ps2cap: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
