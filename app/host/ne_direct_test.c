/* Prism on non-BC consoles (ne_direct.h): the start block Prism sends netemu, against a stand-in for Cobra's hook.
 *
 * cobra_0x8204() below is Mamba stage2 storage_ext.c's shutdown_copy_params_patched (the 0x8204 branch, a mounted PS2
 * image) and build_netemu_params, copied (lines 2787-2830 and 2860-2882): lv2 copies `args` bytes into the kernel; when
 * kernel byte 12 is 0 Cobra converts the CALLER's buffer in place and saves it as ps2bootparam.dat.
 *
 * The test: an XMB start (vsh's 0x4F0 block, 0x40 args per Cobra's ps2tonet_size_patch) through the stand-in gives the
 * file the console keeps; Prism reads that file, and what it sends must come out of the stand-in as the SAME file and
 * the same 0x40 netemu arguments (the clock aside, which Prism sets to now). Also the refusals.
 *   gcc -I stub -I ../src ne_direct_test.c ../src/ne_direct_core.c ../src/ps2cap_core.c ../src/sha256.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ne_direct.h"
#include "ps2cap_core.h"

static int fails, checks;

static void ok(const char *what, int c)
{
	checks++;
	if (!c)
	{
		fails++;
		printf("FAIL %s\n", what);
	}
}

#include "cobra_standin.h"	/* cobra_0x8204 (Cobra's hook), netemu_run (what a run leaves) */

/* ---------------------------------------------------------------- the test */
int main(void)
{
	static unsigned char vsh[0x600 + NE_BOOTPARAM_SZ], xmb[PS2CAP_BLK_SZ], file[NE_BOOTPARAM_SZ], net[0x40];
	static unsigned char blk[PS2CAP_BLK_SZ], buf[NE_BOOTPARAM_SZ], file2[NE_BOOTPARAM_SZ], net2[0x40], bad[NE_BOOTPARAM_SZ];
	const unsigned long long now = 0x0000000068A1B2C3ULL;
	int i;

	/* the XMB's block: every byte set (so a byte Prism loses shows), the per-launch fields as vsh sends them for a
	 * disc start (0), two pads at +0x98, the clock = now (so the two runs can be compared whole) */
	srand(1203);
	for (i = 0; i < (int)sizeof vsh; i++)
		vsh[i] = (unsigned char)(rand() & 0xFF);
	vsh[0x0B] = 0;
	memset(vsh + 0x0C, 0, 0x20);
	vsh[0x2C] = 0;
	memset(vsh + 0x4D0, 0, 8);
	memset(vsh + 0x98, 0, 8 * 11);
	vsh[0x98 + 7] = 1;
	vsh[0xA0 + 7] = 2;
	for (i = 0; i < 8; i++)
		vsh[i] = (unsigned char)(now >> (56 - 8 * i));

	/* 1. the XMB's start: what the console keeps. Cobra converts the caller's buffer IN PLACE, so the XMB's block is
	 * kept apart first (xmb) for the comparisons */
	memcpy(xmb, vsh, sizeof xmb);
	cobra_0x8204(vsh, NE_DIRECT_ARGS, file, net);
	ok("stand-in: the XMB's block is converted (byte 12 is 0)", conv_ran);

	/* 2. Prism reads it */
	ok("the kept file is taken (1)", ne_direct_block(file, NE_BOOTPARAM_SZ, blk) == 1);
	ok("its block is the XMB's but for Cobra's per-launch edits", !memcmp(blk + 0x2D, xmb + 0x2D, 0x4D0 - 0x2D)
		&& !memcmp(blk + 0x4D8, xmb + 0x4D8, PS2CAP_BLK_SZ - 0x4D8));
	ne_direct_build(blk, now, buf);
	ok("Prism's block is the XMB's, byte for byte (the per-launch fields back to 0, the clock now)",
		!memcmp(buf, xmb, PS2CAP_BLK_SZ));
	ok("byte 12 is 0, so Cobra converts it", buf[12] == 0);
	for (i = PS2CAP_BLK_SZ; i < NE_BOOTPARAM_SZ && !buf[i]; i++)
		;
	ok("the buffer after the block is zero (Cobra rebuilds it)", i == NE_BOOTPARAM_SZ);

	/* 3. Prism's start through the same hook gives the same file and the same netemu arguments */
	cobra_0x8204(buf, NE_DIRECT_ARGS, file2, net2);
	ok("stand-in: Prism's block is converted", conv_ran);
	ok("the same ps2bootparam.dat as the XMB's start", !memcmp(file2, file, NE_BOOTPARAM_SZ));
	ok("the same 0x40 netemu arguments", !memcmp(net2, net, 0x40));

	/* 4. a block sent as kept (no reset): Cobra would not convert it; the check above is what keeps this out */
	memcpy(buf, file, NE_BOOTPARAM_SZ);
	cobra_0x8204(buf, NE_DIRECT_ARGS, file2, net2);
	ok("(the stand-in tells: the kept file sent as is is NOT converted)", !conv_ran);

	/* 4b. 12-03, test3 on the slim: the file as a RUN leaves it (netemu rewrites sectors 0 and 2) is refused, the same
	 * verdict the console logged ("not Cobra's netemu conversion"); the module's copy, taken at netemu's init, is the
	 * file as Cobra wrote it and gives the same round trip as above. An all-zero copy (Prism's, nothing copied yet) is
	 * "no block" (0), not "not Cobra's" (-1) */
	{
		static unsigned char after[NE_BOOTPARAM_SZ], copy[NE_BOOTPARAM_SZ];

		memcpy(copy, file, sizeof copy);	/* the module's copy at init = Cobra's file */
		memcpy(after, file, sizeof after);
		netemu_run(after);
		ok("the file after a run: refused as on the slim (-1)", ne_direct_block(after, NE_BOOTPARAM_SZ, blk) == -1);
		ok("the module's copy from that start: taken (1)", ne_direct_block(copy, NE_BOOTPARAM_SZ, blk) == 1);
		ne_direct_build(blk, now, buf);
		cobra_0x8204(buf, NE_DIRECT_ARGS, file2, net2);
		ok("from the copy: the same ps2bootparam.dat and netemu arguments as the XMB's start",
			conv_ran && !memcmp(file2, file, NE_BOOTPARAM_SZ) && !memcmp(net2, net, 0x40));
		memset(copy, 0, sizeof copy);
		ok("Prism's zeros (nothing copied yet): 0, not -1", ne_direct_block(copy, NE_BOOTPARAM_SZ, blk) == 0);
	}

	/* 5. refusals */
	ok("no file: 0", ne_direct_block(NULL, 0, blk) == 0);
	ok("a file of another size: 0", ne_direct_block(file, NE_BOOTPARAM_SZ - 1, blk) == 0);
	memcpy(bad, file, sizeof bad);
	bad[0x0B] = 0;
	ok("not Cobra's conversion (+0x0B not 3): -1", ne_direct_block(bad, NE_BOOTPARAM_SZ, blk) == -1);
	memcpy(bad, file, sizeof bad);
	bad[0x0C] = 'X';
	ok("not Cobra's conversion (no --COBRA--): -1", ne_direct_block(bad, NE_BOOTPARAM_SZ, blk) == -1);
	memcpy(bad, file, sizeof bad);
	bad[0x4D7] = 0;
	ok("not Cobra's conversion (+0x4D7 not 6): -1", ne_direct_block(bad, NE_BOOTPARAM_SZ, blk) == -1);
	ok("the call: op 0x8204, 0x40 bytes of arguments (Cobra's ps2tonet patch)", NE_DIRECT_OP == 0x8204 && NE_DIRECT_ARGS == 0x40);

	printf("ne_direct: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
