/* See ne_direct.h: the part with no console calls (host/ne_direct_test.c) */
#include <string.h>
#include "ne_direct.h"
#include "ps2cap_core.h"

int ne_direct_block(const u8 *file, u64 fn, u8 *blk)
{
	u64 i;

	if (!file || fn != NE_BOOTPARAM_SZ)
		return 0;
	for (i = 0; i < PS2CAP_BLK_SZ && !file[i]; i++)
		;
	if (i == PS2CAP_BLK_SZ)
		return 0;	/* Prism's zeros: the module has not copied a start into it yet */
	if (file[0x0B] != 3 || memcmp(file + 0x0C, "--COBRA--", 10) || file[0x4D0] != 8 || file[0x4D7] != 6)
		return -1;
	memcpy(blk, file, PS2CAP_BLK_SZ);
	return 1;
}

void ne_direct_build(u8 *blk, u64 now_s, u8 *buf)
{
	ps2cap_reset(blk, now_s);
	memcpy(buf, blk, PS2CAP_BLK_SZ);
	memset(buf + PS2CAP_BLK_SZ, 0, NE_BOOTPARAM_SZ - PS2CAP_BLK_SZ);
}
