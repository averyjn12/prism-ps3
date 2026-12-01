/* 0.87 PC tool for the OPL entry's card side: lr_fs.c's lr_fs_list_opl (LR_APP) and opl_core.c's opl_file_listed, run
 * on a card image the way games.c opl_card_holds_game runs them on the console.
 *   oplcat <image> list        lr_fs_list (the games): name<TAB>sectors
 *   oplcat <image> opl         lr_fs_list_opl: name<TAB>bytes<TAB>listed 0|1 (opl_file_listed through the card reader)
 *   oplcat <image> both        list, opl, list again (the second list must be the first: opl leaves nothing behind)
 *   oplcat <image> optcat <k>  entry k of lr_fs_list_opl's catalogue, its bytes to stdout
 * Exit 0, 1 = the card has no folder asked for / an open failed, 2 = usage. Built by host/oplcat_test.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fsport.h"
#include "opl_core.h"

int fsport_attach_file(const char *path);
int lr_fs_list_opl(void);	/* lr_fs.c, LR_APP (0.87) */

static int rd_card(void *ctx, unsigned long long off, unsigned char *buf, unsigned len)
{
	(void)ctx;
	return lr_file_read(off, buf, len);
}

static int list(void)
{
	u8 rec[128];
	int n = lr_fs_list(), k;

	printf("list %d\n", n);
	for (k = 0; k < n; k++)
	{
		lr_fs_cat_rec((u32)k, rec);
		printf("G\t%s\t%u\n", lr_fs_cat_name((u32)k), rec[4] | (rec[5] << 8) | (rec[6] << 16) | ((u32)rec[7] << 24));
	}
	return n < 0;
}

static int opl(void)
{
	int n = lr_fs_list_opl(), k, any = 0;

	printf("opl %d\n", n);
	for (k = 0; k < n; k++)
	{
		const char *nm = lr_fs_cat_name((u32)k);
		u64 size = 0;
		int l = -1;

		if (!lr_fs_cat_open((u32)k, &size, 1))
			l = opl_file_listed(nm, NULL, rd_card);
		any |= l == 1;
		printf("O\t%s\t%llu\t%d\n", nm, (unsigned long long)size, l);
	}
	printf("opl_any %d\n", any);
	return n < 0;
}

int main(int argc, char **argv)
{
	u64 size = 0;
	int n, k;

	fsport_log = stderr;
	if (argc < 3 || fsport_attach_file(argv[1]))
		return 2;
	if (lr_fs_mount())
		return 1;
	if (!strcmp(argv[2], "list"))
		return list();
	if (!strcmp(argv[2], "opl"))
		return opl();
	if (!strcmp(argv[2], "both"))
	{
		list();
		opl();
		return list();
	}
	if (!strcmp(argv[2], "optcat") && argc > 3)
	{
		static u8 b[1 << 16];
		u64 off;

		n = lr_fs_list_opl();
		k = atoi(argv[3]);
		if (n < 0 || k >= n || lr_fs_cat_open((u32)k, &size, 1))
			return 1;
		for (off = 0; off < size; off += sizeof b)
		{
			u32 c = (u32)(size - off < sizeof b ? size - off : sizeof b);

			if (lr_file_read(off, b, c))
				return 3;
			fwrite(b, 1, c, stdout);
		}
		return 0;
	}
	return 2;
}
