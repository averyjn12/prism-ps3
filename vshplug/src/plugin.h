/* plugin.h: the skeleton every module from mod7 on is built on.
 * A module defines PLUGIN_NAME and plugin_main(), includes this file once, and does nothing with threads itself.
 *
 * WHY THIS EXISTS (2026-11-25, after the freezes of 16:48 and 17:40):
 * Cobra runs module_start and module_stop on a thread it makes itself, with a stack of 0x1000 bytes
 * (Cobra's source, lv2/src/modules_c.c, prx_start_module_with_thread: ppu_user_thread_create(.., 0x1000, ..)).
 * Every working plugin on this console does ONE thing there: it creates its own thread, then ends Cobra's
 * (system call 41). mod1 - mod6 also wrote a log line from that thread: cellFsOpen alone needs at least
 * 1040 bytes of it and sys_ppu_thread_create at least 1648 (tools/stackdepth.py on the console's own
 * libfs.sprx / liblv2.sprx; both are lower bounds). Six such loads worked and two froze the XMB, both with
 * nothing in the log after the start line. That this is WHY they froze is not proven. It is the one thing
 * those builds did that no working plugin does, so it is gone:
 *
 *   module_start   creates the worker thread, ends Cobra's thread. Nothing else. No file call.
 *   worker         stack 0x4000, priority 3000 (webMAN's VSH menu, sLaunch). Logs "alive" FIRST, then runs
 *                  plugin_main(), then waits to be stopped, logs "thread end", ends through the library.
 *   module_stop    creates the stop thread, joins it, reports the module stopped (461, 482), ends Cobra's thread.
 *   stop thread    stack 0x2000, priority 0 (webMAN). Sets plugin_stop, joins the worker, logs "stop".
 *
 *   BEFORE ANYTHING ELSE the worker checks that the loader linked every import (2026-11-25: one was not,
 *   its slot was followed, the XMB froze twice). stubgen.py lists every slot and what it held at link time
 *   (the address of its own stub); a slot that still holds that is not linked. Then nothing is done:
 *   one line "stopped: import number N is not linked" if the six imports the skeleton itself needs
 *   (strlen, three file calls, two thread calls: the first six of every .imports list) are linked, silence
 *   and a raw thread end if not even they are (that second case has never run anywhere).
 *
 * plugin_main() must return by itself, and soon after plugin_stop becomes non-zero.
 * No fsync, no page queries (system calls 820, 351): no working plugin makes them.
 */
#ifndef PLUGIN_H
#define PLUGIN_H

#define PLUG_NO_FSYNC
#include "plug_util.h"

extern u64 addr_by_halves(void);        /* halo.S: the address of `cursor`, built from two 16-bit halves */

#ifndef PLUGIN_WORKER_STACK
#define PLUGIN_WORKER_STACK  0x4000
#endif
#define PLUGIN_WORKER_PRIO   3000
#define PLUGIN_STOPPER_STACK 0x2000
#define PLUGIN_STOPPER_PRIO  0

extern const u32 __prx_link_count;          /* stubgen.py: how many imports, ... */
extern const u32 __prx_link_slots[];        /* ... the address of each one's slot, ... */
extern const u32 __prx_link_initial[];      /* ... and what each slot held before the loader linked it */
#define PLUGIN_OWN_IMPORTS 6                /* strlen, cellFsOpen / Write / Close, sys_ppu_thread_create / exit */

const char *cursor = PLUGIN_NAME;
static volatile u32 plugin_stop;
static u64 plugin_worker_id = NO_THREAD;
static int plugin_bad_link = -1;            /* number of the first import that is not linked, or -1 */

static int plugin_unlinked(void)
{
	u32 i, n = *(const volatile u32 *)&__prx_link_count;

	for (i = 0; i < n; i++)
		if (*(const volatile u32 *)(u64)__prx_link_slots[i] == __prx_link_initial[i])
			return (int)i;
	return -1;
}

static void plugin_main(void);

static void plugin_sleep(u32 usec) { lv2sc(SC_TIMER_USLEEP, usec, 0, 0, 0, 0, 0); }

static void plugin_worker(u64 arg)
{
	(void)arg;
	plugin_bad_link = plugin_unlinked();
	if (plugin_bad_link >= 0 && plugin_bad_link < PLUGIN_OWN_IMPORTS) {
		while (!plugin_stop)                    /* not even our own six: no library call at all */
			plugin_sleep(100000);
		lv2sc(SC_PPU_THREAD_EXIT, 0, 0, 0, 0, 0, 0);
	}
	if (plugin_bad_link >= 0) {
		static const char *const k[] = { " number=" };
		u32 v = (u32)plugin_bad_link;

		log_kv(cursor, "stopped: an import is not linked; nothing done", 1, k, &v);
	} else {
		log_kv(cursor, addr_by_halves() == (u64)&cursor ? "alive halves=ok" : "alive halves=BAD", 0, 0, 0);
		plugin_main();
	}
	while (!plugin_stop)
		plugin_sleep(100000);
	log_kv(cursor, "thread end", 0, 0, 0);
	sys_ppu_thread_exit(0);
}

static void plugin_stopper(u64 arg)
{
	u64 exit_code;

	(void)arg;
	plugin_stop = 1;
	if (plugin_worker_id != NO_THREAD)
		lv2sc(SC_PPU_THREAD_JOIN, plugin_worker_id, (u64)(u32)(u64)&exit_code, 0, 0, 0, 0);
	else
		log_kv(cursor, "stop: the worker thread was never created", 0, 0, 0);
	if (plugin_bad_link >= 0 && plugin_bad_link < PLUGIN_OWN_IMPORTS)
		lv2sc(SC_PPU_THREAD_EXIT, 0, 0, 0, 0, 0, 0);
	log_kv(cursor, "stop", 0, 0, 0);
	sys_ppu_thread_exit(0);
}

int module_start(u64 args, void *argp)
{
	(void)args; (void)argp;
	if ((s32)sys_ppu_thread_create(&plugin_worker_id, PRX_ENTRY(plugin_worker), 0, PLUGIN_WORKER_PRIO,
	                               PLUGIN_WORKER_STACK, THREAD_JOINABLE, PLUGIN_NAME "_main") != 0)
		plugin_worker_id = NO_THREAD;
	PRX_START_DONE();
	return 0;
}

int module_stop(void)
{
	u64 t = NO_THREAD, exit_code;

	if ((s32)sys_ppu_thread_create(&t, PRX_ENTRY(plugin_stopper), 0, PLUGIN_STOPPER_PRIO,
	                               PLUGIN_STOPPER_STACK, THREAD_JOINABLE, PLUGIN_NAME "_stop") == 0) {
		lv2sc(SC_PPU_THREAD_JOIN, t, (u64)(u32)(u64)&exit_code, 0, 0, 0, 0);
	} else {
		plugin_stop = 1;                /* no stop thread: wait for the worker from here (a system call, no stack) */
		if (plugin_worker_id != NO_THREAD)
			lv2sc(SC_PPU_THREAD_JOIN, plugin_worker_id, (u64)(u32)(u64)&exit_code, 0, 0, 0, 0);
	}
	PRX_STOP_DONE();
	return 0;
}

#endif
