/* 0.86 PC test of OPL for Prism's start (src/opl.c, src/opl_core.c) with the real src/ps2cap.c + ps2cap_core.c behind
 * it. Run by host/opl_test.py, which builds this with opl.c's and ps2cap.c's fopen pointed at fake_fopen.
 *
 * The console here is a stand-in:
 *   - its files live in MEMORY (mf_*), as in host/ps2cap_test.c;
 *   - Cobra's path map is modelled: webMAN's /remap.ps3 makes every open and stat of the mapped path reach the target
 *     (the test can make webMAN refuse, or answer 200 and map nothing, or make the "XMB" map the normal helper back);
 *   - launch.c's mount, setup.c's helper path, check.c's model family and the system calls are stand-ins;
 *   - every open / stat / remap / mount / syscall 379 is written to an event list, so the ORDER of a start is checked,
 *     and what Cobra would copy into the emulator at syscall 379 (the mapped stage2) is read there and then.
 * The helpers and the carrier are the REAL ship-set files (--gx, --hw, --iso), read into memory: their hashes are the
 * pins opl_core.c holds.
 *   opl_test --gx G --hw H --iso I */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <lv2/sysfs.h>
#include "opl.h"
#include "check.h"
#include "ps2cap.h"
#include "launch.h"
#include "setup.h"
#include "webman.h"
#include "sha256.h"

static int checks, fails;

static void ok(const char *what, int good, const char *detail)
{
	checks++;
	if (!good)
		fails++;
	printf("%s %s%s%s\n", good ? "PASS" : "FAIL", what, good ? "" : ": ", good ? "" : detail);
}

/* ------------------------------------------------------------------ events */
#define MAXEV	4096
static char ev[MAXEV][240];
static int n_ev;

static void evt(const char *fmt, ...)
{
	va_list ap;

	if (n_ev >= MAXEV)
		return;
	va_start(ap, fmt);
	vsnprintf(ev[n_ev++], sizeof ev[0], fmt, ap);
	va_end(ap);
}

/* the first event at or after from that starts with s, or -1 */
static int ev_at(const char *s, int from)
{
	int i;

	for (i = from < 0 ? 0 : from; i < n_ev; i++)
		if (!strncmp(ev[i], s, strlen(s)))
			return i;
	return -1;
}

static int ev_has(const char *s)
{
	return ev_at(s, 0) >= 0;
}

/* any event naming s anywhere */
static int ev_names(const char *s)
{
	int i;

	for (i = 0; i < n_ev; i++)
		if (strstr(ev[i], s))
			return 1;
	return 0;
}

/* ------------------------------------------------------------------ the console's files, in memory, and Cobra's map */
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

#define MAXMAP	8
static char map_from[MAXMAP][300], map_to[MAXMAP][300];
static int n_map;

static void map_set(const char *from, const char *to)
{
	int i;

	for (i = 0; i < n_map; i++)
		if (!strcmp(map_from[i], from))
			break;
	if (i == n_map)
	{
		if (n_map == MAXMAP)
			exit(3);
		n_map++;
	}
	snprintf(map_from[i], sizeof map_from[i], "%s", from);
	snprintf(map_to[i], sizeof map_to[i], "%s", to);
}

static const char *resolve(const char *p)
{
	int i;

	for (i = 0; i < n_map; i++)
		if (!strcmp(map_from[i], p))
			return map_to[i];
	return p;
}

/* What the APP's own opens and stats reach. 0.86 on the E01, 2026-11-29 16:0x: a read of a mapped /dev_flash path
 * by the app (and by webMAN's FTP) gives Cobra's own file, although the kernel's own load of the stage2 does follow
 * the map (lr/README "Traps": 2026-11-20; OPL G1-G3 ran with this map). This model used to resolve the app's reads too,
 * so opl.c's read-back of the map passed here and refused every start on the console (four tries, prism_opl.log). */
static const char *app_resolve(const char *p)
{
	return strncmp(p, "/dev_flash/", 11) ? resolve(p) : p;
}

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
	if (n)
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
	n_map = 0;
	n_ev = 0;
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

s32 sysFsOpen(const char *p0, s32 fl, s32 *fd, const void *a, u64 an)
{
	const char *p = app_resolve(p0);
	mf_t *f = mf_find(p);
	int i;

	(void)a; (void)an;
	evt("open %s %s", (fl & 3) == SYS_O_RDONLY ? "r" : (fl & SYS_O_TRUNC) ? "w" : "rw", p0);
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

static const char *short_write;	/* a file whose writes lose their last byte but report it written (a failing disk) */

s32 sysFsWrite(s32 fd, const void *b, u64 len, u64 *w)
{
	mfd_t *d = fdp(fd);
	mf_t *f;

	*w = 0;
	if (!d || (d->flags & 3) == SYS_O_RDONLY)
		return -1;
	f = &mf[d->f];
	if (short_write && !strcmp(f->path, short_write) && len > 1)
	{
		if (d->flags & SYS_O_APPEND)
			d->pos = f->n;
		mf_grow(f, d->pos + len - 1);
		memcpy(f->d + d->pos, b, len - 1);
		d->pos += len - 1;
		*w = len;
		return 0;
	}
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

s32 sysFsStat(const char *p0, sysFSStat *st)
{
	const char *p = app_resolve(p0);
	mf_t *f = mf_find(p);

	evt("stat %s", p0);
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

	evt("unlink %s", p);
	if (!f || f->dir)
		return -1;
	mf_rm(p);
	return 0;
}

s32 sysFsChmod(const char *p, s32 m)
{
	(void)m;
	return mf_find(app_resolve(p)) || mf_isdir(p) ? 0 : -1;
}

s32 sysFsMkdir(const char *p, s32 m)
{
	(void)m;
	if (mf_isdir(p) || mf_find(p))
		return -1;
	mf_new(p)->dir = 1;
	return 0;
}

/* fopen over the same files (opl.c and ps2cap.c are built with -Dfopen=fake_fopen) */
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

/* ------------------------------------------------------------------ the stand-ins around opl.c */
check_t chk;

int model_family(int code)
{
	return code;	/* the tests put the family itself in chk.model */
}

static const char *normal_helper;	/* setup.c DST_STAGE2 for this console */

const char *setup_helper_path(void)
{
	return normal_helper;
}

/* webMAN: /remap.ps3<from>&to=<to> (URL-encoded) is Cobra's path map */
static int wm_rc_map = 200, wm_rc_back = 200, wm_inert, wm_inert_back;	/* webMAN's answer to the OPL map / to the map back; 1 = 200 but no map */
static int reply_cut, map_again_rc, n_opl_maps;	/* the caller's reply buffer cut to this; the 2nd+ OPL map's answer; OPL maps asked */
static int reply_other_to;	/* webMAN takes the OPL map's target as another path, maps that and names it */

void wm_urlenc(char *out, int n, const char *path)
{
	int k = 0;

	for (; *path && k < n - 4; path++)
		if (*path == ' ' || *path == '&' || *path == '%')
			k += snprintf(out + k, (size_t)(n - k), "%%%02X", (unsigned char)*path);
		else
			out[k++] = *path;
	out[k] = 0;
}

static void urldec(char *o, const char *s, size_t len)
{
	size_t j = 0, i;

	for (i = 0; i < len; i++)
		if (s[i] == '%' && i + 2 < len)
		{
			char h[3] = { s[i + 1], s[i + 2], 0 };

			o[j++] = (char)strtol(h, NULL, 16);
			i += 2;
		}
		else
			o[j++] = s[i];
	o[j] = 0;
}

int wm_get(const char *url, char *resp, int resp_n)
{
	const char *amp;
	char from[300], to[300];
	int rc;

	if (resp_n > 0)
		resp[0] = 0;
	if (strncmp(url, "/remap.ps3", 10) || !(amp = strstr(url, "&to=")))
	{
		evt("webman %s", url);
		return 404;
	}
	urldec(from, url + 10, (size_t)(amp - url - 10));
	urldec(to, amp + 4, strlen(amp + 4));
	if (reply_cut > 0 && resp_n > reply_cut)
		resp_n = reply_cut;
	{
		int back = normal_helper && !strcmp(to, normal_helper), inert = back ? wm_inert_back : wm_inert;

		rc = back ? wm_rc_back : wm_rc_map;
		if (!back && ++n_opl_maps >= 2 && map_again_rc)
			rc = map_again_rc;
		if (!back && reply_other_to && rc == 200)
		{
			snprintf(to, sizeof to, "/dev_hdd0/tmp/prism_other.bin");	/* what webMAN took instead: mapped, and named */
			inert = 0;
		}
		evt("remap %s -> %s (%d%s)", from, to, rc, inert && rc == 200 ? ", not in force" : "");
		if (rc == 200 && !inert)
			map_set(from, to);
		/* the reply's headers as webMAN 1.47.48 sent them on the E01 (2026-11-29 16:1x), cut to the caller's buffer as
		 * webman.c wm_get cuts them. "inert" = 200 without the X-PS3-Info line naming the map: not mapped. */
		if (rc == 200 && !inert)
			snprintf(resp, (size_t)resp_n, "HTTP/1.1 200 OK\r\nX-PS3-Info: [Remap: <a href=\"%s\">%s</a><br>To: <a href=\"%s\">%s</a>"
				"<p>Unmap: <a href=\"/unmap.ps3%s\">%s</a>]\r\nContent-Type: text/html;charset=UTF-8\r\nCache-Control: no-cache\r\n\r\n",
				from, from, to, to, from, from);
		else if (resp_n > 0)
			snprintf(resp, (size_t)resp_n, "HTTP/1.1 %d OK\r\nContent-Type: text/html;charset=UTF-8\r\n\r\n", rc);
	}
	return rc;
}

/* launch.c's mount */
static int mount_rc, xmb_maps_back;
static char mounted[300];

int launch_mount(const char *path, char *why, int why_n)
{
	evt("mount %s", path);
	if (mount_rc)
	{
		snprintf(why, why_n, "webMAN did not take the mount (%d)", mount_rc);
		return -mount_rc;
	}
	snprintf(mounted, sizeof mounted, "%s", path);
	if (xmb_maps_back)
		map_set(opl_helper(opl_emu())->flash, normal_helper);	/* the XMB ran onxmb.bat meanwhile */
	return 0;
}

/* ps2cap.c's system calls */
static s32 rc379;
static int n379, byte0_at_379;
static char flash_sha_at_379[65], trig_at_379[OPL_TRIG_SZ + 1], mounted_at_379[300];
static const char *trig_path_at;

static void sha_mem(const u8 *d, size_t n, char hex[65])
{
	sha256_t s;
	u8 h[32];

	sha256_init(&s);
	sha256_add(&s, d, n);
	sha256_end(&s, h);
	sha256_hex(h, hex);
}

void ps2cap_live_read(ps2cap_live_t *lv)
{
	memset(lv, 0, sizeof *lv);	/* nothing readable: the live comparisons are warnings only */
}

s32 ps2cap_sys_time(u64 *sec)
{
	*sec = 0x68FEDCBAULL;
	return 0;
}

s32 ps2cap_sys_shutdown(u16 op, const void *p, u64 n)
{
	mf_t *f = mf_find(PS2CAP_FILE), *st;
	const opl_helper_t *h = opl_helper(opl_emu());

	(void)p;
	evt("379 op %x n %llx", op, (unsigned long long)n);
	n379++;
	byte0_at_379 = f && f->n ? f->d[0] : -1;
	/* what Cobra copies into the emulator now: the stage2 path as mapped */
	flash_sha_at_379[0] = 0;
	if (h && (st = mf_find(resolve(h->flash))) != NULL)
		sha_mem(st->d, st->n, flash_sha_at_379);
	trig_at_379[0] = 0;
	trig_path_at = NULL;
	if (h && (st = mf_find(h->trigger)) != NULL && st->n == OPL_TRIG_SZ)
	{
		memcpy(trig_at_379, st->d, OPL_TRIG_SZ);
		trig_path_at = h->trigger;
	}
	snprintf(mounted_at_379, sizeof mounted_at_379, "%s", mounted);
	return rc379;
}

/* ------------------------------------------------------------------ the world */
static u8 *gx_bin, *hw_bin, *iso_bin;
static size_t gx_n, hw_n, iso_n;
static char gx_sha[65], hw_sha[65], iso_sha[65], norm_sha[65], norm_a01_sha[65];
static u8 norm_bin[3000], norm_a01_bin[3100], old_bin[51744];
#define OLD_OPL3C	"/dev_hdd0/tmp/prism_stage2_" "opl.bin"	/* the 11-28 opl3c helper still on the E01: never used */
#define NORMAL_GX	"/dev_hdd0/tmp/prism_stage2.bin"
#define NORMAL_HW	"/dev_hdd0/tmp/prism_stage2_a01.bin"
static u8 capfile[PS2CAP_FILE_SZ];
static int hand_overs, hand_over_ev;

static void hand_over(void)
{
	hand_overs++;
	hand_over_ev = n_ev;
	evt("hand over");
}

static u8 *slurp(const char *p, size_t *n)
{
	FILE *f = fopen(p, "rb");
	u8 *d;
	long k;

	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	k = ftell(f);
	fseek(f, 0, SEEK_SET);
	d = malloc((size_t)k);
	*n = fread(d, 1, (size_t)k, f);
	fclose(f);
	return *n == (size_t)k ? d : NULL;
}

/* a valid kind-1 capture (product set, both card slots empty, nothing private) */
static void capture(int kind, int byte0)
{
	memset(capfile, 0, sizeof capfile);
	capfile[0] = (u8)byte0;
	capfile[1] = (u8)kind;
	capfile[PS2CAP_PAY + 0] = 0x40;	/* a clock */
	capfile[PS2CAP_PAY + 0x09] = 0x85;	/* product */
	mf_put(PS2CAP_FILE, capfile, sizeof capfile);
}

/* family: 2 = CECHC / CECHE (gxemu), 1 = CECHA / CECHB (hwemu), 3 = netemu, 0 = not read */
static void world(int family)
{
	mf_reset();
	memset(&chk, 0, sizeof chk);
	chk.model = family;
	chk.ps2_ok = family == 1 || family == 2;
	chk.a01 = family == 1;
	normal_helper = family == 1 ? NORMAL_HW : NORMAL_GX;
	wm_rc_map = wm_rc_back = 200;
	wm_inert = wm_inert_back = 0;
	reply_cut = map_again_rc = n_opl_maps = reply_other_to = 0;
	short_write = NULL;
	mount_rc = 0;
	xmb_maps_back = 0;
	mounted[0] = 0;
	rc379 = 0;
	n379 = 0;
	byte0_at_379 = -2;
	hand_overs = 0;
	hand_over_ev = -1;
	mf_new("/dev_hdd0/tmp")->dir = 1;
	mf_new("/dev_hdd0/savedata/vmc")->dir = 1;
	mf_put("/dev_hdd0/game/PRSM00001/USRDIR/setup/prism_opl_gx.bin", gx_bin, gx_n);
	mf_put("/dev_hdd0/game/PRSM00001/USRDIR/setup/prism_opl_hw.bin", hw_bin, hw_n);
	mf_put(OPL_ISO_SRC, iso_bin, iso_n);
	mf_put(NORMAL_GX, norm_bin, sizeof norm_bin);
	mf_put(NORMAL_HW, norm_a01_bin, sizeof norm_a01_bin);
	mf_put(OLD_OPL3C, old_bin, sizeof old_bin);
	mf_put("/dev_flash/ps2emu/ps2gxemu_stage2.bin", "cobra gx stage2", 15);
	mf_put("/dev_flash/ps2emu/ps2hwemu_stage2.bin", "cobra hw stage2", 15);
	mf_put(PS2CAP_TURNOFF, "", 0);
	/* onxmb.bat has mapped the normal helper, as on every console set up for PS2 play */
	map_set(family == 1 ? "/dev_flash/ps2emu/ps2hwemu_stage2.bin" : "/dev_flash/ps2emu/ps2gxemu_stage2.bin", normal_helper);
	capture(PS2CAP_KIND_GX, 0);
	n_ev = 0;
}

static game_t entry;

/* the OPL entry with lun s, as the scan makes it (0.87: one entry, lun = the first card holding an OPL game) */
static const game_t *opl_entry(int s, int emu)
{
	static game_t l[4];
	int n;

	memset(l, 0, sizeof l);
	l[0].where = 1;
	l[0].slot = (u8)s;
	snprintf(l[0].path, sizeof l[0].path, "/PS2ISO/Game.iso");
	n = opl_add_entry(l, 1, 4, emu, OPL_ISO_SIZE, s);
	if (n != 2)
		return NULL;
	entry = l[1];
	return &entry;
}

static char det[400];

static int file_is(const char *p, const u8 *d, size_t n)
{
	mf_t *f = mf_find(p);

	return f && f->n == n && !memcmp(f->d, d, n);
}

/* what Cobra would read through the emulator's stage2 path now */
static void flash_sha(const opl_helper_t *h, char hex[65])
{
	mf_t *f = mf_find(resolve(h->flash));

	hex[0] = 0;
	if (f)
		sha_mem(f->d, f->n, hex);
}

/* what the APP reads at p (app_resolve) has this sha256 */
static int is_file_sha(const char *p, const char *sha)
{
	mf_t *f = mf_find(app_resolve(p));
	char hx[65];

	if (!f)
		return 0;
	sha_mem(f->d, f->n, hx);
	return !strcmp(hx, sha);
}

/* nothing of an OPL start happened: no trigger written, no map asked for, no mount, no syscall 379, no copies */
static int nothing_done(const opl_helper_t *h)
{
	char hx[65];

	flash_sha(h, hx);
	return !ev_has("open w /dev_hdd0/tmp/prism_lr.cfg") && !ev_has("open w /dev_hdd0/tmp/prism_a01.cfg")
		&& !ev_has("remap ") && !ev_has("mount ") && n379 == 0 && !strcmp(hx, h->emu == OPL_HW ? norm_a01_sha : norm_sha);
}

/* ------------------------------------------------------------------ 1. the pure parts */
static void t_core(void)
{
	char t[OPL_TRIG_SZ + 8], want[64];
	int lun, i, good;

	for (lun = 0; lun <= 2; lun++)
	{
		int len, pad = 1, nul = 0;

		memset(t, 0x55, sizeof t);
		good = opl_trigger(t, lun) == 0;
		len = snprintf(want, sizeof want, "PRISMLR1\nmode=opl\nlun=%d\n", lun);
		for (i = len; i < OPL_TRIG_SZ; i++)
			pad &= t[i] == '\n';
		for (i = 0; i < OPL_TRIG_SZ; i++)
			nul |= t[i] == 0;
		snprintf(det, sizeof det, "trigger lun %d: \"PRISMLR1\\nmode=opl\\nlun=%d\\n\" then '\\n' to 512 bytes, no NUL", lun, lun);
		ok(det, good && !memcmp(t, want, (size_t)len) && pad && !nul && t[OPL_TRIG_SZ] == 0x55, "not those bytes");
	}
	ok("trigger: no LUN -1 or 3 (the reader has three slots)", opl_trigger(t, -1) == -1 && opl_trigger(t, 3) == -1, "made one");

	{
		const opl_helper_t *g = opl_helper(opl_emu_for(2, 1)), *h = opl_helper(opl_emu_for(1, 1));

		ok("helper: CECHC / CECHE (family 2) = gxemu: ps2gxemu_stage2.bin -> its own helper, trigger prism_lr.cfg, the gxemu ship-set sha",
			g && g->emu == OPL_GX && !strcmp(g->flash, "/dev_flash/ps2emu/ps2gxemu_stage2.bin") && !strcmp(g->trigger, "/dev_hdd0/tmp/prism_lr.cfg")
			&& !strcmp(g->sha, gx_sha), "another choice");
		ok("helper: CECHA / CECHB (family 1) = hwemu: ps2hwemu_stage2.bin -> its own helper, trigger prism_a01.cfg, the hwemu ship-set sha",
			h && h->emu == OPL_HW && !strcmp(h->flash, "/dev_flash/ps2emu/ps2hwemu_stage2.bin") && !strcmp(h->trigger, "/dev_hdd0/tmp/prism_a01.cfg")
			&& !strcmp(h->sha, hw_sha), "another choice");
		ok("helper: netemu (family 3), a model not read (0) and a console without PS2 play get none",
			opl_emu_for(3, 1) == OPL_NONE && opl_emu_for(0, 1) == OPL_NONE && opl_emu_for(2, 0) == OPL_NONE && opl_emu_for(1, 0) == OPL_NONE
			&& !opl_helper(OPL_NONE), "one was offered");
		ok("helper: the two helpers have places of their own on the hard disk (not each other's, not the normal helpers')",
			g && h && strcmp(g->dst, h->dst) && strcmp(g->dst, NORMAL_GX) && strcmp(g->dst, NORMAL_HW) && strcmp(h->dst, NORMAL_GX)
			&& strcmp(h->dst, NORMAL_HW), "shared");
		ok("helper: neither is the 11-28 opl3c helper's name on the E01 (" OLD_OPL3C ")",
			g && h && strcmp(g->dst, OLD_OPL3C) && strcmp(h->dst, OLD_OPL3C) && strcmp(g->src, OLD_OPL3C) && strcmp(h->src, OLD_OPL3C), "it is");
		ok("carrier: its sha256 pin is the ship set's \"Prism OPL.iso\" and its size", !strcmp(OPL_ISO_SHA, iso_sha) && iso_n == OPL_ISO_SIZE, "another file");
	}

	{
		static const struct { const char *p; int want; } c[] = {
			{ "/dev_hdd0/PS2ISO/Prism OPL.iso", 1 }, { "/dev_usb000/PS2ISO/Prism OPL.iso", 1 }, { "Prism OPL.iso", 1 },
			{ "/PS2ISO/PRISM OPL.ISO", 1 }, { "/dev_hdd0/PS2ISO/prism opl.iso", 1 },
			{ "/dev_hdd0/PS2ISO/Prism Launcher.iso", 0 }, { "/dev_hdd0/PS2ISO/Prism OPL.iso.bak", 0 },
			{ "/dev_hdd0/PS2ISO/XPrism OPL.iso", 0 }, { "/dev_hdd0/PS2ISO/Prism OPL", 0 }, { "/dev_hdd0/PS2ISO/Tiny Tees.iso", 0 },
			{ "/dev_hdd0/PS2ISO/Prism OPL.iso/x.iso", 0 } };
		unsigned k;
		int bad = -1;

		for (k = 0; k < sizeof c / sizeof c[0]; k++)
			if (opl_is_carrier(c[k].p) != c[k].want && bad < 0)
				bad = (int)k;
		snprintf(det, sizeof det, "wrong for \"%s\"", bad >= 0 ? c[bad].p : "");
		ok("lists: \"Prism OPL.iso\" is recognised in any folder and any case, and nothing else is", bad < 0, det);
	}
}

/* 0.87 (G12, Bananafuzzbuddy 12-01): ONE entry "OPL", only when the scan found a card holding a game OPL lists (lun >= 0) */
static void t_entries(void)
{
	static game_t l[16];
	int n, lun;

	memset(l, 0, sizeof l);
	l[0].where = 1; l[0].slot = 1; snprintf(l[0].name, sizeof l[0].name, "Bully.iso");
	l[1].where = 2; snprintf(l[1].name, sizeof l[1].name, "Tiny Tees.iso");
	n = opl_add_entry(l, 2, 16, OPL_GX, OPL_ISO_SIZE, 1);
	ok("entries: a card with an OPL game (lun 1): ONE entry, named \"OPL\", kind OPL, carrier size, lun 1",
		n == 3 && l[2].kind == KIND_OPL && !strcmp(l[2].name, "OPL") && opl_lun_of(&l[2]) == 1 && l[2].slot == 1 && l[2].where == 2
		&& l[2].size == OPL_ISO_SIZE && !l[2].id[0], "not that entry");
	ok("entries: its path is not the carrier's (the face would hand that to webMAN) and is a list field (no tab, no line end)",
		n == 3 && strcmp(l[2].path, OPL_ISO) && !opl_is_carrier(l[2].path) && !strpbrk(l[2].path, "\t\r\n") && !strpbrk(l[2].name, "\t\r\n")
		&& strlen(l[2].path) < 200, "it is");
	for (lun = 0; lun < 3; lun++)
	{
		memset(l, 0, sizeof l);
		n = opl_add_entry(l, 0, 16, OPL_GX, OPL_ISO_SIZE, lun);
		snprintf(det, sizeof det, "lun %d: n %d, entry lun %d", lun, n, n == 1 ? opl_lun_of(&l[0]) : -9);
		ok("entries: the entry carries the lun it is given (0 Memory Stick, 1 SD, 2 CompactFlash)", n == 1 && opl_lun_of(&l[0]) == lun, det);
	}
	memset(l, 0, sizeof l);
	l[0].where = 1; l[0].slot = 1;
	ok("entries: no card holding an OPL game (lun -1): no entry, card games or not", opl_add_entry(l, 1, 16, OPL_GX, OPL_ISO_SIZE, -1) == 1, "an entry");
	ok("entries: a lun past CompactFlash: no entry", opl_add_entry(l, 1, 16, OPL_GX, OPL_ISO_SIZE, 3) == 1, "an entry");
	ok("entries: none on netemu or an unread model", opl_add_entry(l, 1, 16, opl_emu_for(3, 1), OPL_ISO_SIZE, 1) == 1
		&& opl_add_entry(l, 1, 16, opl_emu_for(0, 1), OPL_ISO_SIZE, 1) == 1 && opl_add_entry(l, 1, 16, OPL_NONE, OPL_ISO_SIZE, 1) == 1, "an entry");
	n = opl_add_entry(l, 1, 16, OPL_HW, OPL_ISO_SIZE, 1);
	ok("entries: on a CECHA / CECHB the name is plain \"OPL\" too (0.86's \"untested on CECHA/CECHB\" is gone: it ran on one)",
		n == 2 && !strcmp(l[1].name, "OPL"), l[1].name);
	ok("entries: a full list gets none", opl_add_entry(l, 1, 1, OPL_GX, OPL_ISO_SIZE, 1) == 1, "past the end");
	/* opl_lun_of */
	{
		game_t g;

		memset(&g, 0, sizeof g);
		snprintf(g.path, sizeof g.path, "opl:lun=1");
		ok("entries: a game whose path looks like an entry's is not an entry (kind)", opl_lun_of(&g) == -1, "taken for one");
		g.kind = KIND_OPL;
		snprintf(g.path, sizeof g.path, "opl:lun=3");
		ok("entries: an entry path with no such LUN is refused", opl_lun_of(&g) == -1, "taken");
		snprintf(g.path, sizeof g.path, "opl:lun=12");
		ok("entries: an entry path with more after the LUN is refused", opl_lun_of(&g) == -1, "taken");
	}
}

/* ------------------------------------------------------------------ 0.87: OPL's listing rule (opl_core.c) */
typedef struct { unsigned char *p; size_t n; } img_t;

static int rd_img(void *ctx, unsigned long long off, unsigned char *buf, unsigned len)
{
	img_t *m = (img_t *)ctx;

	if (off + len > m->n)
		return -1;
	memcpy(buf, m->p + off, len);
	return 0;
}

static void put32le(unsigned char *p, unsigned v)
{
	p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}

/* a 40-sector image: sec bytes a sector, user data at +data; raw = the raw-CD header on sector 0 (mode 1 at +16, mode 2
 * at +24); volume at 16, root at 20, SYSTEM.CNF (text, its recorded length) at 25. cnf NULL = no SYSTEM.CNF */
static img_t mkimg(int sec, int data, int raw, const char *cnf)
{
	img_t m;
	unsigned char *s, *e;
	int k;

	m.n = 40u * (size_t)sec;
	m.p = calloc(1, m.n);
	if (raw)
		for (k = 0; k < 40; k++)
		{
			unsigned char *h = m.p + (size_t)k * sec;
			int f = k + 150;

			h[0] = 0;
			memset(h + 1, 0xFF, 10);
			h[11] = 0;
			h[12] = (unsigned char)((f / 4500 / 10) * 16 + (f / 4500) % 10);
			h[13] = (unsigned char)((f / 75 % 60 / 10) * 16 + (f / 75 % 60) % 10);
			h[14] = (unsigned char)((f % 75 / 10) * 16 + (f % 75) % 10);
			h[15] = data == 16 ? 1 : 2;
		}
	s = m.p + 16 * sec + data;
	s[0] = 1;
	memcpy(s + 1, "CD001", 5);
	put32le(s + 158, 20);
	e = m.p + 20 * sec + data;
	e[0] = 34; e[32] = 1;
	e += 34;
	e[0] = 34; e[32] = 1; e[33] = 1;
	e += 34;
	if (cnf)
	{
		e[0] = 46; e[32] = 12; memcpy(e + 33, "SYSTEM.CNF;1", 12); put32le(e + 2, 25); put32le(e + 10, (unsigned)strlen(cnf));
		memcpy(m.p + 25 * sec + data, cnf, strlen(cnf));
	}
	return m;
}

static void t_rule(void)
{
	static const struct { const char *name; int want; } nm[] = {
		{ "Game.iso", OPL_FMT_PLAIN }, { "game.ISO", OPL_FMT_PLAIN }, { "Crazy Taxi (USA).bin", OPL_FMT_PLAIN }, { "x.Zso", OPL_FMT_PLAIN },
		{ "a.iso", OPL_FMT_PLAIN }, { ".iso", 0 }, { "iso", 0 }, { "", 0 }, { "Game.iso.0", 0 }, { "Game.bin.0", 0 }, { "Game.img", 0 },
		{ "Game.cso", 0 }, { "Game.cue", 0 }, { "Game.isox", 0 }, { "Game iso", 0 },
		{ "SLUS_209.46.Bully.iso", OPL_FMT_OLD }, { "SLUS_209.46.B.iso", OPL_FMT_OLD }, { "SLUS_209.46..iso", OPL_FMT_PLAIN },
		{ "SLUS-209.46.Bully.iso", OPL_FMT_PLAIN }, { "SLUS_209_46.Bully.iso", OPL_FMT_PLAIN }, { "slus_209.46.lower.BIN", OPL_FMT_OLD },
	};
	static const struct { const char *cnf; int want; } cf[] = {
		{ "BOOT2 = cdrom0:\\SLUS_209.46;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n", 1 },
		{ "BOOT2=cdrom0:\\SLUS_209.46;1\r\n", 1 },
		{ "\r\n\r\n   BOOT2 \t=   cdrom0:SLUS_209.46\r\n", 1 },
		{ "VER = 1.00\r\nBOOT2 = cdrom0:\\SCES_500.51;1\r\n", 1 },
		{ "BOOT2 = cdrom0:\\\\\\X;1", 1 },
		{ "BOOT2 = host:X", 1 },
		{ "BOOT = cdrom:\\SLUS_005.94;1\r\nTCB = 4\r\n", 0 },		/* a PS1 disc */
		{ "boot2 = cdrom0:\\SLUS_209.46;1\r\n", 0 },		/* the key's case as written */
		{ "BOOT2 = cdrom0:\;1\r\n", 0 },				/* no name */
		{ "BOOT2 = cdrom0:\r\n", 0 },
		{ "BOOT2 = SLUS_209.46;1\r\n", 0 },				/* no ':' */
		{ "BOOT2 =\r\n", 0 },
		{ "BOOT2 = ", 0 },
		{ "BOOT2", 0 },
		{ "BOO", 0 },
		{ "", 0 },
		{ "VER = 1.00\r\nVMODE = NTSC\r\n", 0 },
		{ "XBOOT2 = cdrom0:\\SLUS_209.46;1\r\n", 0 },
		{ "BOOT2X = cdrom0:\\SLUS_209.46;1\r\n", 0 },		/* the fork goes on with a NULL pointer here */
		{ "BOOT2 = cdrom0 :\\SLUS_209.46;1\r\n", 0 },		/* the key stops at the space */
	};
	char cnfbig[1100];
	unsigned char h[16];
	int i, bad = -1;

	for (i = 0; i < (int)(sizeof nm / sizeof nm[0]); i++)
		if (opl_name_format(nm[i].name) != nm[i].want && bad < 0)
			bad = i;
	snprintf(det, sizeof det, "\"%s\" -> %d, wants %d", bad >= 0 ? nm[bad].name : "", bad >= 0 ? opl_name_format(nm[bad].name) : 0, bad >= 0 ? nm[bad].want : 0);
	ok("rule: names (extension any case, old format = '_' at 4, '.' at 8 and 11, length >= 17; no split part, no other type)", bad < 0, det);
	{
		char n[200];

		memset(n, 'a', sizeof n);
		strcpy(n + 160, ".iso");
		ok("rule: a plain name part of 160 characters is listed", opl_name_format(n) == OPL_FMT_PLAIN, "skipped");
		memset(n, 'a', sizeof n);
		strcpy(n + 161, ".iso");
		ok("rule: ... of 161 is skipped (ISO_GAME_NAME_MAX)", opl_name_format(n) == 0, "listed");
		memset(n, 'a', sizeof n);
		memcpy(n, "SLUS_209.46.", 12);
		strcpy(n + 12 + 160, ".iso");
		ok("rule: an old-format name with a 160-character part is listed", opl_name_format(n) == OPL_FMT_OLD, "skipped");
		memset(n, 'a', sizeof n);
		memcpy(n, "SLUS_209.46.", 12);
		strcpy(n + 12 + 161, ".iso");
		ok("rule: ... with 161 is skipped", opl_name_format(n) == 0, "listed");
	}
	bad = -1;
	for (i = 0; i < (int)(sizeof cf / sizeof cf[0]); i++)
		if (opl_cnf_boot2(cf[i].cnf, (int)strlen(cf[i].cnf)) != cf[i].want && bad < 0)
			bad = i;
	snprintf(det, sizeof det, "\"%s\" wants %d", bad >= 0 ? cf[bad].cnf : "", bad >= 0 ? cf[bad].want : 0);
	ok("rule: SYSTEM.CNF BOOT2 lines (ps2cnf.c + GetStartupExecName)", bad < 0, det);
	memset(cnfbig, ' ', sizeof cnfbig);
	memcpy(cnfbig + 1015, "BOOT2 = cdrom0:\\X;1", 19);
	ok("rule: OPL reads 1023 bytes of SYSTEM.CNF: a BOOT2 line past them does not count",
		!opl_cnf_boot2(cnfbig, (int)sizeof cnfbig), "counted");
	memset(cnfbig, ' ', sizeof cnfbig);
	memcpy(cnfbig + 990, "BOOT2 = cdrom0:\\X;1", 19);
	ok("rule: ... one inside them does", opl_cnf_boot2(cnfbig, (int)sizeof cnfbig), "not counted");
	ok("rule: n = 0 and n < 0 hold no line", !opl_cnf_boot2("BOOT2 = cdrom0:\\X;1", 0) && !opl_cnf_boot2("BOOT2 = cdrom0:\\X;1", -1), "a line");
	/* the raw-CD header */
	memset(h, 0xFF, 16);
	h[0] = 0; h[11] = 0; h[12] = 0; h[13] = 2; h[14] = 0; h[15] = 2;
	ok("rule: raw header mode 2 -> data at +24", opl_raw_hdr(h) == 24, "not 24");
	h[15] = 1;
	ok("rule: raw header mode 1 -> data at +16", opl_raw_hdr(h) == 16, "not 16");
	{
		static const int pos[] = { 0, 1, 5, 10, 11, 12, 13, 14, 15 };
		int j, wrong = -1;

		for (j = 0; j < (int)(sizeof pos / sizeof pos[0]); j++)
		{
			unsigned char t[16];

			memcpy(t, h, 16);
			t[pos[j]] ^= pos[j] == 15 ? 0x02 : 0x01;
			if (opl_raw_hdr(t) && wrong < 0)
				wrong = pos[j];
		}
		snprintf(det, sizeof det, "byte %d changed and still a raw header", wrong);
		ok("rule: any header byte wrong (sync, MSF 00 02 00, mode 1 or 2): not raw", wrong < 0, det);
	}
	/* whole images through opl_file_listed */
	{
		static const char *const boot2 = "BOOT2 = cdrom0:\\SLUS_209.46;1\r\nVER = 1.00\r\n";
		static const char *const ps1 = "BOOT = cdrom:\\SLUS_005.94;1\r\nTCB = 4\r\n";
		img_t m;

		m = mkimg(2048, 0, 0, boot2);
		ok("rule: a 2048-byte image with BOOT2 is listed (.iso, .bin, .zso alike)", opl_file_listed("Game.iso", &m, rd_img)
			&& opl_file_listed("Game.bin", &m, rd_img) && opl_file_listed("Game.zso", &m, rd_img), "skipped");
		ok("rule: ... but not under a name OPL skips", !opl_file_listed("Game.iso.0", &m, rd_img) && !opl_file_listed("Game.cso", &m, rd_img), "listed");
		free(m.p);
		m = mkimg(2048, 0, 0, ps1);
		ok("rule: a PS1 image (BOOT, no BOOT2) is skipped", !opl_file_listed("MGS.iso", &m, rd_img), "listed");
		ok("rule: ... unless its name is old format: listed unopened", opl_file_listed("SLUS_005.94.MGS.iso", &m, rd_img), "skipped");
		free(m.p);
		m = mkimg(2048, 0, 0, NULL);
		ok("rule: a volume with no SYSTEM.CNF is skipped", !opl_file_listed("Game.iso", &m, rd_img), "listed");
		free(m.p);
		m = mkimg(2352, 24, 1, boot2);
		ok("rule: a raw Mode 2 image (header) with BOOT2 is listed", opl_file_listed("Crazy Taxi (USA).bin", &m, rd_img), "skipped");
		free(m.p);
		m = mkimg(2352, 16, 1, boot2);
		ok("rule: a raw Mode 1 image (header) with BOOT2 is listed", opl_file_listed("Game.bin", &m, rd_img), "skipped");
		free(m.p);
		m = mkimg(2352, 24, 0, boot2);
		ok("rule: raw sectors WITHOUT the header: OPL reads 2048-byte sectors, finds no volume: skipped",
			!opl_file_listed("Game.bin", &m, rd_img), "listed (the app tried a second layout)");
		free(m.p);
		m = mkimg(2352, 16, 1, boot2);
		m.p[15] = 2;	/* the header says mode 2: OPL reads at +24, and the volume sits at +16 */
		ok("rule: the header's mode picks the one layout read", !opl_file_listed("Game.bin", &m, rd_img), "listed");
		free(m.p);
		m = mkimg(2048, 0, 0, NULL);
		memcpy(m.p, "ZISO", 4);
		ok("rule: a ZISO image is counted on its magic (the app cannot inflate it), for any OPL extension",
			opl_file_listed("Game.zso", &m, rd_img) && opl_file_listed("Game.iso", &m, rd_img), "skipped");
		free(m.p);
		m.p = calloc(1, 10);
		m.n = 10;
		ok("rule: a 10-byte file is skipped (plain name)", !opl_file_listed("Game.iso", &m, rd_img), "listed");
		free(m.p);
	}
}

/* ------------------------------------------------------------------ 2. the start */
static void t_start_ok(int family)
{
	const opl_helper_t *h;
	const game_t *g;
	char why[200], want[OPL_TRIG_SZ];
	u8 before[PS2CAP_FILE_SZ];
	int r, e1, e2, e3, e4, e5, lun;
	const char *nm = family == 1 ? "hwemu" : "gxemu";

	for (lun = 0; lun <= 2; lun++)	/* Memory Stick, SD, CompactFlash */
	{
		world(family);
		h = opl_helper(opl_emu());
		g = opl_entry(lun, opl_emu());
		memcpy(before, capfile, sizeof before);
		r = h && g ? opl_start(g, hand_over, why, sizeof why) : -999;
		snprintf(det, sizeof det, "%s lun %d: a valid start returns 0 (lv2 going down) and calls syscall 379 once", nm, lun);
		ok(det, r == 0 && n379 == 1, why);
		if (!h || r || n379 != 1)
			continue;
		e1 = ev_at("open r ", 0);
		while (e1 >= 0 && strcmp(ev[e1] + 7, h->dst))
			e1 = ev_at("open r ", e1 + 1);
		e2 = ev_at("open w ", 0);
		while (e2 >= 0 && strcmp(ev[e2] + 7, h->trigger))
			e2 = ev_at("open w ", e2 + 1);
		e3 = ev_at("remap ", 0);
		e4 = ev_at("mount ", 0);
		e5 = ev_at("379 ", 0);
		snprintf(det, sizeof det, "%s lun %d: in order: the helper's sha read, the trigger, the map, the mount, syscall 379 (%d %d %d %d %d)",
			nm, lun, e1, e2, e3, e4, e5);
		ok(det, e1 >= 0 && e1 < e2 && e2 < e3 && e3 < e4 && e4 < e5, "out of order");
		opl_trigger(want, lun);
		snprintf(det, sizeof det, "%s lun %d: at syscall 379 the trigger file %s holds exactly the 512-byte opl trigger", nm, lun, h->trigger);
		ok(det, trig_path_at && !memcmp(trig_at_379, want, OPL_TRIG_SZ), "not the trigger");
		snprintf(det, sizeof det, "%s lun %d: at syscall 379 the emulator's stage2 (%s) reads the %s OPL helper (the ship set's sha256)", nm, lun,
			h->flash, nm);
		ok(det, !strcmp(flash_sha_at_379, family == 1 ? hw_sha : gx_sha), "another file");
		snprintf(det, sizeof det, "%s lun %d: the carrier mounted is /dev_hdd0/PS2ISO/Prism OPL.iso, which holds the ship set's bytes", nm, lun);
		ok(det, !strcmp(mounted_at_379, OPL_ISO) && file_is(OPL_ISO, iso_bin, iso_n), "another one");
		snprintf(det, sizeof det, "%s lun %d: an OPL start leaves the capture file's byte 0 alone (not 'P' at syscall 379, the file unchanged)", nm, lun);
		ok(det, byte0_at_379 == 0 && file_is(PS2CAP_FILE, before, sizeof before), "written");
		snprintf(det, sizeof det, "%s lun %d: no record of a sent block (no echo line for a start no capturing helper saw)", nm, lun);
		ok(det, !mf_find(PS2CAP_SENT), "made");
		snprintf(det, sizeof det, "%s lun %d: hand_over called once, after the mount, before syscall 379", nm, lun);
		ok(det, hand_overs == 1 && hand_over_ev > e4 && hand_over_ev < e5, "not so");
		snprintf(det, sizeof det, "%s lun %d: only this console's stage2 path was mapped; the other console's trigger file was not written", nm, lun);
		ok(det, !ev_names(family == 1 ? "ps2gxemu_stage2" : "ps2hwemu_stage2") && !ev_has(family == 1 ? "open w /dev_hdd0/tmp/prism_lr.cfg"
			: "open w /dev_hdd0/tmp/prism_a01.cfg"), "touched");
		snprintf(det, sizeof det, "%s lun %d: the opl3c helper (" OLD_OPL3C ") was never opened, mapped or changed", nm, lun);
		ok(det, !ev_names(OLD_OPL3C) && file_is(OLD_OPL3C, old_bin, sizeof old_bin), "used");
		snprintf(det, sizeof det, "%s lun %d: the helper was installed from the package at its own place", nm, lun);
		ok(det, file_is(h->dst, family == 1 ? hw_bin : gx_bin, family == 1 ? hw_n : gx_n), "not there");
	}
}

static void t_refuse(void)
{
	const opl_helper_t *h;
	const game_t *g;
	char why[200], hx[65];
	int r;
	mf_t *f;

	/* no capture: nothing at all */
	world(2);
	h = opl_helper(OPL_GX);
	g = opl_entry(1, OPL_GX);
	ok("the SD entry these tests start is made (one entry for one SD game)", g != NULL, "not made: the start tests cannot run");
	if (!g)
		return;
	capture(0, 0);
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("no capture: PS2CAP_NOT_SENT (main.c shows ps2cap's message)", r == PS2CAP_NOT_SENT, "another return");
	ok("no capture: nothing written: no trigger, no map, no mount, no syscall 379, no helper or carrier copied",
		nothing_done(h) && !mf_find(h->dst) && !mf_find(OPL_ISO) && hand_overs == 0, "something was done");
	world(2);
	capture(3, 0);
	n_ev = 0;
	ok("a capture of a kind Prism does not know: not started, nothing done", opl_start(g, hand_over, why, sizeof why) == PS2CAP_NOT_SENT
		&& nothing_done(h), "started");

	/* a wrong sha refuses */
	world(2);
	f = mf_find(h->src);
	f->d[1000] ^= 1;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("wrong sha: the package's helper is not the tested build: refused before the trigger, the map, the mount and 379",
		r < 0 && r != PS2CAP_NOT_SENT && nothing_done(h) && strstr(why, "not the tested build"), why);
	ok("wrong sha: ... and the bad copy is not left on the hard disk", !mf_find(h->dst), "left");
	world(2);
	mf_put(h->dst, gx_bin, gx_n);
	mf_find(h->dst)->d[77] ^= 0x80;
	mf_find(h->src)->d[77] ^= 0x80;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("wrong sha: installed and packaged helper both wrong: refused, nothing done", r < 0 && nothing_done(h), why);
	world(2);
	mf_find(OPL_ISO_SRC)->d[0x9000] ^= 1;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("wrong sha: the carrier is not the tested image: refused, nothing done", r < 0 && nothing_done(h) && !mf_find(OPL_ISO), why);
	world(2);
	mf_put(OPL_ISO, iso_bin, iso_n - 2048);
	mf_find(OPL_ISO_SRC)->d[5] ^= 1;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("wrong sha: a short carrier already on the hard disk and a bad one in the package: refused", r < 0 && nothing_done(h), why);
	/* the hard disk's copy wrong, the package's right: put right, then started */
	world(2);
	mf_put(h->dst, gx_bin, gx_n);
	mf_find(h->dst)->d[123] ^= 4;
	mf_put(OPL_ISO, "not the carrier", 15);
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("repair: a hard-disk helper and carrier that are not the tested ones are replaced from the package, then started",
		r == 0 && n379 == 1 && !strcmp(flash_sha_at_379, gx_sha) && file_is(OPL_ISO, iso_bin, iso_n), why);

	/* the trigger does not read back whole (holdout H16: a failed trigger was left armed) */
	world(2);
	short_write = h->trigger;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	f = mf_find(h->trigger);
	ok("trigger: it does not read back whole: not started (no map, no mount, no 379), and what was written is spoiled ('x')",
		r < 0 && !ev_has("remap ") && !ev_has("mount ") && n379 == 0 && f && f->n && f->d[0] == 'x', why);

	/* the map */
	world(2);
	wm_rc_map = 500;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	f = mf_find(h->trigger);
	flash_sha(h, hx);
	ok("map: webMAN refuses it: not started (no mount, no 379), the trigger spoiled ('x'), the normal helper mapped again",
		r < 0 && !ev_has("mount ") && n379 == 0 && f && f->d[0] == 'x' && !strcmp(hx, norm_sha) && !opl_map_left(), why);
	world(2);
	wm_inert = 1;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("map: webMAN says 200 but its reply does not name the map: not started, no mount",
		r < 0 && !ev_has("mount ") && n379 == 0 && strstr(why, "did not confirm"), why);
	/* 11-29 (the E01's four refusals): the app reads Cobra's own file through the mapped flash path (app_resolve), so a
	 * valid start must not hang on a read-back: here the map IS in force for Cobra at 379 */
	world(2);
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	flash_sha(h, hx);
	ok("map: the app's read of the flash path shows Cobra's own file (the console): the start still goes, the OPL helper at 379",
		r == 0 && n379 == 1 && !strcmp(flash_sha_at_379, gx_sha) && !is_file_sha("/dev_flash/ps2emu/ps2gxemu_stage2.bin", gx_sha), why);
	/* webMAN's reply cut short (a small reply buffer would cut the X-PS3-Info line): judged not confirmed */
	world(2);
	reply_cut = 60;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("map: webMAN's reply cut before the paths: not confirmed, not started", r < 0 && n379 == 0 && !ev_has("mount "), why);
	/* webMAN took the request as another target than asked (a spelling it parsed differently): not confirmed */
	world(2);
	reply_other_to = 1;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("map: webMAN's reply names another target: not confirmed, not started", r < 0 && n379 == 0 && !ev_has("mount "), why);
	/* the normal helper is gone from the hard disk: never mapped to (the stage2 path would read as nothing) */
	world(2);
	mount_rc = 404;
	mf_rm(NORMAL_GX);
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("put back: no normal helper on the hard disk: nothing mapped to it, opl_map_left() says so",
		r < 0 && opl_map_left() == 1 && !ev_names("-> " NORMAL_GX), why);
	world(2);
	mount_rc = 404;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	f = mf_find(h->trigger);
	flash_sha(h, hx);
	ok("mount refused: not started, the trigger spoiled, the normal helper mapped again (and shown in force)",
		r < 0 && n379 == 0 && f && f->d[0] == 'x' && !strcmp(hx, norm_sha) && !opl_map_left() && hand_overs == 0, why);
	world(2);
	xmb_maps_back = 1;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("map asked again before 379: the XMB mapped the normal helper back after the mount: mapped again, the OPL helper at 379",
		r == 0 && n379 == 1 && !strcmp(flash_sha_at_379, gx_sha) && ev_at("remap ", ev_at("mount ", 0)) > 0, why);
	world(2);
	xmb_maps_back = 1;
	map_again_rc = 500;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	f = mf_find(h->trigger);
	flash_sha(h, hx);
	ok("map asked again before 379: webMAN refuses it the second time: not started, trigger spoiled, normal helper mapped back",
		r < 0 && n379 == 0 && hand_overs == 0 && f && f->d[0] == 'x' && !strcmp(hx, norm_sha) && !opl_map_left(), why);
	/* lv2 refuses 379 */
	world(2);
	capture(PS2CAP_KIND_GX, 0);
	rc379 = (s32)0x80010009;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	f = mf_find(h->trigger);
	flash_sha(h, hx);
	ok("379 refused: lv2's code back, the trigger spoiled, the normal helper mapped again, byte 0 still 0, no record",
		r == (s32)0x80010009 && f && f->d[0] == 'x' && !strcmp(hx, norm_sha) && mf_find(PS2CAP_FILE)->d[0] == 0 && !mf_find(PS2CAP_SENT)
		&& !opl_map_left(), why);
	/* a stale 'P' from an earlier start whose 379 never returned: left as it is */
	world(2);
	capture(PS2CAP_KIND_GX, 'P');
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("a stale 'P' in the file: an OPL start leaves it ('P' at 379 and after)", r == 0 && byte0_at_379 == 'P' && mf_find(PS2CAP_FILE)->d[0] == 'P', why);
	world(2);
	capture(PS2CAP_KIND_GX, 'P');
	rc379 = -5;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("a stale 'P', 379 refused: still 'P' (an OPL start never clears it either)", mf_find(PS2CAP_FILE)->d[0] == 'P', "cleared");
	/* the map cannot be put back */
	world(2);
	mount_rc = 404;
	wm_rc_back = 500;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("put back fails: opl_map_left() says so (main.c then refuses every PS2 start until Prism is quit)", r < 0 && opl_map_left() == 1, "not said");
	world(2);
	mount_rc = 404;
	r = opl_start(g, hand_over, why, sizeof why);
	ok("... and a later failed start that does put it back clears it", r < 0 && opl_map_left() == 0, "still set");
	/* (mutation run 1, survivor 54: webMAN's 200 for the map back was believed without reading the path back) */
	world(2);
	mount_rc = 404;
	wm_inert_back = 1;
	n_ev = 0;
	r = opl_start(g, hand_over, why, sizeof why);
	flash_sha(h, hx);
	ok("put back: webMAN says 200 but its reply does not name the map back: opl_map_left() says so",
		r < 0 && !strcmp(hx, gx_sha) && opl_map_left() == 1, "not said");
	world(2);
	mount_rc = 404;
	opl_start(g, hand_over, why, sizeof why);
	/* not an entry, not a console for OPL */
	world(2);
	{
		game_t n2;

		memset(&n2, 0, sizeof n2);
		n2.where = 1;
		snprintf(n2.path, sizeof n2.path, "/PS2ISO/Game.iso");
		n_ev = 0;
		ok("a game that is not an OPL entry: refused, nothing done", opl_start(&n2, hand_over, why, sizeof why) < 0 && nothing_done(h), why);
	}
	world(3);
	n_ev = 0;
	ok("netemu: refused, nothing done", opl_start(g, hand_over, why, sizeof why) < 0 && !ev_has("remap ") && !ev_has("mount ") && n379 == 0, why);
	world(0);
	n_ev = 0;
	ok("a model that was not read: refused, nothing done", opl_start(g, hand_over, why, sizeof why) < 0 && !ev_has("remap ") && n379 == 0, why);
}

static void t_files(void)
{
	const opl_helper_t *h;
	char why[200];

	world(1);
	h = opl_helper(OPL_HW);
	ok("files (hwemu): nothing installed: both copied and pinned", opl_files(why, sizeof why) == 0 && file_is(h->dst, hw_bin, hw_n)
		&& file_is(OPL_ISO, iso_bin, iso_n) && !mf_find(opl_helper(OPL_GX)->dst), why);
	ok("offered: this package carries the files for this console", opl_emu_offered() == OPL_HW, "not offered");
	mf_rm(OPL_ISO_SRC);
	ok("offered: not without the carrier in the package", opl_emu_offered() == OPL_NONE, "offered");
	world(2);
	mf_rm("/dev_hdd0/game/PRSM00001/USRDIR/setup/prism_opl_gx.bin");
	ok("offered: not without this console's helper in the package", opl_emu_offered() == OPL_NONE, "offered");
	/* remove */
	world(2);
	opl_files(why, sizeof why);
	opl_remove();
	ok("remove: the carrier and the helper go", !mf_find(OPL_ISO) && !mf_find(opl_helper(OPL_GX)->dst) && file_is(OLD_OPL3C, old_bin, sizeof old_bin),
		"left, or the opl3c file touched");
	world(2);
	mf_put(OPL_ISO, "someone else's image", 20);
	opl_remove();
	ok("remove: a file of that name that is not the carrier stays", mf_find(OPL_ISO) != NULL, "deleted");
}

int main(int argc, char **argv)
{
	const char *gp = NULL, *hp = NULL, *ip = NULL;
	int i;

	for (i = 1; i + 1 < argc; i++)
	{
		if (!strcmp(argv[i], "--gx"))
			gp = argv[++i];
		else if (!strcmp(argv[i], "--hw"))
			hp = argv[++i];
		else if (!strcmp(argv[i], "--iso"))
			ip = argv[++i];
	}
	if (!gp || !hp || !ip || !(gx_bin = slurp(gp, &gx_n)) || !(hw_bin = slurp(hp, &hw_n)) || !(iso_bin = slurp(ip, &iso_n)))
	{
		printf("BROKEN: an input is missing (--gx, --hw, --iso)\n");
		return 2;
	}
	sha_mem(gx_bin, gx_n, gx_sha);
	sha_mem(hw_bin, hw_n, hw_sha);
	sha_mem(iso_bin, iso_n, iso_sha);
	for (i = 0; i < (int)sizeof norm_bin; i++)
		norm_bin[i] = (u8)(i * 7 + 1);
	for (i = 0; i < (int)sizeof norm_a01_bin; i++)
		norm_a01_bin[i] = (u8)(i * 11 + 3);
	for (i = 0; i < (int)sizeof old_bin; i++)
		old_bin[i] = (u8)(i * 13 + 5);
	sha_mem(norm_bin, sizeof norm_bin, norm_sha);
	sha_mem(norm_a01_bin, sizeof norm_a01_bin, norm_a01_sha);
	t_core();
	t_entries();
	t_rule();
	t_start_ok(2);
	t_start_ok(1);
	t_refuse();
	t_files();
	printf("opl: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
