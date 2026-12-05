/* Prism on non-BC consoles (lr/netemu/PRISM_SLIM_DESIGN.md section 2): putting the NE netemu (lr/netemu, ne18) into
 * flash, taking it out again, and repairing an interrupted swap when Prism starts.
 *
 * /dev_flash/ps2emu (read-only) and /dev_blind/ps2emu (writable while webMAN's /dev_blind?1 holds it) are ONE
 * partition. Every read that decides something goes through /dev_flash: it is what netemu is loaded from. The swap
 * (lr/netemu/tools/ne_bench.py write_flash, proven on the E01 and the slim): the new file under a NEW name, read back;
 * the flash file renamed aside; the new one renamed into place, read back; the old one deleted. The flash path is
 * without a netemu only between the two renames, and a leftover name tells the next start what happened.
 * netemu is not needed to boot: a bad file breaks PS2 ISO starts only; the XMB always comes up.
 *
 * Plain C over an ops table (no console calls): host/ne_install_test.c runs it against an in-memory flash that fails
 * at every step in turn. src/ne_install_ps3.c binds the ops to sysFs and webMAN. */
#ifndef PRISM_APP_NE_INSTALL_H
#define PRISM_APP_NE_INSTALL_H

#define NE_FLASH	"/dev_flash/ps2emu/ps2_netemu.self"
#define NE_FLASH_OLD	"/dev_flash/ps2emu/ne_old.self"
#define NE_FLASH_NEW	"/dev_flash/ps2emu/ne_new.self"
#define NE_BLIND	"/dev_blind/ps2emu/ps2_netemu.self"
#define NE_BLIND_OLD	"/dev_blind/ps2emu/ne_old.self"
#define NE_BLIND_NEW	"/dev_blind/ps2emu/ne_new.self"
#define NE_BACKUP_DIR	"/dev_hdd0/prism_backup"
#define NE_BACKUP	NE_BACKUP_DIR "/ps2_netemu.self"	/* the console's own stock file, kept for Remove */
#define NE_INSTALL_LOG	"/dev_hdd0/tmp/prism_ne_install.log"
/* the NE bench's stage-marker file (lr/netemu tools/ne_bench.py stage): while it exists, the module's loader sleeps
 * 1.2 s at each of its stages (ldr.c mark), ~10.8 s inside netemu's first disc open, past netemu's 10 s disc window:
 * the game quits to the XMB with 80028F17 (the slim, 12-03: a marker left from the 12-02 bench run). Prism deletes it
 * at Install and at every netemu start. */
#define NE_BENCH_MARK	"/dev_hdd0/tmp/prism_ne.mark"

/* what a netemu file is, by its sha256. NE_OLDER (a session's review, 12-03): an earlier NE build (pins->older).
 * Install replaces it ("Update"); Prism starts nothing on it, since its module may not read this Prism's cfg (ne17
 * reads mode=net as off). */
enum { NE_MISSING = -2, NE_UNKNOWN = -1, NE_STOCK = 0, NE_INSTALLED = 1, NE_OLDER = 2 };

typedef struct
{
	const char *stock;		/* sha256 hex of the stock file Prism was built for (Evilnat 4.93: 1d65a09c sha1) */
	const char *current;		/* sha256 hex of the NE file this Prism carries (setup/ps2_netemu_ne.self) */
	const char *const *older;	/* NULL-ended: earlier NE builds (NE_OLDER): Install replaces them (never shipped: bench) */
} ne_pins_t;

typedef struct
{
	const ne_pins_t *pins;
	/* 0 = ok. read: the whole file into *data (malloc'd, the caller frees), its size in *n */
	int (*read)(const char *path, unsigned char **data, unsigned long long *n);
	int (*write)(const char *path, const unsigned char *data, unsigned long long n);	/* create or truncate */
	int (*rename)(const char *from, const char *to);
	int (*unlink)(const char *path);
	int (*exists)(const char *path);	/* 1 = there */
	int (*mkdir)(const char *path);		/* 0 = made or already there */
	int (*blind)(int on);			/* webMAN /dev_blind?1 / ?0; 0 = done */
	void (*log)(const char *line);		/* one line, no '\n' needed */
} ne_ops_t;

/* NE_STOCK / NE_INSTALLED (this Prism's) / NE_OLDER / NE_UNKNOWN for a file's sha256 hex */
int ne_kind(const ne_pins_t *p, const char *sha_hex);

/* what is in flash now (read through /dev_flash) */
int ne_state(const ne_ops_t *o);

/* Install self (n bytes; must be pins->current). 1 = installed now, 0 = it already was, < 0 = refused or failed with
 * the flash file left as it was (msg says why). From stock, the stock file is first kept in NE_BACKUP. */
int ne_install(const ne_ops_t *o, const unsigned char *self, unsigned long long n, char *msg, int mn);

/* Put the stock file back from NE_BACKUP. 1 = done, 0 = it already was stock, < 0 = refused or failed (as above). */
int ne_remove(const ne_ops_t *o, char *msg, int mn);

/* At Prism's start: a swap left half done (ne_old / ne_new in ps2emu, or the flash file missing) is finished or undone.
 * 0 = nothing to do, 1 = repaired (msg says how), < 0 = could not (msg says why). Touches /dev_blind only to repair. */
int ne_recover(const ne_ops_t *o, char *msg, int mn);

#endif
