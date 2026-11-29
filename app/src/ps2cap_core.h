/* 0.86: the PS2 start block from this console's own XMB (lr/app/PS2_CAPTURE_SPEC.md), the part with no console calls
 * (host/ps2cap_test.py builds it on the PC).
 *
 * The file /dev_hdd0/tmp/prism_block.bin (PS2CAP_FILE_SZ bytes, made by Prism, written in place by the PS2 helper):
 *   +0x000  'P' while a Prism start is under way (Prism writes it just before syscall 379; the helper clears it and
 *           captures nothing that start)
 *   +0x001  kind: 0 none, 1 = ps2_gxemu's raw block (0x4F0 bytes at +0x010), 2 = ps2_emu's struct 0x500d68 (0x970
 *           bytes at +0x010), from which the block is rebuilt (ps2cap_hw_map)
 *   +0x010  the payload
 * The file holds this console's Wi-Fi key, PPPoE password and pad pairing records: nothing here returns, logs or
 * copies a value from it. Failed checks are reported by NAME only. */
#ifndef PRISM_APP_PS2CAP_CORE_H
#define PRISM_APP_PS2CAP_CORE_H
#include <ppu-types.h>

#define PS2CAP_FILE_SZ	0x1000
#define PS2CAP_PAY	0x010
#define PS2CAP_BLK_SZ	0x4F0
#define PS2CAP_HW_SZ	0x970
#define PS2CAP_ROWS	((PS2CAP_BLK_SZ + 15) / 16)	/* 79 rows of 16 bytes: the echo check's offsets */
#define PS2CAP_KIND_GX	1
#define PS2CAP_KIND_HW	2

/* One field of ps2_emu's unpack (block offset -> struct offset). slot 0 = copied as bytes (memcpy); else the width of
 * the store that put it in the struct (1 stb, 4 stw, 8 std): a field narrower than its slot sits at the slot's LOW
 * (big-endian) end, i.e. at st + slot - len. */
typedef struct
{
	u16 blk, len, st, slot;
} ps2cap_map_t;

extern const ps2cap_map_t ps2cap_hw_map[];
extern const int ps2cap_hw_map_n;

/* blk (PS2CAP_BLK_SZ) from the struct st (PS2CAP_HW_SZ): every carried field, 0 in the bytes ps2_emu drops */
void ps2cap_hw_rebuild(const u8 *st, u8 *blk);

/* the block in a whole file image (PS2CAP_FILE_SZ bytes): 1 or 2 = its kind, blk filled; 0 = no capture (kind 0);
 * -1 = a kind Prism does not know. Kind 2 also needs ps2_emu's own "block received" guard in the struct (the helper's
 * condition, PS2_CAPTURE_SPEC.md): -2 when it does not hold. */
int ps2cap_block(const u8 *file, u8 *blk);

/* the console's live settings the block is checked against (ps2cap_sys.c reads them; a test supplies its own) */
typedef struct
{
	int lang_ok, lang;		/* sysUtil SYSUTIL_SYSTEMPARAM_ID_LANG */
	int tz_ok, tz;			/* syscall 144, minutes */
	int net_ok, net_dev, net_ip;	/* netCtl NET_CTL_INFO_DEVICE / IP_CONFIG; net_ok 0 = netCtl has no network part */
} ps2cap_live_t;

/* 1 = /dev_hdd0/savedata/vmc/<name> is a file */
typedef int (*ps2cap_vmc_fn)(const char *name);

/* The checks (spec "Validate"). Returns how many failed; their NAMES go into failed (comma-separated, no values). */
int ps2cap_check(const u8 *blk, const ps2cap_live_t *lv, ps2cap_vmc_fn vmc, char *failed, int n);

/* The per-launch fields to what the XMB sends for a disc or image start, and the clock to now (seconds, big-endian):
 * +0x00..+0x07 clock, +0x0B boot type, +0x0C..+0x2B title ID, +0x2C virtual HDD, +0x4D0..+0x4D7 (research 9.4) */
void ps2cap_reset(u8 *blk, u64 now_s);

/* SHA-256 of each 16-byte row of a block (the last row is the 16 bytes it has) */
void ps2cap_rows(const u8 *blk, u8 rows[PS2CAP_ROWS][32]);
#endif
