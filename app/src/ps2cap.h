/* 0.86: Prism's PS2 starts use this console's own start block, captured by the PS2 helper from an XMB start
 * (lr/app/PS2_CAPTURE_SPEC.md "The app"). Prism never sends a template. ps2cap_core.c holds the checks and the
 * rebuild; this file the console side; ps2cap_sys.c the system calls (a PC test brings its own, host/ps2cap_test.c). */
#ifndef PRISM_APP_PS2CAP_H
#define PRISM_APP_PS2CAP_H
#include <ppu-types.h>
#include "ps2cap_core.h"

#define PS2CAP_FILE	"/dev_hdd0/tmp/prism_block.bin"		/* the helper's ufs path: /tmp/prism_block.bin */
/* What Prism sent last, for the one-time echo line at the next start-up: SHA-256 hashes only, no value of the block
 * (and not a prism_*.log / prism_*.cfg name, so logcopy.c never takes it) */
#define PS2CAP_SENT	"/dev_hdd0/tmp/prism_block_sent.bin"
#define PS2CAP_LOG	"/dev_hdd0/tmp/prism_ps2block.log"	/* check names, kinds, flags, offsets: never a value */
#define PS2CAP_VMC_DIR	"/dev_hdd0/savedata/vmc/"
#define PS2CAP_TURNOFF	"/dev_hdd0/tmp/turnoff"

/* launch_ps2_now() / ps2cap_send() return this when there was no valid capture (syscall 379 was not called) */
#define PS2CAP_NOT_SENT	1
#define PS2CAP_MSG	"Not started: this console's PS2 settings are not known yet. Start any PS2 game once from the XMB (a webMAN shortcut counts), then try again here."

/* at start-up: the file made if it is missing or the wrong size (0x1000 zero bytes); the one-time echo line */
void ps2cap_startup(void);
/* 1 = a valid capture is there now (nothing written) */
int  ps2cap_ready(void);
/* read, rebuild, check, reset, 'P', syscall 379. Returns only if it did not go down: PS2CAP_NOT_SENT, or lv2's code */
int  ps2cap_send(void);
/* 0.86: the same for an OPL start (opl.c), WITHOUT 'P' at +0x000 and without the record: the OPL helper captures
 * nothing and would never clear a 'P' (the next XMB start's capture would be skipped). Returns as ps2cap_send() */
int  ps2cap_send_opl(void);

/* ps2cap_sys.c (the console), or a test's stand-ins */
void ps2cap_live_read(ps2cap_live_t *lv);
s32  ps2cap_sys_time(u64 *sec);				/* syscall 145 */
s32  ps2cap_sys_shutdown(u16 op, const void *p, u64 n);	/* syscall 379 */
#endif
