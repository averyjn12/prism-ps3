/* See ps2cap.h: the system calls behind ps2cap.c, kept apart so that the PC test (host/ps2cap_test.c) can stand in
 * for them. Nothing read here is logged. */
#include <string.h>
#include <ppu-lv2.h>
#include <sysutil/sysutil.h>
#include <net/netctl.h>
#include "ps2cap.h"
#include "webman.h"	/* wm_init: netInitialize, once */

static s32 sys_timezone(s32 *tz, s32 *summer)
{
	lv2syscall2(144, (u64)tz, (u64)summer);	/* sys_time_get_timezone: the XMB's own call for +0x2E (research section 2) */
	return_to_user_prog(s32);
}

void ps2cap_live_read(ps2cap_live_t *lv)
{
	s32 v = 0, tz = 0, summer = 0;
	union net_ctl_info dev, ip;

	memset(lv, 0, sizeof *lv);
	if (sysUtilGetSystemParamInt(SYSUTIL_SYSTEMPARAM_ID_LANG, &v) == 0)
	{
		lv->lang_ok = 1;
		lv->lang = v;
	}
	if (sys_timezone(&tz, &summer) == 0)
	{
		lv->tz_ok = 1;
		lv->tz = tz;
	}
	wm_init();
	netCtlInit();	/* a second call only says it is set up already */
	memset(&dev, 0, sizeof dev);
	memset(&ip, 0, sizeof ip);
	if (netCtlGetInfo(NET_CTL_INFO_DEVICE, &dev) == 0 && netCtlGetInfo(NET_CTL_INFO_IP_CONFIG, &ip) == 0)
	{
		lv->net_ok = 1;
		lv->net_dev = (int)dev.device;
		lv->net_ip = (int)ip.ip_config;
	}
}

s32 ps2cap_sys_time(u64 *sec)
{
	u64 nsec = 0;

	lv2syscall2(145, (u64)sec, (u64)&nsec);
	return_to_user_prog(s32);
}

/* The XMB's own PS2 start (vsh.self 0xD4E24): sys_sm_shutdown(0x8202, block, 0x4F0) reboots into the PS2 LPAR. Cobra's
 * hook on that call (storage_ext.c shutdown_copy_params_patched) records the mounted carrier in /tmp/cfg.bin and copies
 * Prism's stage2 in. Returns only if lv2 refuses. */
s32 ps2cap_sys_shutdown(u16 op, const void *p, u64 n)
{
	lv2syscall4(379, op, (u64)p, n, 0);
	return_to_user_prog(s32);
}
