/* See opl.h. OPL for Prism, the console side (SHIPSET_086.md section 3, "Starting it"):
 *   0. this console's own PS2 start block must be there (ps2cap_ready): an OPL start goes through syscall 379 like any
 *      PS2 start, and OPL's games save to the PS3 memory cards that block names. Nothing is written without it.
 *   1. the helper for this console (gxemu or hwemu) and "Prism OPL.iso" on the hard disk, sha256-checked at EVERY start
 *      and copied from the package where they differ (as setup.c installs the normal helper and launcher image);
 *   2. the one-shot trigger, written and read back;
 *   3. the emulator's stage2 path-mapped to the OPL helper through webMAN's /remap.ps3 (Cobra's map, kernel RAM only:
 *      the way launch.c pps_link redirects a path; NOT onxmb.bat), judged by webMAN's reply naming the map (remap():
 *      a read through the mapped /dev_flash path shows Cobra's own file whatever is mapped, 11-29);
 *   4. the carrier mounted by launch.c's own mount;
 *   5. the map asked for once more (an XMB that runs onxmb.bat maps the normal helper back), then the block sent
 *      WITHOUT 'P' (ps2cap_send_opl): the OPL helper captures nothing and would never clear one.
 * A start that does not happen takes back what it put in place: the trigger spoiled ('x', as the helper does), the
 * normal helper mapped back (the map onxmb.bat makes), webMAN's reply naming it. If that cannot be shown, opl_map_left() stops
 * every PS2 start until Prism is quit (the XMB then runs onxmb.bat). The log, /dev_hdd0/tmp/prism_opl.log, has paths,
 * steps and return codes only. */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <lv2/sysfs.h>
#include "opl.h"
#include "check.h"
#include "ps2cap.h"
#include "launch.h"
#include "setup.h"
#include "webman.h"
#include "sha256.h"
#include "version.h"

#define OPL_LOG	"/dev_hdd0/tmp/prism_opl.log"

static int map_left;

static void olog(const char *fmt, ...)
{
	sysFSStat st;
	va_list ap;
	FILE *f = fopen(OPL_LOG, sysFsStat(OPL_LOG, &st) == 0 && st.st_size > 65536 ? "w" : "a");

	if (!f)
		return;
	fprintf(f, "v%s ", APP_VERSION);
	va_start(ap, fmt);
	vfprintf(f, fmt, ap);
	va_end(ap);
	fputc('\n', f);
	fclose(f);
}

int opl_emu(void)
{
	return opl_emu_for(model_family(chk.model), chk.ps2_ok);
}

static int exists(const char *p)
{
	sysFSStat st;

	return sysFsStat(p, &st) == 0;
}

int opl_emu_offered(void)
{
	const opl_helper_t *h = opl_helper(opl_emu());

	return h && exists(h->src) && exists(OPL_ISO_SRC) ? h->emu : OPL_NONE;
}

int opl_map_left(void)
{
	return map_left;
}

/* sha256 of a file, 64 hex digits: 0, or -1 (not there or not readable) */
static int file_sha(const char *p, char hex[65])
{
	static u8 b[64 * 1024];
	sha256_t s;
	u8 d[32];
	s32 fd;
	u64 got = 0;
	int r = 0;

	hex[0] = 0;
	if (sysFsOpen(p, SYS_O_RDONLY, &fd, NULL, 0) != 0)
		return -1;
	sha256_init(&s);
	for (;;)
	{
		if (sysFsRead(fd, b, sizeof b, &got) != 0)
		{
			r = -1;
			break;
		}
		if (!got)
			break;
		sha256_add(&s, b, got);
	}
	sysFsClose(fd);
	if (r)
		return r;
	sha256_end(&s, d);
	sha256_hex(d, hex);
	return 0;
}

static int is_pinned(const char *p, const char *sha)
{
	char hex[65];

	return file_sha(p, hex) == 0 && !strcmp(hex, sha);
}

/* src -> dst, made or cut to 0 first; 0666. -1 = src not there (dst untouched) */
static int copy_file(const char *src, const char *dst)
{
	static u8 b[256 * 1024];
	s32 fi, fo;
	int r = 0;

	if (sysFsOpen(src, SYS_O_RDONLY, &fi, NULL, 0) != 0)
		return -1;
	if (sysFsOpen(dst, SYS_O_WRONLY | SYS_O_CREAT | SYS_O_TRUNC, &fo, NULL, 0) != 0)
	{
		sysFsClose(fi);
		return -2;
	}
	for (;;)
	{
		u64 n = 0, w = 0;

		if (sysFsRead(fi, b, sizeof b, &n) != 0)
		{
			r = -3;
			break;
		}
		if (!n)
			break;
		if (sysFsWrite(fo, b, n, &w) != 0 || w != n)
		{
			r = -4;
			break;
		}
	}
	sysFsClose(fi);
	if (sysFsClose(fo) != 0 && !r)
		r = -5;
	sysFsChmod(dst, 0666);
	return r;
}

/* dst holds exactly the tested bytes (sha), copied from src first where it does not: 0, or -1 (why says) */
static int ensure(const char *src, const char *dst, const char *sha, const char *what, char *why, int n)
{
	int r;

	if (is_pinned(dst, sha))
		return 0;
	r = copy_file(src, dst);
	if (r == 0 && is_pinned(dst, sha))
	{
		olog("files: %s was missing or not the tested build: copied from the package", dst);
		return 0;
	}
	if (r != -1 && r != -2)
		sysFsUnlink(dst);	/* never left there to be mapped or mounted by mistake */
	olog("files: %s: the copy from %s is not the tested build (copy %d): refused", dst, src, r);
	snprintf(why, n, "%s is not the tested build%s: reinstall Prism", what, r == -1 ? " and this Prism does not carry it" : "");
	return -1;
}

int opl_files(char *why, int n)
{
	const opl_helper_t *h = opl_helper(opl_emu());

	why[0] = 0;
	if (!h)
	{
		snprintf(why, n, "OPL runs on the CECHA / CECHB and CECHC / CECHE only");
		return -60;
	}
	if (ensure(h->src, h->dst, h->sha, "the OPL helper", why, n))
		return -61;
	sysFsMkdir("/dev_hdd0/PS2ISO", 0777);
	if (ensure(OPL_ISO_SRC, OPL_ISO, OPL_ISO_SHA, OPL_ISO_NAME, why, n))
		return -62;
	return 0;
}

/* 2: the trigger, read back whole */
static int arm(const opl_helper_t *h, int lun)
{
	char t[OPL_TRIG_SZ], back[OPL_TRIG_SZ];
	FILE *f;
	int k;

	if (opl_trigger(t, lun))
		return -1;
	f = fopen(h->trigger, "wb");
	if (!f)
		return -2;
	k = (int)fwrite(t, 1, sizeof t, f);
	if (fclose(f) != 0 || k != (int)sizeof t)
		return -3;
	f = fopen(h->trigger, "rb");
	if (!f)
		return -4;
	k = (int)fread(back, 1, sizeof back, f);
	fclose(f);
	return k == (int)sizeof back && !memcmp(t, back, sizeof t) ? 0 : -5;
}

/* the helper's own way of spending a trigger: its first byte spoiled (launch.c launch_disarm) */
static void disarm(const opl_helper_t *h)
{
	FILE *f = fopen(h->trigger, "r+b");
	char b[8];

	if (!f)
		return;
	if (fread(b, 1, 8, f) == 8 && !memcmp(b, "PRISMLR1", 8))
	{
		fseek(f, 0, SEEK_SET);
		fputc('x', f);
	}
	fclose(f);
}

/* Cobra's path map through webMAN (launch.c pps_link). Returns 200 only when webMAN answered 200 AND its reply's
 * X-PS3-Info header names both paths as it took them ("Remap: <a href="from">..</a><br>To: <a href="to">"), as
 * webMAN 1.47.48 does (E01, 2026-11-29 16:1x); 200 without that line is -200.
 * 0.86, 11-29: the map can NOT be judged by reading the mapped /dev_flash path back. The app (and webMAN's FTP) read
 * Cobra's own file there even while the kernel's load of the stage2 follows the map (lr/README "Traps", 11-20; OPL
 * G1-G3 ran with this map). The first 0.86 read it back and refused every start on the E01 (prism_opl.log, 4 tries). */
static int remap(const char *from, const char *to)
{
	char ea[320], eb[320], url[700], resp[1536], want[340];
	int r;

	wm_urlenc(ea, sizeof ea, from);
	wm_urlenc(eb, sizeof eb, to);
	snprintf(url, sizeof url, "/remap.ps3%s&to=%s", ea, eb);
	r = wm_get(url, resp, sizeof resp);
	if (r != 200)
		return r;
	snprintf(want, sizeof want, "Remap: <a href=\"%s\">", from);
	if (!strstr(resp, want))
		return -200;
	snprintf(want, sizeof want, "To: <a href=\"%s\">", to);
	return strstr(resp, want) ? 200 : -200;
}

/* after a start that did not happen: the trigger spent, the normal helper (there and readable) mapped back, what
 * onxmb.bat maps, with webMAN's reply naming it (remap above). map_left says whether that could not be shown. */
static void put_back(const opl_helper_t *h)
{
	const char *normal = setup_helper_path();
	char b[65];
	int r = -1;

	disarm(h);
	if (normal && file_sha(normal, b) == 0)
		r = remap(h->flash, normal);
	map_left = r != 200;
	olog("put back: %s to %s: webMAN %d, %s", h->flash, normal ? normal : "(no normal helper)", r,
		map_left ? "NOT shown to be in force: no PS2 start until Prism is quit" : "webMAN took it");
}

int opl_start(const game_t *g, void (*hand_over)(void), char *why, int n)
{
	const opl_helper_t *h = opl_helper(opl_emu());
	int lun = opl_lun_of(g), r;

	why[0] = 0;
	if (!h)
	{
		snprintf(why, n, "OPL runs on the CECHA / CECHB and CECHC / CECHE only");
		return -60;
	}
	if (lun < 0)
	{
		snprintf(why, n, "that is not an OPL entry");
		return -63;
	}
	/* 0 */
	if (!ps2cap_ready())
	{
		olog("start: lun %d: no valid capture of this console's start block: nothing written", lun);
		return PS2CAP_NOT_SENT;
	}
	olog("start: lun %d, %s", lun, h->emu == OPL_HW ? "hwemu (OPL has never run on a CECHA / CECHB)" : "gxemu");
	/* 1 */
	r = opl_files(why, n);
	if (r)
		return r;
	/* 2 */
	r = arm(h, lun);
	olog("trigger %s (lun %d): %d", h->trigger, lun, r);
	if (r)
	{
		disarm(h);
		snprintf(why, n, "could not write OPL's trigger file (%d)", r);
		return -64;
	}
	/* 3 */
	r = remap(h->flash, h->dst);
	olog("map %s to %s: webMAN %d", h->flash, h->dst, r);
	if (r != 200)
	{
		if (r == -200)
			snprintf(why, n, "webMAN did not confirm the map of the PS2 stage2 to the OPL helper");
		else
			snprintf(why, n, "webMAN did not take the map of the PS2 stage2 to the OPL helper (%d)", r);
		put_back(h);
		return -65;
	}
	/* 4 */
	r = launch_mount(OPL_ISO, why, n);
	olog("mount %s: %d", OPL_ISO, r);
	if (r)
	{
		put_back(h);
		return r < 0 ? r : -66;
	}
	/* 5: the map asked for once more, last thing before 379: an XMB that ran onxmb.bat meanwhile mapped the normal
	 * helper back, and a read-back cannot tell (remap) */
	r = remap(h->flash, h->dst);
	olog("map again before the start: webMAN %d", r);
	if (r != 200)
	{
		snprintf(why, n, "webMAN did not confirm the map of the PS2 stage2 to the OPL helper the second time (%d)", r);
		put_back(h);
		return -67;
	}
	if (hand_over)
		hand_over();
	r = ps2cap_send_opl();
	if (r == 0)
		return 0;	/* lv2 is going down into the PS2 LPAR */
	if (r != PS2CAP_NOT_SENT)
		snprintf(why, n, "the PS2 hand-over was refused (lv2 0x%08x)", (u32)r);
	olog("send: %d: not started", r);
	put_back(h);
	return r;
}

void opl_remove(void)
{
	int e;

	if (is_pinned(OPL_ISO, OPL_ISO_SHA))
		sysFsUnlink(OPL_ISO);
	if (map_left)
		return;		/* the stage2 path still reads the OPL helper: deleted, it would read as nothing until a restart */
	for (e = OPL_GX; e <= OPL_HW; e++)
		sysFsUnlink(opl_helper(e)->dst);
}
