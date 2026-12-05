/* See ne_direct.h: the console side (sysFs, ps2cap_sys.c's live settings, clock and syscall 379) */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <lv2/sysfs.h>
#include "ne_direct.h"
#include "ps2cap.h"
#include "ps2cap_core.h"
#include "version.h"

static u8 file_buf[NE_BOOTPARAM_SZ];
static u8 send_buf[NE_BOOTPARAM_SZ] __attribute__((aligned(16)));

static void dlog(const char *fmt, ...)
{
	sysFSStat st;
	va_list ap;
	FILE *f = fopen(NE_DIRECT_LOG, sysFsStat(NE_DIRECT_LOG, &st) == 0 && st.st_size > 65536 ? "w" : "a");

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
	return sysFsStat(p, &st) == 0 && (st.st_mode & 0170000) != 0040000;
}

/* the module's copy (NE_BOOTCOPY; never NE_BOOTPARAM, which netemu rewrites during a run) into file_buf; its size,
 * or -1 */
static long long file_read(void)
{
	sysFSStat st;
	s32 fd;
	u64 got = 0;

	if (sysFsStat(NE_BOOTCOPY, &st) != 0)
		return -1;
	if (st.st_size != NE_BOOTPARAM_SZ)
		return (long long)st.st_size;
	if (sysFsOpen(NE_BOOTCOPY, SYS_O_RDONLY, &fd, NULL, 0) != 0)
		return -1;
	sysFsRead(fd, file_buf, NE_BOOTPARAM_SZ, &got);
	sysFsClose(fd);
	return (long long)got;
}

int ne_direct_prepare(void)
{
	sysFSStat st;
	s32 fd, r;
	u64 put = 0;

	if (sysFsStat(NE_BOOTCOPY, &st) == 0 && st.st_size == NE_BOOTPARAM_SZ)
		return 0;	/* the module's copy (or Prism's zeros still waiting for one): kept */
	memset(file_buf, 0, sizeof file_buf);
	r = sysFsOpen(NE_BOOTCOPY, SYS_O_WRONLY | SYS_O_CREAT | SYS_O_TRUNC, &fd, NULL, 0);
	if (r == 0)
	{
		r = sysFsWrite(fd, file_buf, NE_BOOTPARAM_SZ, &put);
		sysFsClose(fd);
		sysFsChmod(NE_BOOTCOPY, 0600);	/* as Cobra's own file: it will hold the Wi-Fi key and pad pairings */
	}
	if (r == 0 && put != NE_BOOTPARAM_SZ)
		r = -1;
	dlog("prepare: " NE_BOOTCOPY " made for the module (%d)", r);
	return r;
}

static int load(const char *who, u8 *blk)
{
	ps2cap_live_t lv;
	char failed[240];
	long long n = file_read();
	int k, bad;

	k = ne_direct_block(file_buf, n < 0 ? 0 : (u64)n, blk);
	if (k <= 0)
	{
		dlog("%s: no start block: %s", who, n < 0 ? "no " NE_BOOTCOPY " (Prism makes it before a netemu start)"
			: n != NE_BOOTPARAM_SZ ? "the copy is not 0x26F4 bytes"
			: k == 0 ? "nothing copied yet (the NE module copies the next start's file; this one goes through the XMB)"
			: "the copy is not Cobra's netemu conversion (a PS2 Classic, or an older module)");
		return 0;
	}
	ps2cap_live_read(&lv);
	bad = ps2cap_check(blk, &lv, vmc_has, failed, sizeof failed);
	dlog("%s: netCtl %s: %s%s", who, lv.net_ok ? "has a network part" : "has none (network not compared)",
		bad ? "NOT VALID, failed: " : failed[0] ? "all checks passed; warnings: " : "all checks passed", failed);
	return bad == 0;
}

int ne_direct_ready(void)
{
	static u8 blk[PS2CAP_BLK_SZ];

	return load("check", blk);
}

int ne_direct_send(void)
{
	static u8 blk[PS2CAP_BLK_SZ];
	u64 sec = 0;
	s32 r;

	if (!load("send", blk))
		return NE_DIRECT_NOT_SENT;
	if (ps2cap_sys_time(&sec) != 0 || !sec)
	{
		dlog("send: not sent: the clock could not be read (syscall 145)");
		return NE_DIRECT_NOT_SENT;
	}
	ne_direct_build(blk, sec, send_buf);
	sysFsUnlink(PS2CAP_TURNOFF);	/* as ps2cap_send: the XMB deletes it when it goes to the PS2 side */
	dlog("send: syscall 379 (0x%04x, buffer 0x%x, args 0x%x)", NE_DIRECT_OP, NE_BOOTPARAM_SZ, NE_DIRECT_ARGS);
	r = ps2cap_sys_shutdown(NE_DIRECT_OP, send_buf, NE_DIRECT_ARGS);
	if (r == 0)
		return 0;	/* lv2 is going down into netemu */
	dlog("send: syscall 379 refused (0x%08x)", (u32)r);
	return r;
}

int ne_direct_go(void)
{
	unsigned ms;
	int r = ne_direct_send();

	if (r != 0)
		return r;
	for (ms = 0; ms < NE_DIRECT_WAIT_MS; ms += 100)
		usleep(100000);	/* lv2 is going down into netemu */
	dlog("send: lv2 took the call but did not go down in %u ms: the XMB route", (unsigned)NE_DIRECT_WAIT_MS);
	return NE_DIRECT_NO_EXIT;
}
