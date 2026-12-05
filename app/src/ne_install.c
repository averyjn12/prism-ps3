/* Prism on non-BC consoles: the NE netemu into flash and out again, and the repair of a swap left half done
 * (ne_install.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "ne_install.h"
#include "sha256.h"

static void logf_(const ne_ops_t *o, const char *fmt, ...)
{
	char t[320];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(t, sizeof t, fmt, ap);
	va_end(ap);
	if (o->log)
		o->log(t);
}

/* the message for the player, logged too */
static void say(const ne_ops_t *o, char *msg, int mn, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(msg, (size_t)mn, fmt, ap);
	va_end(ap);
	logf_(o, "say: %s", msg);
}

static void hex_of(const unsigned char *d, unsigned long long n, char hex[65])
{
	sha256_t s;
	unsigned char h[32];

	sha256_init(&s);
	sha256_add(&s, d, n);
	sha256_end(&s, h);
	sha256_hex(h, hex);
}

int ne_kind(const ne_pins_t *p, const char *hex)
{
	int i;

	if (p->stock && !strcmp(hex, p->stock))
		return NE_STOCK;
	if (p->current && !strcmp(hex, p->current))
		return NE_INSTALLED;
	for (i = 0; p->older && p->older[i]; i++)
		if (!strcmp(hex, p->older[i]))
			return NE_OLDER;
	return NE_UNKNOWN;
}

/* the kind of the file at path; its bytes in *keep (the caller frees) when keep is given */
static int kind_of(const ne_ops_t *o, const char *path, unsigned char **keep, unsigned long long *kn)
{
	unsigned char *d = NULL;
	unsigned long long n = 0;
	char h[65];
	int k;

	if (keep)
		*keep = NULL;
	if (!o->exists(path) || o->read(path, &d, &n))
		return NE_MISSING;
	hex_of(d, n, h);
	k = ne_kind(o->pins, h);
	logf_(o, "%s: %llu bytes, sha256 %.16s, %s", path, n, h,
		k == NE_STOCK ? "stock" : k == NE_INSTALLED ? "NE (this Prism's)" : k == NE_OLDER ? "NE (older)" : "unknown");
	if (keep)
	{
		*keep = d;
		*kn = n;
	}
	else
		free(d);
	return k;
}

int ne_state(const ne_ops_t *o)
{
	return kind_of(o, NE_FLASH, NULL, NULL);
}

/* 1 = the file at path holds exactly want */
static int same(const ne_ops_t *o, const char *path, const unsigned char *want, unsigned long long n)
{
	unsigned char *d = NULL;
	unsigned long long m = 0;
	int r;

	if (!o->exists(path) || o->read(path, &d, &m))
		return 0;
	r = m == n && !memcmp(d, want, (size_t)n);
	free(d);
	return r;
}

/* /dev_blind is open. data into place as the flash file: 0 = done; < 0 = not done, and the old file is back in place
 * unless the message says a restart must repair it (then a leftover name tells ne_recover what to do) */
static int swap(const ne_ops_t *o, const unsigned char *data, unsigned long long n, char *msg, int mn)
{
	if (o->exists(NE_BLIND_OLD))
	{
		say(o, msg, mn, "A file from an earlier swap is still in flash (ne_old.self): open Prism again, it repairs that first");
		return -10;
	}
	if (o->exists(NE_BLIND_NEW) && o->unlink(NE_BLIND_NEW))
	{
		say(o, msg, mn, "Could not delete an unfinished copy in flash (ne_new.self): nothing changed");
		return -11;
	}
	if (o->write(NE_BLIND_NEW, data, n) || !same(o, NE_BLIND_NEW, data, n))
	{
		o->unlink(NE_BLIND_NEW);
		say(o, msg, mn, "The copy written to flash did not read back right: nothing changed");
		return -12;
	}
	if (o->rename(NE_BLIND, NE_BLIND_OLD))
	{
		o->unlink(NE_BLIND_NEW);
		say(o, msg, mn, "Could not move the netemu file aside: nothing changed");
		return -13;
	}
	if (o->rename(NE_BLIND_NEW, NE_BLIND))
	{
		if (o->rename(NE_BLIND_OLD, NE_BLIND))
		{
			say(o, msg, mn, "Could not put the new file in place, nor the old one back: open Prism again, it repairs this");
			return -15;
		}
		o->unlink(NE_BLIND_NEW);
		say(o, msg, mn, "Could not put the new file in place: the old one is back, nothing changed");
		return -14;
	}
	if (!same(o, NE_BLIND, data, n))
	{
		if (o->unlink(NE_BLIND) || o->rename(NE_BLIND_OLD, NE_BLIND))
		{
			say(o, msg, mn, "The new file did not read back right, and the old one could not go back yet: open Prism again, it repairs this");
			return -17;
		}
		say(o, msg, mn, "The new file did not read back right: the old one is back, nothing changed");
		return -16;
	}
	if (o->unlink(NE_BLIND_OLD))
		logf_(o, "could not delete ne_old.self now (the next start of Prism does)");
	return 0;
}

/* swap with /dev_blind opened and closed around it, then read back through /dev_flash (what netemu is loaded from) */
static int swap_in(const ne_ops_t *o, const unsigned char *data, unsigned long long n, char *msg, int mn)
{
	int r;

	if (o->blind(1))
	{
		say(o, msg, mn, "webMAN did not open the flash for writing (/dev_blind): nothing changed");
		return -5;
	}
	r = swap(o, data, n, msg, mn);
	if (o->blind(0))
		logf_(o, "webMAN did not close /dev_blind (it closes at the next restart)");
	if (r)
		return r;
	if (!same(o, NE_FLASH, data, n))
	{
		say(o, msg, mn, "Written, but the console reads a different file: open Prism again, it repairs this");
		return -6;
	}
	return 0;
}

int ne_install(const ne_ops_t *o, const unsigned char *self, unsigned long long n, char *msg, int mn)
{
	char hex[65];
	unsigned char *flash = NULL;
	unsigned long long fn = 0;
	int k, r;

	msg[0] = 0;
	logf_(o, "install: start");
	hex_of(self, n, hex);
	if (!o->pins->current || strcmp(hex, o->pins->current))
	{
		say(o, msg, mn, "This Prism's netemu file is damaged: reinstall the Prism .pkg");
		return -1;
	}
	k = kind_of(o, NE_FLASH, &flash, &fn);
	if (k == NE_MISSING)
	{
		say(o, msg, mn, "The netemu file is missing from flash: open Prism again (it repairs an unfinished swap), or reinstall the CFW");
		return -2;
	}
	if (k == NE_UNKNOWN)
	{
		free(flash);
		say(o, msg, mn, "This console's netemu is not the one Prism was built for (Evilnat 4.93): not supported, nothing changed");
		return -3;
	}
	if (k == NE_INSTALLED && fn == n && !memcmp(flash, self, (size_t)n))
	{
		free(flash);
		say(o, msg, mn, "PS2 netemu is already installed");
		return 0;
	}
	if (k == NE_STOCK && kind_of(o, NE_BACKUP, NULL, NULL) != NE_STOCK)
	{
		if (o->mkdir(NE_BACKUP_DIR) || o->write(NE_BACKUP, flash, fn) || !same(o, NE_BACKUP, flash, fn))
		{
			o->unlink(NE_BACKUP);
			free(flash);
			say(o, msg, mn, "Could not keep a copy of the original netemu on the hard disk: nothing changed");
			return -4;
		}
		logf_(o, "the original kept in %s", NE_BACKUP);
	}
	free(flash);
	r = swap_in(o, self, n, msg, mn);
	if (r)
		return r;
	say(o, msg, mn, "PS2 netemu installed. Remove (the same row) puts the original back");
	return 1;
}

int ne_remove(const ne_ops_t *o, char *msg, int mn)
{
	unsigned char *bk = NULL;
	unsigned long long bn = 0;
	int k, r;

	msg[0] = 0;
	logf_(o, "remove: start");
	k = kind_of(o, NE_FLASH, NULL, NULL);
	if (k == NE_STOCK)
	{
		say(o, msg, mn, "netemu is already the original");
		return 0;
	}
	if (k == NE_MISSING)
	{
		say(o, msg, mn, "The netemu file is missing from flash: open Prism again, it repairs that");
		return -2;
	}
	if (k == NE_UNKNOWN)
	{
		say(o, msg, mn, "This netemu is not one Prism put there: left as it is");
		return -3;
	}
	if (kind_of(o, NE_BACKUP, &bk, &bn) != NE_STOCK)
	{
		free(bk);
		say(o, msg, mn, "The copy of the original on the hard disk is missing or damaged: reinstall the CFW to get it back");
		return -4;
	}
	r = swap_in(o, bk, bn, msg, mn);
	free(bk);
	if (r)
		return r;
	say(o, msg, mn, "The original netemu is back");
	return 1;
}

int ne_recover(const ne_ops_t *o, char *msg, int mn)
{
	int old = o->exists(NE_FLASH_OLD), nw = o->exists(NE_FLASH_NEW), k, ko, kn, bad = 0;
	const char *src = NULL;
	unsigned char *bk = NULL;
	unsigned long long bn = 0;

	msg[0] = 0;
	k = kind_of(o, NE_FLASH, NULL, NULL);
	if (!old && !nw && k != NE_MISSING)
		return 0;	/* nothing left half done (an unknown file with no leftovers is not ours: left alone) */
	logf_(o, "recover: flash %d, ne_old %d, ne_new %d", k, old, nw);
	if (o->blind(1))
	{
		say(o, msg, mn, "An unfinished netemu swap needs /dev_blind, and webMAN did not open it");
		return -1;
	}
	if (k == NE_STOCK || k == NE_INSTALLED || k == NE_OLDER)
	{
		/* the flash file is a good one: the leftovers are spare copies */
		if ((old && o->unlink(NE_BLIND_OLD)) || (nw && o->unlink(NE_BLIND_NEW)))
			bad = 1;
		else
			say(o, msg, mn, "Cleaned up after an unfinished netemu swap: netemu is the %s", k == NE_STOCK ? "original" : "PS2 netemu");
	}
	else
	{
		/* the flash file is missing or not a good one: the file that was there before, else the checked incoming
		 * copy, else the original from the hard disk */
		ko = old ? kind_of(o, NE_FLASH_OLD, NULL, NULL) : NE_MISSING;
		kn = nw ? kind_of(o, NE_FLASH_NEW, NULL, NULL) : NE_MISSING;
		if (ko >= 0)
			src = NE_BLIND_OLD;
		else if (kn >= 0)
			src = NE_BLIND_NEW;
		if (k != NE_MISSING && (src || kind_of(o, NE_BACKUP, NULL, NULL) == NE_STOCK) && o->unlink(NE_BLIND))
			bad = 1;
		else if (src)
		{
			if (o->rename(src, NE_BLIND))
				bad = 1;
			else if ((ko >= 0 ? nw : old) && o->unlink(ko >= 0 ? NE_BLIND_NEW : NE_BLIND_OLD))	/* ko >= 0: src is ne_old */
				logf_(o, "could not delete the other leftover (the next start does)");
		}
		else if (kind_of(o, NE_BACKUP, &bk, &bn) == NE_STOCK)
		{
			if ((nw && o->unlink(NE_BLIND_NEW)) || o->write(NE_BLIND_NEW, bk, bn) || !same(o, NE_BLIND_NEW, bk, bn)
			    || o->rename(NE_BLIND_NEW, NE_BLIND))
				bad = 1;
			else if (old && o->unlink(NE_BLIND_OLD))
				logf_(o, "could not delete ne_old.self (the next start does)");
		}
		else
		{
			free(bk);
			o->blind(0);
			say(o, msg, mn, "netemu in flash is %s and no good copy is left: reinstall the CFW", k == NE_MISSING ? "missing" : "damaged");
			return -3;
		}
		free(bk);
	}
	if (o->blind(0))
		logf_(o, "webMAN did not close /dev_blind (it closes at the next restart)");
	k = kind_of(o, NE_FLASH, NULL, NULL);
	if (bad || (k != NE_STOCK && k != NE_INSTALLED && k != NE_OLDER))
	{
		say(o, msg, mn, "An unfinished netemu swap could not be repaired yet (prism_ne_install.log): open Prism again");
		return -2;
	}
	if (!msg[0])
		say(o, msg, mn, "Repaired an unfinished netemu swap: netemu is the %s", k == NE_STOCK ? "original" : "PS2 netemu");
	return 1;
}
