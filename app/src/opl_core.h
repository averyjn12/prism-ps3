/* 0.86: OPL for Prism from Prism's PS2 list (0.87: the OPL owner's G12 ship set, lr/opl/HANDOFF_G12_TO_54.md):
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
#include "discid.h"

#define OPL_NONE	0	/* netemu (no PS2 hardware) or a model Prism could not read: no OPL */
#define OPL_GX		1	/* ps2_gxemu: CECHC / CECHE (check.c model family 2) */
#define OPL_HW		2	/* ps2_emu, "hwemu": CECHA / CECHB (model family 1); OPL ran on the A01 tester's (0.86.1) */

#define OPL_TRIG_SZ	512
/* the carrier: in the package (build_app.sh pins it by this sha256), and the ONLY place it was ever run from */
#define OPL_ISO_SRC	"/dev_hdd0/game/PRSM00001/USRDIR/setup/opl.iso"
#define OPL_ISO		"/dev_hdd0/PS2ISO/Prism OPL.iso"
#define OPL_ISO_NAME	"Prism OPL.iso"
/* 0.87: the G12 carrier (PRISM_OPL_G12.iso d7ed8bb5 sha1; Mode 6 default for Prism-card games), shipped as Prism OPL.iso:
 * d00465287d898c2c34dcc00723ec2e13641cc602557a588625e62b6fb1a923de, 3899392 bytes.
 * 0.90: PADEMU (EXPERIMENTAL) carrier, lr/opl/carrier/out/release_090 (SHIPSET_090.md); the helpers unchanged = 0.87 pins */
#define OPL_ISO_SHA	"c9e3bcd36e46f5aa94bc177affcf38a0cf0576ad71d892f097b27c6c390c9dfe"
#define OPL_ISO_SIZE	3932160ULL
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
/* 0.87 (G12, Bananafuzzbuddy 12-01): after the scan, ONE entry "OPL" appended while n < max, when lun (0..2) is the first card read
 * that holds a game OPL lists (opl_file_listed over lr_fs_list_opl); none for lun < 0 or OPL_NONE. The helper serves every
 * ready card, so lun is only the trigger's lun=. Returns the new count. size = the carrier's (shown as the entry's size). */
int opl_add_entry(game_t *list, int n, int max, int emu, u64 size, int lun);

/* 0.87: OPL for Prism's own listing rule, read from the fork (opl_core.c has the sources and line of reasoning) */
#define OPL_NAME_MAX	160	/* supportbase.h ISO_GAME_NAME_MAX */
#define OPL_CNF_MAX	1024	/* ps2cnf.c CNF_LEN_MAX: OPL reads at most 1023 bytes of SYSTEM.CNF */
#define OPL_CNF_PATH	64	/* ps2cnf.h CNF_PATH_LEN_MAX */
#define OPL_FMT_OLD	1	/* "SLUS_209.46.Name.iso": listed without opening the file */
#define OPL_FMT_PLAIN	2	/* any other name: listed when the image's SYSTEM.CNF gives a BOOT2 start name */
/* a file name (no folder): 0 = OPL skips it, OPL_FMT_OLD or OPL_FMT_PLAIN */
int opl_name_format(const char *name);
/* 1 = SYSTEM.CNF (cnf, n bytes) gives a BOOT2 start name OPL takes (ps2cnfGetBootFile + GetStartupExecName) */
int opl_cnf_boot2(const char *cnf, int n);
/* the raw-CD header in an image's first 16 bytes: 16 (mode 1) or 24 (mode 2), the user data's offset in a 2352-byte
 * sector; 0 = none (2048-byte sectors) */
int opl_raw_hdr(const unsigned char s[16]);
/* 1 = OPL lists this whole file (name without folder; its bytes through rd/ctx from byte 0). A "ZISO" image counts on its
 * magic alone: the app cannot inflate it to read SYSTEM.CNF (the one gap) */
int opl_file_listed(const char *name, void *ctx, disc_rd rd);
#endif
