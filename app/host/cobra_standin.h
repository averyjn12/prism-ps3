/* Prism on non-BC consoles: stand-ins for what Cobra and netemu do to the start file (ne_direct.h), shared by
 * ne_direct_test.c (the pure core) and ne_direct_fs_test.c (ne_direct.c on a fake disk).
 *
 * cobra_0x8204(): Cobra 8.5 stage2 storage_ext.c shutdown_copy_params_patched (the 0x8204 branch, a mounted PS2 image)
 * and build_netemu_params, copied (2757-2811, 2822-2856; Mamba's are the same): lv2 copies `args` bytes into the
 * kernel; when kernel byte 12 is 0 Cobra converts the CALLER's buffer in place and saves it as ps2bootparam.dat.
 *
 * netemu_run(): what a run leaves in that file. OBSERVED, not traced (the slim, 12-03, after MGS): sectors 0 and 2 no
 * longer hold what Cobra wrote (the Cobra mark and every setting in sector 0 gone, video colour space 0, which netemu's
 * own check refuses), sector 1 intact; netemu's code writes the file at 0x11b9bc (8 bytes at 0, one byte each at 0x4CC,
 * 0x4CD, 0x4E0). The model: those two sectors zeroed, then those writes. Same size. */
#ifndef PRISM_HOST_COBRA_STANDIN_H
#define PRISM_HOST_COBRA_STANDIN_H
#include <string.h>
#include "ne_direct.h"

static int conv_ran;

static void build_netemu_params(unsigned char *ps2_soft, unsigned char *ps2_net)
{
	memset(ps2_net, 0, 0x40);
	memcpy(ps2_net, ps2_soft, 8);
	ps2_net[8] = 3;
	strcpy((char *)ps2_net + 9, "--COBRA--");
	memcpy(ps2_net + 0x2A, ps2_soft + 0x118, 6);

	unsigned long long static_one = 0x054c026840000000ULL;
	unsigned long long static_two = 0x3600043504082225ULL;

	ps2_soft[11] = 3;
	ps2_soft[0x4d0] = 8;
	ps2_soft[0x4d7] = 6;
	strcpy((char *)ps2_soft + 12, "--COBRA--");
	memset(ps2_soft + 0x4f0, 0, 0x2204);
	int controller_count = 0;
	unsigned long long controller, offset;

	for (unsigned i = 0; i < 11; i++)
	{
		memcpy(&controller, ps2_soft + 0x98 + (8 * i), 8);
		if (controller)
		{
			offset = (0x218 * i);
			memcpy(ps2_soft + offset + 0x4f4, &controller, 8);
			memcpy(ps2_soft + offset + 0x4f4 + 0x8, &static_one, 8);
			ps2_soft[offset + 0x515] = 9;
			memcpy(ps2_soft + offset + 0x516, &static_two, 8);
			controller_count++;
		}
	}
	ps2_soft[0x4f3] = (unsigned char)controller_count;
	conv_ran = 1;
}

/* sys_sm_shutdown(0x8204, user, args) with a PS2 image mounted: kernel copy, then the conversion when byte 12 is 0.
 * file = what Cobra saves as ps2bootparam.dat (only when it converts); net = the kernel arguments netemu gets */
static void cobra_0x8204(unsigned char *user, unsigned args, unsigned char *file, unsigned char *net)
{
	unsigned char argp[0x600];

	memset(argp, 0, sizeof argp);
	memcpy(argp, user, args);
	conv_ran = 0;
	if (argp[12] == 0)
	{
		build_netemu_params(user, argp);
		memcpy(file, user, NE_BOOTPARAM_SZ);
	}
	memcpy(net, argp, 0x40);
}

static void netemu_run(unsigned char *file)
{
	memset(file, 0, 0x200);
	memset(file + 0x400, 0, 0x200);
	file[3] = 0x5A;
	file[0x4CC] = 1;
	file[0x4E0] = 1;
}
#endif
