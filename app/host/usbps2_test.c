/* 0.87: PS2 games on a USB drive (src/usbps2.c) on the PC, for host/usbps2_test.sh.
 *   usbps2_test unit                     usbps2.c's rules, PASS/FAIL a line, exit 1 on any FAIL
 *   usbps2_test scan <image> <port>      what games.c's exFAT listing takes: exw_list over usbps2_dirs, each name
 *                                        through usbps2_take; then each opened as games.c usbps2_ids opens it
 *                                        (lr_fs_open_exfat on usbps2_rel) and read by disc_id. A line a game:
 *                                        path<TAB>size<TAB>kind<TAB>id<TAB>open result
 *   usbps2_test cat <image> <path>       the game's bytes as rip.c copy_card_ps2 reads them (lr_fs_open_exfat on
 *                                        usbps2_rel, lr_file_read) to stdout
 *   usbps2_test del <image> <path>       manage.c exfat_delete's call for such a game: exw_delete(folder, name)
 *                                        from usbps2_dir_of / usbps2_name_of
 * Built with src/usbps2.c, src/exfat_w.c, src/discid.c, lr_fs.c and host/fsport_host.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "fsport.h"
#include "exfat_w.h"
#include "discid.h"
#include "usbps2.h"

int fsport_attach_file(const char *path);
int lr_fs_open_exfat(const char *path, u64 *size);	/* lr_fs.c, LR_APP */

static FILE *img;

static int rd(void *ctx, uint32_t lba, uint32_t n, void *buf)
{
	(void)ctx;
	return fseeko(img, (off_t)lba * 512, SEEK_SET) || fread(buf, 512, n, img) != n ? -1 : 0;
}

static int wr(void *ctx, uint32_t lba, uint32_t n, const void *buf)
{
	(void)ctx;
	return fseeko(img, (off_t)lba * 512, SEEK_SET) || fwrite(buf, 512, n, img) != n ? -1 : 0;
}

static int open_dev(const char *path, exw_dev *d)
{
	img = fopen(path, "r+b");
	if (!img)
		return -1;
	fseeko(img, 0, SEEK_END);
	d->rd = rd;
	d->wr = wr;
	d->ctx = NULL;
	d->sectors = (uint32_t)(ftello(img) / 512);
	return 0;
}

/* ---- unit ---- */
static int fails;

static void check(const char *what, int ok)
{
	printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	fails += !ok;
}

static void unit(void)
{
	char p[208], small[20], d[16];
	char longname[300];
	int i;

	check("dirs are PS2ISO, DVD, CD in that order", USBPS2_NDIRS == 3 && !strcmp(usbps2_dirs[0], "PS2ISO")
		&& !strcmp(usbps2_dirs[1], "DVD") && !strcmp(usbps2_dirs[2], "CD"));
	check("name: .iso listed", usbps2_name_ok("SLUS_209.46.GTA.iso", 1, 0));
	check("name: .ISO and .Bin listed (any case)", usbps2_name_ok("A.ISO", 1, 0) && usbps2_name_ok("B.Bin", 1, 0));
	check("name: a folder is not", !usbps2_name_ok("A.iso", 1, 1));
	check("name: an empty file is not", !usbps2_name_ok("A.iso", 0, 0));
	check("name: a hidden one is not", !usbps2_name_ok(".A.iso", 1, 0) && !usbps2_name_ok("._A.iso", 4096, 0));
	check("name: .zso, .cue, .iso.0, .txt, 'iso' alone are not", !usbps2_name_ok("A.zso", 1, 0) && !usbps2_name_ok("A.cue", 1, 0)
		&& !usbps2_name_ok("A.iso.0", 1, 0) && !usbps2_name_ok("A.txt", 1, 0) && !usbps2_name_ok("iso", 1, 0));
	check("name: '.iso' alone is hidden, not listed", !usbps2_name_ok(".iso", 1, 0));
	check("name: NULL / empty / with '/' are not", !usbps2_name_ok(NULL, 1, 0) && !usbps2_name_ok("", 1, 0) && !usbps2_name_ok("a/b.iso", 1, 0));
	check("name: the smallest real one (1 byte)", usbps2_name_ok("x.iso", 1, 0));

	check("make: port 0 DVD", usbps2_make_path(p, sizeof p, 0, "DVD", "A.iso") == 0 && !strcmp(p, "/dev_usb000/DVD/A.iso"));
	check("make: port 7 CD", usbps2_make_path(p, sizeof p, 7, "CD", "B.bin") == 0 && !strcmp(p, "/dev_usb007/CD/B.bin"));
	check("make: port 8 and -1 refused, out emptied", usbps2_make_path(p, sizeof p, 8, "CD", "B.bin") == -1 && !p[0]
		&& usbps2_make_path(p, sizeof p, -1, "CD", "B.bin") == -1);
	check("make: a folder not in the list refused (PS2PRISM, CDX, empty)", usbps2_make_path(p, sizeof p, 0, "PS2PRISM", "A.iso") == -1
		&& usbps2_make_path(p, sizeof p, 0, "CDX", "A.iso") == -1 && usbps2_make_path(p, sizeof p, 0, "", "A.iso") == -1
		&& usbps2_make_path(p, sizeof p, 0, "C", "A.iso") == -1);
	check("make: the listing's own case kept (dvd)", usbps2_make_path(p, sizeof p, 1, "dvd", "A.iso") == 0 && !strcmp(p, "/dev_usb001/dvd/A.iso"));
	check("make: a name with '/' or empty refused", usbps2_make_path(p, sizeof p, 0, "DVD", "a/b.iso") == -1
		&& usbps2_make_path(p, sizeof p, 0, "DVD", "") == -1);
	/* "/dev_usb000/DVD/" is 16 characters: in 208 bytes a name of 191 fits exactly, 192 does not */
	memset(longname, 'n', sizeof longname);
	memcpy(longname + 187, ".iso", 5);	/* 191 characters */
	check("make: a 207-character path fits (the last byte the NUL)", usbps2_make_path(p, sizeof p, 0, "DVD", longname) == 0 && strlen(p) == 207);
	memset(longname, 'n', sizeof longname);
	memcpy(longname + 188, ".iso", 5);	/* 192 characters */
	check("make: a 208-character path refused, never cut", usbps2_make_path(p, sizeof p, 0, "DVD", longname) == -1 && !p[0]);
	check("make: too small an out refused", usbps2_make_path(small, sizeof small, 0, "DVD", "ABCDEFG.iso") == -1);

	check("path_ok: each folder, any case", usbps2_path_ok("/dev_usb000/PS2ISO/A.iso") && usbps2_path_ok("/dev_usb003/DVD/A.iso")
		&& usbps2_path_ok("/dev_usb007/CD/A.bin") && usbps2_path_ok("/dev_usb000/dvd/A.iso") && usbps2_path_ok("/dev_usb000/Cd/A.iso"));
	check("path_ok: port 8, 'x', or a 4-digit port refused", !usbps2_path_ok("/dev_usb008/DVD/A.iso") && !usbps2_path_ok("/dev_usb00x/DVD/A.iso")
		&& !usbps2_path_ok("/dev_usb0000/DVD/A.iso"));
	check("path_ok: other folders refused (PS2PRISM, PS3ISO, the root, DVDX, CD2)", !usbps2_path_ok("/dev_usb000/PS2PRISM/A.iso")
		&& !usbps2_path_ok("/dev_usb000/PS3ISO/A.iso") && !usbps2_path_ok("/dev_usb000/A.iso") && !usbps2_path_ok("/dev_usb000/DVDX/A.iso")
		&& !usbps2_path_ok("/dev_usb000/CD2/A.iso"));
	check("path_ok: a subfolder, an empty name, a trailing '/', '//' refused", !usbps2_path_ok("/dev_usb000/DVD/sub/A.iso")
		&& !usbps2_path_ok("/dev_usb000/DVD/") && !usbps2_path_ok("/dev_usb000/DVD/A.iso/") && !usbps2_path_ok("/dev_usb000//A.iso")
		&& !usbps2_path_ok("/dev_usb000/DVD//A.iso"));
	check("path_ok: other devices refused", !usbps2_path_ok("/dev_hdd0/PS2ISO/A.iso") && !usbps2_path_ok("/dev_sd/PS2ISO/A.iso")
		&& !usbps2_path_ok("/dev_usb000") && !usbps2_path_ok("") && !usbps2_path_ok(NULL));

	check("rel: the place on the drive", usbps2_rel("/dev_usb002/DVD/A b.iso") && !strcmp(usbps2_rel("/dev_usb002/DVD/A b.iso"), "/DVD/A b.iso"));
	check("rel: NULL for any other path", !usbps2_rel("/dev_usb002/PS2PRISM/A.iso") && !usbps2_rel("/dev_hdd0/PS2ISO/A.iso"));
	check("dir_of: as written", usbps2_dir_of("/dev_usb000/dvd/A.iso", d, sizeof d) == 0 && !strcmp(d, "dvd")
		&& usbps2_dir_of("/dev_usb000/PS2ISO/A.iso", d, sizeof d) == 0 && !strcmp(d, "PS2ISO"));
	check("dir_of: too small refused, other paths refused", usbps2_dir_of("/dev_usb000/PS2ISO/A.iso", d, 6) == -1
		&& usbps2_dir_of("/dev_usb000/PS2ISO/A.iso", d, 7) == 0 && usbps2_dir_of("/dev_usb000/X/A.iso", d, sizeof d) == -1);
	check("name_of", usbps2_name_of("/dev_usb000/CD/Crazy Taxi (USA).bin") && !strcmp(usbps2_name_of("/dev_usb000/CD/Crazy Taxi (USA).bin"), "Crazy Taxi (USA).bin")
		&& !usbps2_name_of("/dev_usb000/CD/x/y.bin"));
	check("kind_guess: CD 1, cd 1, DVD 0, PS2ISO 0", usbps2_kind_guess("CD") == 1 && usbps2_kind_guess("cd") == 1
		&& usbps2_kind_guess("DVD") == 0 && usbps2_kind_guess("PS2ISO") == 0 && usbps2_kind_guess(NULL) == 0);
	check("take: a game", usbps2_take(4, "CD", "B.bin", 9, 0, p, sizeof p) == 0 && !strcmp(p, "/dev_usb004/CD/B.bin"));
	check("take: not a game leaves out empty", usbps2_take(4, "CD", "B.txt", 9, 0, p, sizeof p) == -1 && !p[0]
		&& usbps2_take(4, "CD", "B.bin", 0, 0, p, sizeof p) == -1 && usbps2_take(4, "CD", "B.bin", 9, 1, p, sizeof p) == -1);
	/* every path make builds, path_ok accepts and rel / dir_of / name_of give back its parts */
	for (i = 0; i < USBPS2_NDIRS; i++)
	{
		char w[64], dd[16];

		usbps2_make_path(p, sizeof p, i, usbps2_dirs[i], "Z z.iso");
		snprintf(w, sizeof w, "/%s/Z z.iso", usbps2_dirs[i]);
		check("round trip make -> path_ok / rel / dir_of / name_of", usbps2_path_ok(p) && !strcmp(usbps2_rel(p), w)
			&& usbps2_dir_of(p, dd, sizeof dd) == 0 && !strcmp(dd, usbps2_dirs[i]) && !strcmp(usbps2_name_of(p), "Z z.iso"));
	}
}

/* ---- scan ---- */
typedef struct
{
	int port;
	const char *dir;
	char paths[64][208];
	uint64_t sizes[64];
	int n;
} scan_t;

static int scan_cb(void *arg, const char *name, uint64_t size, int is_dir)
{
	scan_t *s = (scan_t *)arg;

	if (s->n < 64 && usbps2_take(s->port, s->dir, name, size, is_dir, s->paths[s->n], sizeof s->paths[0]) == 0)
		s->sizes[s->n++] = size;
	return 0;
}

static int rd_card(void *ctx, unsigned long long off, unsigned char *buf, unsigned len)
{
	(void)ctx;
	return lr_file_read(off, buf, len);
}

int main(int argc, char **argv)
{
	exw_dev dv;
	char why[200];
	int k;

	if (argc == 2 && !strcmp(argv[1], "unit"))
	{
		unit();
		printf("unit: %d failed\n", fails);
		return fails ? 1 : 0;
	}
	if (argc == 4 && !strcmp(argv[1], "scan"))
	{
		static scan_t s;

		if (open_dev(argv[2], &dv))
			return 2;
		s.port = atoi(argv[3]);
		for (k = 0; k < USBPS2_NDIRS; k++)
		{
			s.dir = usbps2_dirs[k];
			why[0] = 0;
			exw_list(&dv, usbps2_dirs[k], scan_cb, &s, why, sizeof why);
			fprintf(stderr, "list %s: %s\n", usbps2_dirs[k], why[0] ? why : "ok");
		}
		fclose(img);
		if (fsport_attach_file(argv[2]) || lr_fs_mount())
			return 3;
		for (k = 0; k < s.n; k++)
		{
			u64 size = 0;
			char id[12] = "";
			int cd = 0, raw = 0, kind = 0, r;
			const char *rel = usbps2_rel(s.paths[k]);
			char dir[16];

			if (usbps2_dir_of(s.paths[k], dir, sizeof dir) == 0)
				kind = usbps2_kind_guess(dir);
			r = rel ? lr_fs_open_exfat(rel, &size) : -99;
			if (r == 0 && size)
			{
				if (disc_id(NULL, rd_card, id, &cd, &raw) == -1 || raw)
					kind = 2;
				else
					kind = cd;
			}
			printf("%s\t%llu\t%d\t%s\t%d\n", s.paths[k], (unsigned long long)s.sizes[k], kind, id[0] ? id : "-", r);
		}
		return 0;
	}
	if (argc == 4 && !strcmp(argv[1], "cat"))
	{
		static u8 b[1 << 16];
		const char *rel = usbps2_rel(argv[3]);
		u64 size = 0, off;

		if (!rel || fsport_attach_file(argv[2]) || lr_fs_mount() || lr_fs_open_exfat(rel, &size) || !size)
			return 3;
		for (off = 0; off < size; off += sizeof b)
		{
			u32 n = (u32)(size - off < sizeof b ? size - off : sizeof b);

			if (lr_file_read(off, b, n))
				return 4;
			fwrite(b, 1, n, stdout);
		}
		return 0;
	}
	if (argc == 4 && !strcmp(argv[1], "del"))
	{
		char dir[16];
		const char *nm = usbps2_name_of(argv[3]);
		int r;

		if (usbps2_dir_of(argv[3], dir, sizeof dir) || !nm)
		{
			printf("not a USB PS2 path: refused\n");
			return 5;
		}
		if (open_dev(argv[2], &dv))
			return 2;
		why[0] = 0;
		r = exw_delete(&dv, dir, nm, why, sizeof why);
		fclose(img);
		printf("delete %s/%s: %d (%s)\n", dir, nm, r, why);
		return r ? 6 : 0;
	}
	fprintf(stderr, "usage: unit | scan <image> <port> | cat <image> <path> | del <image> <path>\n");
	return 9;
}
