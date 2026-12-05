/* Prism on non-BC consoles: starting netemu straight from Prism, with no XMB in between (Bananafuzzbuddy 12-03: "it goes back to
 * the xmb and then launches the disk, i don't want it to go back to the xmb").
 *
 * How the XMB starts a PS2 image on these consoles (sources, not guesses):
 *   - The XMB's PS2 start is sys_sm_shutdown(0x8202, block, 0x4F0) (vsh 0xD4E24; lr/research/ps2_block_per_console
 *     section 1). On a console with no PS2 hardware, Cobra patches that call to (0x8204, block, 0x40)
 *     (Mamba stage2 modulespatch.c 409-410: ps2tonet_patch ORI r3 0x8204, ps2tonet_size_patch LI r5 0x40).
 *   - Cobra's hook on it (storage_ext.c shutdown_copy_params_patched, 0x8204): when block +0x0C is 0 ("vsh prepared
 *     the arguments for ps2_softemu") and a PS2 image is mounted, build_netemu_params turns the CALLER's block into
 *     netemu's: it writes up to 0x26F4 bytes into the caller's buffer (+0x0B = 3, "--COBRA--" at +0x0C, +0x4D0 = 8,
 *     +0x4D7 = 6, +0x4F0..+0x26F3 rebuilt from the pads at +0x98) and saves them as NE_BOOTPARAM. It then writes
 *     /tmp/cfg.bin (the mounted path, "mount" at 0x702), which the NE module reads.
 *   - So NE_BOOTPARAM, as Cobra writes it at an XMB start of a PS2 image, holds this console's own 0x4F0 block with
 *     Cobra's edits, and every edit Cobra makes in the first 0x4F0 bytes is a per-launch field 0.86's ps2cap_reset
 *     sets back to the XMB's values (+0x0B, +0x0C..+0x2B, +0x4D0..+0x4D7). The rest is 0.86's design: the same checks
 *     against the live settings (ps2cap_check), the clock set to now, turnoff deleted, syscall 379.
 *   - BUT NOT AFTER A GAME (12-03, test3 on the slim): netemu rewrites sectors 0 and 2 of NE_BOOTPARAM during the run.
 *     After MGS the Cobra mark and every setting in sector 0 were gone (video colour space 0, which netemu's own check
 *     refuses) and sector 1 was intact; the NE module's log of that same start shows netemu opening
 *     "/game/--COBRA--/USRDIR/ISO.BIN.ENC", i.e. Cobra's conversion was there at the start. netemu writes the file at
 *     0x11b9bc (8 bytes at 0, 1 byte each at 0x4CC, 0x4CD, 0x4E0; ps2_netemu 4.93).
 *   - So the NE module (ne19) copies NE_BOOTPARAM at its init, before netemu's own code runs, into NE_BOOTCOPY, which
 *     Prism makes (0x26F4 zero bytes; the module creates no files), and Prism reads the copy, never the original.
 * With no copy yet (the first start after Install or Update) or a check failing, Prism starts the way it did: it quits
 * and webMAN presses the disc icon, and the module copies that start's file for the next one.
 *
 * The block holds this console's Wi-Fi key, PPPoE password and pad pairings: nothing here logs or returns a value
 * from it. */
#ifndef PRISM_APP_NE_DIRECT_H
#define PRISM_APP_NE_DIRECT_H
#include <ppu-types.h>

#define NE_BOOTPARAM		"/dev_hdd0/tmp/game/ps2bootparam.dat"	/* Cobra's; rewritten during a run: never read */
#define NE_BOOTCOPY		"/dev_hdd0/tmp/prism_ne_boot.dat"	/* the NE module's copy (lr/netemu mod_main.c BOOT_DST) */
#define NE_BOOTPARAM_SZ		0x26F4
#define NE_DIRECT_OP		0x8204	/* Cobra's ps2tonet_patch */
#define NE_DIRECT_ARGS		0x40	/* Cobra's ps2tonet_size_patch: what lv2 copies; Cobra reads the rest from the buffer */
#ifndef NE_DIRECT_LOG
#define NE_DIRECT_LOG		"/dev_hdd0/tmp/prism_ne_direct.log"
#endif
#define NE_DIRECT_NOT_SENT	1
#define NE_DIRECT_NO_EXIT	2	/* lv2 took the call and did not go down within NE_DIRECT_WAIT_MS */
/* 12-03, a session's review: every wait on a device has a time limit. 15 s is a session's figure, not a measurement: the
 * slim's time from the call to Prism's end was not measured (it looked immediate to Bananafuzzbuddy) */
#define NE_DIRECT_WAIT_MS	15000

/* the 0x4F0 block from a NE_BOOTCOPY file image (fn bytes): 1 = taken; 0 = no file, not NE_BOOTPARAM_SZ bytes, or
 * still Prism's zeros (the module has not copied a start into it); -1 = not Cobra's netemu conversion (+0x0B 3,
 * "--COBRA--" at +0x0C, +0x4D0 8, +0x4D7 6), so not used */
int ne_direct_block(const u8 *file, u64 fn, u8 *blk);

/* the buffer syscall 379 is given (NE_BOOTPARAM_SZ bytes, so Cobra's writes stay inside it), from a block that passed
 * ps2cap_check: the per-launch fields back to the XMB's and the clock to now (ps2cap_reset, which also clears
 * Cobra's "--COBRA--" at +0x0C, the condition of its conversion), then zeros after the block. blk is changed. */
void ne_direct_build(u8 *blk, u64 now_s, u8 *buf);

/* console (ne_direct.c): NE_BOOTCOPY made (NE_BOOTPARAM_SZ zero bytes) unless it is already that size, so the module
 * has a file to copy into; a copy already there is kept. Every netemu start calls it, either route. 0, or an error */
int ne_direct_prepare(void);

/* console: 1 = a start block that passes the checks is there */
int ne_direct_ready(void);

/* console: read, check, reset, turnoff deleted, syscall 379 (NE_DIRECT_OP, buffer, NE_DIRECT_ARGS). 0 = lv2 took
 * the call (it is going down into netemu); NE_DIRECT_NOT_SENT; or lv2's code */
int ne_direct_send(void);

/* console: ne_direct_send, then wait at most NE_DIRECT_WAIT_MS for lv2 to go down. Returns only if netemu did not
 * start: ne_direct_send's code, or NE_DIRECT_NO_EXIT (logged). The caller then takes the XMB route */
int ne_direct_go(void);
#endif
