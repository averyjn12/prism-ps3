/* Prism on non-BC consoles (lr/netemu/PRISM_SLIM_DESIGN.md): what a PS2 start tells the NE module that Prism
 * installs in netemu's flash file (lr/netemu, ne18). The module reads /dev_hdd0/tmp/prism_ne.cfg (key=value
 * lines, at most 1024 bytes) when netemu opens the disc, and acts ONLY if the title Cobra mounts contains carrier=.
 * Plain C with no console calls: host/ne_cfg_test.c runs this file on the PC. */
#ifndef PRISM_APP_NE_CFG_H
#define PRISM_APP_NE_CFG_H

#define NE_CFG_FILE	"/dev_hdd0/tmp/prism_ne.cfg"
#define NE_CFG_MAX	1023		/* the module reads 1024 bytes */
#define NE_PATH_MAX	255		/* the module's iso[256] and carrier[256] (ne18) */
#define NE_ID_MAX	15		/* the module's id[16] */
#define NE_CARRIER	"/dev_hdd0/PS2ISO/Prism Launcher.iso"	/* launch.c CARRIER: a USB game is served in its place */
#define NE_WAIT_MS	20000		/* the USB wait: the slim's devices arrived at +8.3 s, the E01's at +14 s (12-02) */

typedef struct
{
	int usb;		/* 1: on a USB drive, served through NE_CARRIER; 0: an HDD ISO, mounted itself */
	const char *dev_path;	/* usb: the image's place on the drive, "/PS2ISO/X.ISO" (usbps2_rel) */
	const char *mounted;	/* the full path Prism mounts: NE_CARRIER (usb) or the ISO (hdd) */
	const char *serial;	/* SYSTEM.CNF's ("SLUS_212.43"), for the patch file's section; "" or NULL = none */
	int online;		/* the PS2 network adapter (smap=1 dma=1) */
} ne_launch_t;

/* The cfg text for one start into out (NUL-terminated). Returns its length; 0 = this start needs NO cfg (an HDD game
 * with online off: stock netemu, so the caller deletes the file); or a refusal, nothing written that could be used:
 *   -1 the text would not fit in n or in NE_CFG_MAX
 *   -2 a path longer than NE_PATH_MAX (the module would drop it)
 *   -3 bad input: a missing path, a usb game without dev_path, a line break in a path
 * A serial the module could not take (not letters, digits, '_' '.' '-', or over 15) is left out, not refused. */
int ne_cfg_text(char *out, int n, const ne_launch_t *l);

#endif
