/* See ps2cap.h. The console side of PS2_CAPTURE_SPEC.md "The app":
 *   1. ps2cap_startup: PS2CAP_FILE made (0x1000 zero bytes) when missing or the wrong size;
 *   2-3. load: the kind read, the block taken (kind 1) or rebuilt (kind 2), checked against the live settings;
 *   4-5. ps2cap_send: the per-launch fields reset and the clock set, 'P' at +0x000, syscall 379, 0 at +0x000 if it
 *        returns refused;
 *   6. with no valid capture, nothing is sent and the file is not touched (the caller says PS2CAP_MSG);
 *   7. the one-time echo line: what Prism sent is kept as SHA-256 hashes (PS2CAP_SENT, no values) and, at the next
 *      start-up, set against what the file holds then. With the helper honouring 'P' the file holds the same payload
 *      ("none"); a lost 'P' (or a helper without the 'P' test) gives the helper's echo of Prism's own block, compared
 *      row by row, offsets only.
 * Every log line holds check names, kinds, flags and offsets, never a value from the file. */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <lv2/sysfs.h>
#include "ps2cap.h"
#include "sha256.h"
#include "version.h"

static u8 file_buf[PS2CAP_FILE_SZ];

static void plog(const char *fmt, ...)
{
	sysFSStat st;
	va_list ap;
	FILE *f = fopen(PS2CAP_LOG, sysFsStat(PS2CAP_LOG, &st) == 0 && st.st_size > 65536 ? "w" : "a");

	if (!f)
		return;
	fprintf(f, "v%s ", APP_VERSION);
	va_start(ap, fmt);
	vfprintf(f, fmt, ap);
	va_end(ap);
	fputc('\n', f);
	fclose(f);
}

static int vmc_has(const char *name)
{
	char p[sizeof PS2CAP_VMC_DIR + 0x80];
	sysFSStat st;

	snprintf(p, sizeof p, PS2CAP_VMC_DIR "%s", name);
	return sysFsStat(p, &st) == 0 && (st.st_mode & 0170000) != 0040000;	/* a folder of that name is no card */
}

/* 0 = the whole file read; it must be exactly PS2CAP_FILE_SZ */
static int file_read(u8 *buf)
{
	sysFSStat st;
	s32 fd;
	u64 got = 0;
	int r;

	if (sysFsStat(PS2CAP_FILE, &st) != 0 || st.st_size != PS2CAP_FILE_SZ)
		return -1;
	if (sysFsOpen(PS2CAP_FILE, SYS_O_RDONLY, &fd, NULL, 0) != 0)
		return -2;
	r = sysFsRead(fd, buf, PS2CAP_FILE_SZ, &got);
	sysFsClose(fd);
	return r == 0 && got == PS2CAP_FILE_SZ ? 0 : -3;
}

/* one byte in place (never creates, never grows): 0 = written */
static int file_put(unsigned off, u8 v)
{
	s32 fd;
	u64 pos = 0, w = 0;
	int r;

	if (sysFsOpen(PS2CAP_FILE, SYS_O_RDWR, &fd, NULL, 0) != 0)
		return -1;
	r = sysFsLseek(fd, (s64)off, 0, &pos) == 0 && sysFsWrite(fd, &v, 1, &w) == 0 && w == 1 ? 0 : -2;
	if (sysFsClose(fd) != 0 && r == 0)
		r = -3;
	return r;
}

/* made the way launch.c makes the trigger file, which the helper already writes in place ('x') */
static int file_make(void)
{
	static const u8 zero[PS2CAP_FILE_SZ];
	sysFSStat st;
	FILE *f = fopen(PS2CAP_FILE, "wb");
	size_t n;

	if (!f)
		return -1;
	n = fwrite(zero, 1, sizeof zero, f);
	if (fclose(f) != 0 || n != sizeof zero)
		return -2;
	sysFsChmod(PS2CAP_FILE, 0666);
	return sysFsStat(PS2CAP_FILE, &st) == 0 && st.st_size == PS2CAP_FILE_SZ ? 0 : -3;
}

static unsigned pay_len(int kind)
{
	return kind == PS2CAP_KIND_GX ? PS2CAP_BLK_SZ : kind == PS2CAP_KIND_HW ? PS2CAP_HW_SZ : 0;
}

static void hash(const u8 *p, unsigned n, u8 out[32])
{
	sha256_t s;

	sha256_init(&s);
	sha256_add(&s, p, n);
	sha256_end(&s, out);
}

/* ---- what Prism sent: "PRSMSNT1", kind, 7 zero bytes, SHA-256 of the payload it read, of the block it sent, then
 * of each 16-byte row of that block (offsets for the echo line). It sits beside the capture itself on the hard disk;
 * like the capture it is never logged or copied anywhere. */
#define SENT_MAGIC	"PRSMSNT1"
#define SENT_SZ		(16 + 32 + 32 + PS2CAP_ROWS * 32)
static u8 sent_rec[SENT_SZ];

static int sent_write(int kind, const u8 *blk)
{
	FILE *f;
	size_t n;

	memset(sent_rec, 0, sizeof sent_rec);
	memcpy(sent_rec, SENT_MAGIC, 8);
	sent_rec[8] = (u8)kind;
	hash(file_buf + PS2CAP_PAY, pay_len(kind), sent_rec + 16);
	hash(blk, PS2CAP_BLK_SZ, sent_rec + 48);
	ps2cap_rows(blk, (u8 (*)[32])(sent_rec + 80));
	f = fopen(PS2CAP_SENT, "wb");
	if (!f)
		return -1;
	n = fwrite(sent_rec, 1, sizeof sent_rec, f);
	return fclose(f) == 0 && n == sizeof sent_rec ? 0 : -2;
}

static int sent_read(void)
{
	FILE *f = fopen(PS2CAP_SENT, "rb");
	size_t n;

	if (!f)
		return 0;
	n = fread(sent_rec, 1, sizeof sent_rec, f);
	fclose(f);
	return n == sizeof sent_rec && !memcmp(sent_rec, SENT_MAGIC, 8);
}

/* the one-time line, at the first start-up after a Prism start (file_ok: file_buf holds the file as it is now) */
static void echo_line(int file_ok)
{
	static u8 blk[PS2CAP_BLK_SZ], rows[PS2CAP_ROWS][32];
	u8 h[32];
	char at[PS2CAP_ROWS * 7 + 8];
	sysFSStat st;
	int k, r, nd = 0;

	if (sysFsStat(PS2CAP_SENT, &st) != 0)
		return;
	if (!sent_read())
	{
		sysFsUnlink(PS2CAP_SENT);
		plog("echo: the record of the last Prism start is not whole: dropped");
		return;
	}
	sysFsUnlink(PS2CAP_SENT);	/* one line, once */
	if (!file_ok)
	{
		plog("echo: the block file was remade: nothing to compare");
		return;
	}
	if (file_buf[0] == 'P')
	{
		plog("echo: 'P' is still set: no helper saw Prism's last start");
		return;
	}
	k = file_buf[1];
	if (pay_len(k))
		hash(file_buf + PS2CAP_PAY, pay_len(k), h);
	if (k == sent_rec[8] && pay_len(k) && !memcmp(h, sent_rec + 16, 32))
	{
		plog("echo: none: the helper cleared 'P' and captured nothing after Prism's last start (kind %d unchanged)", k);
		return;
	}
	if (ps2cap_block(file_buf, blk) <= 0)
	{
		plog("echo: the file changed since Prism's last start and holds no block now (kind %d)", k);
		return;
	}
	hash(blk, PS2CAP_BLK_SZ, h);
	if (!memcmp(h, sent_rec + 48, 32))
	{
		plog("echo: kind %d, the same as the block Prism sent", k);
		return;
	}
	ps2cap_rows(blk, rows);
	at[0] = 0;
	for (r = 0; r < PS2CAP_ROWS; r++)
		if (memcmp(rows[r], sent_rec + 80 + 32 * r, 32))
		{
			snprintf(at + strlen(at), sizeof at - strlen(at), " +0x%03X", 16 * r);
			nd++;
		}
	plog("echo: kind %d differs from the block Prism sent in %d of %d 16-byte rows:%s (a PS2 start from the XMB in between reads the same way)",
		k, nd, PS2CAP_ROWS, at);
}

void ps2cap_startup(void)
{
	sysFSStat st;
	int there = sysFsStat(PS2CAP_FILE, &st) == 0, ok = 0;

	if (!there || st.st_size != PS2CAP_FILE_SZ)
	{
		int r = file_make();

		plog("start-up: the block file was %s: made, 0x1000 zero bytes (%d)", there ? "the wrong size" : "missing", r);
	}
	else if (file_read(file_buf) == 0)
	{
		ok = 1;
		plog("start-up: block file kind %d, byte 0 %s", file_buf[1], file_buf[0] == 'P' ? "'P'" : file_buf[0] ? "set, not 'P'" : "clear");
	}
	else
		plog("start-up: the block file could not be read");
	echo_line(ok);
}

/* read, rebuild, check: 1 = a valid capture, blk holds its block (file_buf the whole file) */
static int load(const char *who, u8 *blk, int *kind)
{
	ps2cap_live_t lv;
	char failed[240];
	int n;

	*kind = 0;
	if (file_read(file_buf) != 0)
	{
		plog("%s: no capture: the block file is missing or not 0x1000 bytes", who);
		return 0;
	}
	*kind = ps2cap_block(file_buf, blk);
	if (*kind <= 0)
	{
		plog("%s: no capture: kind %d%s", who, file_buf[1], *kind == -2 ? " without ps2_emu's block-received guard"
			: *kind == -1 ? ", not a kind Prism knows" : "");
		return 0;
	}
	ps2cap_live_read(&lv);
	n = ps2cap_check(blk, &lv, vmc_has, failed, sizeof failed);
	/* (11-29: '~' names are warnings, against the live settings: logged, never a refusal; ps2cap_core.c warn()) */
	plog("%s: kind %d, netCtl %s: %s%s", who, *kind, lv.net_ok ? "has a network part" : "has none (network not compared)",
		n ? "NOT VALID, failed: " : failed[0] ? "all checks passed; warnings: " : "all checks passed", failed);
	return n == 0;
}

int ps2cap_ready(void)
{
	static u8 blk[PS2CAP_BLK_SZ];
	int kind;

	return load("check", blk, &kind);
}

int ps2cap_send(void)
{
	static u8 blk[PS2CAP_BLK_SZ] __attribute__((aligned(16)));
	u64 sec = 0;
	int kind, r, p, rec;

	if (!load("send", blk, &kind))
		return PS2CAP_NOT_SENT;
	if (ps2cap_sys_time(&sec) != 0 || !sec)
	{
		plog("send: not sent: the clock could not be read (syscall 145); a capture's own clock is never sent");
		return PS2CAP_NOT_SENT;
	}
	ps2cap_reset(blk, sec);
	rec = sent_write(kind, blk);
	/* The XMB makes /dev_hdd0/tmp/turnoff at boot and deletes it when it powers down or goes to PS2 mode; still there
	 * at the next boot = "the system was not turned off properly". Every app that powers the console down itself
	 * deletes it first (webMAN's DELETE_TURNOFF, its updater: sysLv2FsUnlink(TMP_DIR "/turnoff") before syscall 379).
	 * v0.5-v0.9 did not, and the owner got the warning after every PS2 game started from the app (2026-11-22). */
	sysFsUnlink(PS2CAP_TURNOFF);
	p = file_put(0, 'P');	/* a lost 'P' is harmless (PS2_CAPTURE_SPEC.md): the start goes on */
	plog("send: kind %d, record %d, 'P' %d, syscall 379", kind, rec, p);
	r = ps2cap_sys_shutdown(0x8202, blk, PS2CAP_BLK_SZ);
	if (r != 0)
	{
		/* refused: nothing went to the PS2 side. 0 means lv2 is going down, and 'P' must stay for the helper */
		p = file_put(0, 0);
		sysFsUnlink(PS2CAP_SENT);
		plog("send: syscall 379 refused (0x%08x); 'P' cleared %d", (u32)r, p);
	}
	return r;
}

/* 0.86: an OPL start (opl.c). The same block as ps2cap_send() sends (read, checked, the per-launch fields reset, the
 * clock now, the turnoff file gone first), but byte 0 of the file is never written and no record is made: the OPL
 * helper (LR_OPL) captures nothing and never clears a 'P', so a 'P' left by an OPL start would make the NEXT XMB start
 * capture nothing (PS2_CAPTURE_SPEC.md "The file"), and a record would give the next start-up an echo line about a
 * start no capturing helper saw. Keep in step with ps2cap_send(); its lines are worded apart on purpose
 * (host/ps2cap_mutants.py plants faults in each by text that must occur once). */
int ps2cap_send_opl(void)
{
	static u8 ob[PS2CAP_BLK_SZ] __attribute__((aligned(16)));
	u64 now = 0;
	int k, rc;

	if (!load("send-opl", ob, &k))
		return PS2CAP_NOT_SENT;
	if (ps2cap_sys_time(&now) != 0 || !now)
	{
		plog("send-opl: not sent: the clock could not be read (syscall 145); a capture's own clock is never sent");
		return PS2CAP_NOT_SENT;
	}
	ps2cap_reset(ob, now);
	(void)sysFsUnlink(PS2CAP_TURNOFF);	/* why: ps2cap_send() */
	plog("send-opl: kind %d, byte 0 and the record left as they are (the OPL helper captures nothing), syscall 379", k);
	rc = ps2cap_sys_shutdown(0x8202 /* the XMB's PS2 start, as ps2cap_send */, ob, PS2CAP_BLK_SZ);
	if (rc != 0)
		plog("send-opl: syscall 379 refused (0x%08x); byte 0 left as it was", (u32)rc);
	return rc;
}
