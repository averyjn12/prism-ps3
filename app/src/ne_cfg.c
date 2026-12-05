/* Prism on non-BC consoles: the NE module's cfg for one PS2 start (ne_cfg.h). */
#include <stdio.h>
#include <string.h>
#include "ne_cfg.h"

/* a value the module reads back as written: not empty, no line break (it would start a new key), short enough */
static int value_ok(const char *s, int max)
{
	if (!s || !s[0])
		return -3;
	if (strpbrk(s, "\r\n"))
		return -3;
	return (int)strlen(s) <= max ? 0 : -2;
}

/* SYSTEM.CNF serials are letters, digits, '_', '.', '-' ("SLUS_212.43", "SCES-50000") */
static int serial_ok(const char *s)
{
	if ((int)strlen(s) > NE_ID_MAX)
		return 0;
	for (; *s; s++)
		if (!((*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_' || *s == '.' || *s == '-'))
			return 0;
	return 1;
}

int ne_cfg_text(char *out, int n, const ne_launch_t *l)
{
	int r, k;
	/* a serial the module could not take is LEFT OUT, not refused: the game plays, only its patch section is not
	 * picked by id= (a USB game's own SYSTEM.CNF still picks it in the module) */
	const char *id = l && l->serial && l->serial[0] && serial_ok(l->serial) ? l->serial : NULL;

	if (!out || n <= 0 || !l)
		return -3;
	out[0] = 0;
	if ((r = value_ok(l->mounted, NE_PATH_MAX)) != 0)
		return r;
	if (l->usb && (r = value_ok(l->dev_path, NE_PATH_MAX)) != 0)
		return r;
	if (l->usb && l->dev_path[0] != '/')
		return -3;
	if (!l->usb && !l->online)
		return 0;	/* an HDD game, online off: netemu as stock, no cfg */
	/* test=0 (12-03, the slim): the module's USB speed test is ON unless the cfg turns it off (lr/netemu mod_main.c cfg:
	 * test_mb 16, six 16 MB reads in setup). The bench's cfg always said test=0; Prism's did not, and the first 16 MB
	 * took 21 s on the slim: netemu's disc window (~26.9 s) ran out and every start quit with 80028F17 */
	if (l->usb)
		k = snprintf(out, (size_t)n, "mode=iso\niso=%s\ncarrier=%s\nwait=%d\ntest=0\n%s%s%s%s", l->dev_path, l->mounted, NE_WAIT_MS,
			id ? "id=" : "", id ? id : "", id ? "\n" : "", l->online ? "smap=1\ndma=1\n" : "");
	else
		k = snprintf(out, (size_t)n, "mode=net\ncarrier=%s\n%s%s%s%s", l->mounted,
			id ? "id=" : "", id ? id : "", id ? "\n" : "", "smap=1\ndma=1\n");
	if (k < 0 || k >= n || k > NE_CFG_MAX)
	{
		out[0] = 0;
		return -1;
	}
	return k;
}
