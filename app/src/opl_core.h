/* 0.86: OPL for Prism from Prism's PS2 list (lr/opl/carrier/out/release_086/SHIPSET_086.md, the OPL owner's ship set):
 * the part with no console calls (host/opl_test.py builds it on the PC). opl.c is the console side.
 *
 * What an OPL start is (SHIPSET section 3), in this order: the helper's sha256 checked; the one-shot trigger
 * "PRISMLR1\nmode=opl\nlun=N\n" (512 bytes, '\n'-padded) in the helper's trigger file; the emulator's stage2 path-mapped
 * (Cobra, through webMAN) to the OPL helper; "Prism OPL.iso" mounted as a PS2 disc from /dev_hdd0/PS2ISO; this
 * console's own start block sent WITHOUT the 'P' (ps2cap_send_opl). On the PS3's own reader LUN 0 is the Memory Stick
 * slot, 1 the SD slot, 2 CompactFlash (cardcheck.h: LUN = slot). */
#ifndef PRISM_APP_OPL_CORE_H
#define PRISM_APP_OPL_CORE_H
#include <ppu-types.h>
#include "games.h"

#define OPL_NONE	0	/* netemu (no PS2 hardware) or a model Prism could not read: no OPL */
#define OPL_GX		1	/* ps2_gxemu: CECHC / CECHE (check.c model family 2) */
#define OPL_HW		2	/* ps2_emu, "hwemu": CECHA / CECHB (model family 1); OPL never run on one (SHIPSET section 4) */

#define OPL_TRIG_SZ	512
/* the carrier: in the package (build_app.sh pins it by this sha256), and the ONLY place it was ever run from */
#define OPL_ISO_SRC	"/dev_hdd0/game/PRSM00001/USRDIR/setup/opl.iso"
#define OPL_ISO		"/dev_hdd0/PS2ISO/Prism OPL.iso"
#define OPL_ISO_NAME	"Prism OPL.iso"
#define OPL_ISO_SHA	"61cdc7d2bf6b976e0e95b63b0407587d108cf16fbb29c913be0c761ae13439f0"
#define OPL_ISO_SIZE	3899392ULL
/* an OPL entry's path in the lists (games.c, GAMES_LIST, the face's PRISMREQ1): not a file, and never the carrier's
 * own path, which the face would hand to webMAN (a plain PS2 start: OPL with no card) */
#define OPL_PATH_FMT	"opl:lun=%d"

typedef struct
{
	int emu;
	const char *src;	/* in the package (USRDIR/setup) */
	const char *dst;	/* on the hard disk: a name of its own. NOT the 11-28 opl3c helper's name on the E01 */
	const char *flash;	/* the stage2 Cobra copies into the emulator: mapped to dst for one start */
	const char *trigger;	/* the helper's one-shot trigger file */
	const char *sha;	/* sha256 of the tested build (lr/out/lr_opl_3e_*.tested; build_app.sh checks the two agree) */
} opl_helper_t;

/* model family (check.c model_family) and chk.ps2_ok: OPL_GX, OPL_HW or OPL_NONE */
int opl_emu_for(int family, int ps2_ok);
/* the helper for emu, or NULL (OPL_NONE) */
const opl_helper_t *opl_helper(int emu);
/* the trigger for card reader LUN lun (0..2): 0, out filled (OPL_TRIG_SZ bytes); -1 = no such LUN */
int opl_trigger(char out[OPL_TRIG_SZ], int lun);
/* 1 = path names the OPL carrier (any folder, any case): it is left out of every list Prism builds */
int opl_is_carrier(const char *path);
/* an OPL entry's LUN, or -1 when g is not an OPL entry (kind KIND_OPL and a path OPL_PATH_FMT makes) */
int opl_lun_of(const game_t *g);
/* after the scan: one OPL entry per card slot that holds PS2 games (where 1, kind < 4) of list[0..n), appended while
 * n < max; none for OPL_NONE. Returns the new count. size = the carrier's (shown as the entry's size). */
int opl_add_entries(game_t *list, int n, int max, int emu, u64 size);
#endif
