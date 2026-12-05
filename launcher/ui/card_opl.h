/* card_opl.h - the Prism menu's card, read on the PS2 side as OPL for Prism reads it (2026-11-29, Prism menu
 * on the OPL engine, launcher/DESIGN.md section 0). Included by main.c in the PRISM_OPL build only.
 *
 * Under the PS3's PS2 emulator with the OPL helper mapped, the disc is Prism's menu carrier (the mode=opl marker in
 * sector 15) and the helper serves the SD card through a window of disc sectors. prism_bd.irx (Prism's own block
 * device, the menu build, from lr/opl/prism_bd) reads that window; the PS2 SDK's bdm.irx and bdmfs_fatfs.irx mount
 * its FAT32 / exFAT partitions as mass0: and up, behind iomanX and fileXio. The card is only ever read.
 *
 * Games: every *.iso and *.bin in PS2PRISM, PS2ISO, DVD and CD on each Prism partition, with the game's id read from
 * the SYSTEM.CNF inside its own image (ISO 9660). Licence: GPL-3.0, as the menu.
 *
 * G12 (2026-12-01, OPL for Prism 0.87): the helper serves EVERY ready card of the reader at once (MS / SD / CF), and
 * prism_bd (protocol v3) registers one block device per card, so a second card's partitions are mass1:, mass2: ...
 * Raw 2352-byte CD images (.bin) are games too: OPL for Prism's headless start takes <name>.bin (a CD).
 * Split images (12-01): a set X.iso.0, X.iso.1 ... (Prism writes them on FAT32, parts of 0xFFFF0000 bytes) is one game,
 * listed as X.iso by its part 0; OPL for Prism's headless start takes <name>.iso.0 and joins the parts. Not listed
 * (the headless start cannot take it yet): .zso. */
#include <fileXio_rpc.h>
#include <iox_stat.h>
#include <usbhdfsd-common.h>
#include <sbv_patches.h>

extern unsigned char iomanX_irx[], fileXio_irx[], bdm_irx[], bdmfs_fatfs_irx[], prism_bd_irx[];
extern unsigned int size_iomanX_irx, size_fileXio_irx, size_bdm_irx, size_bdmfs_fatfs_irx, size_prism_bd_irx;

#define CARD_DIRS	4
static const char *const card_dir[CARD_DIRS] = { "PS2PRISM", "PS2ISO", "DVD", "CD" };
#define CARD_DIR_CD	3

static int card_mods;		/* 1 = the modules started */
static int card_parts;		/* Prism partitions seen by the last scan */

static int card_load(unsigned char *irx, unsigned size, const char *what)
{
	int ret = 0, id = SifExecModuleBuffer(irx, size, 0, NULL, &ret);

	printf("PRISMUI: %s %d %d\n", what, id, ret);
	return id >= 0 && (ret & 3) != 1 ? 0 : -1;	/* ret 1 = the module asked to be unloaded (MODULE_NO_RESIDENT_END) */
}

/* Start the card's modules (after an IOP restart, with the rom0 pad and memory card modules). prism_bd connects
 * only on Prism's menu carrier with a ready helper: if it does not, there is no Prism partition and the menu says so. */
static void card_up(void)
{
	sbv_patch_enable_lmb();
	card_mods = card_load(iomanX_irx, size_iomanX_irx, "iomanX") == 0 && card_load(fileXio_irx, size_fileXio_irx, "fileXio") == 0;
	if (!card_mods)
		return;
	fileXioInit();
	card_load(bdm_irx, size_bdm_irx, "bdm");
	card_load(bdmfs_fatfs_irx, size_bdmfs_fatfs_irx, "bdmfs_fatfs");
	card_load(prism_bd_irx, size_prism_bd_irx, "prism_bd");
}

/* A game file: 1 = .iso, 2 = .bin (a whole file, any case, as OPL for Prism's isValidIsoName); 0 = not a game.
 * *split = 1 for part 0 of a split set (X.iso.0 / X.bin.0), whose game is X.iso / X.bin; other parts are not games. */
static int game_ext(const char *n, int *split)
{
	size_t l = strlen(n);
	int a, b, c;

	*split = 0;
	if (l > 6 && n[l - 2] == '.' && n[l - 1] == '0')
	{
		*split = 1;
		l -= 2;
	}
	if (l <= 4 || n[l - 4] != '.')
		return 0;
	a = n[l - 3] | 0x20;
	b = n[l - 2] | 0x20;
	c = n[l - 1] | 0x20;
	if (a == 'i' && b == 's' && c == 'o')
		return 1;
	if (a == 'b' && b == 'i' && c == 'n')
		return 2;
	return 0;
}

static unsigned le32(const unsigned char *p)
{
	return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
}

/* The first 16 bytes of a raw CD image: sync (00 FF x10 00), MSF 00:02:00, mode 1 or 2. Returns where each sector's
 * 2048 data bytes start (16 mode 1, 24 mode 2 form 1), or 0 = a plain 2048-byte image. The fork's sbIsRawCd. */
static unsigned raw_hdr(const unsigned char *s)
{
	int i;

	if (s[0] || s[11] || s[12] || s[13] != 2 || s[14] || (s[15] != 1 && s[15] != 2))
		return 0;
	for (i = 1; i < 11; i++)
		if (s[i] != 0xff)
			return 0;
	return s[15] == 1 ? 16 : 24;
}

/* A game image: one file, or the parts of a split set read as one (12-01). Each part's size comes from the card, so
 * a sector may straddle two parts. */
#define CARD_PARTS	16
typedef struct
{
	char base[300];			/* the whole's path (a split set: part k is base + ".k") */
	int n, split, fd, cur;		/* parts; split set?; the open part and its number */
	unsigned long long size[CARD_PARTS];
} card_img_t;

/* len bytes at off of the image into b; 0 = read */
static int img_read(card_img_t *m, unsigned long long off, unsigned char *b, unsigned len)
{
	char path[310];

	while (len)
	{
		unsigned long long o = off;
		unsigned n;
		int k = 0;

		while (k < m->n - 1 && o >= m->size[k])
			o -= m->size[k++];
		if (o >= m->size[k])
			return -1;
		if (k != m->cur)
		{
			if (m->fd >= 0)
				fileXioClose(m->fd);
			if (m->split)
				snprintf(path, sizeof path, "%s.%d", m->base, k);
			else
				snprintf(path, sizeof path, "%s", m->base);
			m->fd = fileXioOpen(path, FIO_O_RDONLY);
			m->cur = m->fd >= 0 ? k : -1;
			if (m->fd < 0)
				return -1;
		}
		n = m->size[k] - o < len ? (unsigned)(m->size[k] - o) : len;
		if (fileXioLseek64(m->fd, (s64)o, SEEK_SET) != (s64)o || fileXioRead(m->fd, b, n) != (int)n)
			return -1;
		b += n;
		off += n;
		len -= n;
	}
	return 0;
}

/* Data sector lsn of the image into b; hdr from raw_hdr (0 = 2048-byte sectors). 0 = read */
static int img_sector(card_img_t *m, unsigned hdr, unsigned lsn, unsigned char *b)
{
	return img_read(m, hdr ? (unsigned long long)lsn * 2352 + hdr : (unsigned long long)lsn * 2048, b, 2048);
}

/* The game's id ("SLUS_209.46") from BOOT2 in the SYSTEM.CNF inside its image; 0 = found */
static int iso_id(card_img_t *m, char *id, unsigned idlen)
{
	static unsigned char b[2048] __attribute__((aligned(64)));
	unsigned ext, size, off, cext = 0, csize = 0, hdr = 0;
	int r = -1;
	char *p, *q;

	id[0] = 0;
	m->fd = -1;
	m->cur = -1;
	if (img_read(m, 0, b, 16))
		goto out;
	hdr = raw_hdr(b);
	if (img_sector(m, hdr, 16, b) || memcmp(b + 1, "CD001", 5))
		goto out;
	ext = le32(b + 156 + 2);
	size = le32(b + 156 + 10);
	if (size > 8 * 2048)
		size = 8 * 2048;
	for (off = 0; off < size && !cext; off += 2048)
	{
		unsigned i = 0;

		if (img_sector(m, hdr, ext + off / 2048, b))
			goto out;
		while (i < 2048 && b[i])
		{
			unsigned len = b[i], nl = b[i + 32];

			if (i + len > 2048 || nl == 0)
				break;
			if (nl >= 10 && !memcmp(b + i + 33, "SYSTEM.CNF", 10))
			{
				cext = le32(b + i + 2);
				csize = le32(b + i + 10);
				break;
			}
			i += len;
		}
	}
	if (!cext || img_sector(m, hdr, cext, b))
		goto out;
	b[csize < 2047 ? csize : 2047] = 0;
	p = strstr((char *)b, "cdrom0:\\");
	if (!p)
		goto out;
	p += 8;
	for (q = p; *q && *q != ';' && *q != '\r' && *q != '\n' && (unsigned)(q - p) < idlen - 1; q++)
		;
	memcpy(id, p, q - p);
	id[q - p] = 0;
	r = id[0] ? 0 : -1;
out:
	if (m->fd >= 0)
		fileXioClose(m->fd);
	m->fd = -1;
	return r;
}

/* Calls add() for every game; returns how many. cd: 1 = a CD (the CD folder, or a raw .bin). */
typedef void (*card_add_fn)(int mass, int dir, const char *name, unsigned long long size, const char *id, int cd);

/* The partitions OPL for Prism's headless start looks at (mass0: .. mass4:, as there) */
#define CARD_MASS	5

static void card_wait_ms(unsigned ms)
{
	u32 t0, t;	/* on the EE's Count register (294.912 MHz) */

	__asm__ __volatile__("mfc0 %0, $9" : "=r"(t0));
	do
		__asm__ __volatile__("mfc0 %0, $9" : "=r"(t));
	while ((u32)(t - t0) < ms * 294912u);
}

/* A bit per massN: that is a Prism partition (bdm driver "prs") */
static unsigned card_prs_mask(void)
{
	char path[16], drv[8];
	unsigned m = 0;
	int mass, fd;

	for (mass = 0; mass < CARD_MASS; mass++)
	{
		snprintf(path, sizeof path, "mass%d:/", mass);
		fd = fileXioDopen(path);
		if (fd < 0)
			continue;
		memset(drv, 0, sizeof drv);
		fileXioIoctl2(fd, USBMASS_IOCTL_GET_DRIVERNAME, NULL, 0, drv, sizeof drv - 1);
		fileXioDclose(fd);
		if (!strcmp(drv, "prs"))
			m |= 1u << mass;
	}
	return m;
}

static int card_scan(card_add_fn add)
{
	static iox_dirent_t de;
	char path[300], id[16];
	unsigned mask = 0, last;
	int mass, d, fd, n = 0, tries, same;

	card_parts = 0;
	if (!card_mods)
		return 0;
	/* Up to ~5 s for the first Prism partition. Then, since G12, until the set has not changed for 400 ms (at most
	 * ~2 s more): each card is its own block device, and bdm mounts their partitions one after another, so a scan at
	 * the first partition could miss a second card. */
	for (tries = 0; tries < 50 && !(mask = card_prs_mask()); tries++)
		card_wait_ms(100);
	for (same = 0, tries = 0; mask && same < 4 && tries < 20; tries++)
	{
		card_wait_ms(100);
		last = mask;
		mask = card_prs_mask();
		same = mask == last ? same + 1 : 0;
	}
	printf("PRISMUI: Prism partitions %02x after %d settle steps\n", mask, tries);
	for (mass = 0; mass < CARD_MASS; mass++)
	{
		if (!(mask & (1u << mass)))
			continue;
		card_parts++;
		for (d = 0; d < CARD_DIRS; d++)
		{
			snprintf(path, sizeof path, "mass%d:/%s", mass, card_dir[d]);
			fd = fileXioDopen(path);
			if (fd < 0)
				continue;
			while (fileXioDread(fd, &de) > 0)
			{
				static card_img_t img;
				char name[300];
				int k, split, kind = FIO_S_ISREG(de.stat.mode) ? game_ext(de.name, &split) : 0;
				unsigned long long size = 0;

				if (!kind)
					continue;
				snprintf(name, sizeof name, "%s", de.name);
				if (split)
					name[strlen(name) - 2] = 0;	/* X.iso.0 -> the game X.iso */
				if (strlen(name) >= sizeof games[0].name)
				{
					/* cut short, it could not be started (OPL looks for the whole name): say so in the log */
					printf("PRISMUI: name too long, not listed: mass%d:%s/%s\n", mass, card_dir[d], de.name);
					continue;
				}
				snprintf(img.base, sizeof img.base, "mass%d:/%s/%s", mass, card_dir[d], name);
				img.split = split;
				img.n = 1;
				img.size[0] = ((unsigned long long)de.stat.hisize << 32) | de.stat.size;
				for (k = 1; split && k < CARD_PARTS; k++)	/* the parts after part 0 (at most 16, as Prism writes them) */
				{
					char part[310];
					iox_stat_t ps;

					snprintf(part, sizeof part, "%s.%d", img.base, k);
					if (fileXioGetStat(part, &ps) < 0)
						break;
					img.size[img.n++] = ((unsigned long long)ps.hisize << 32) | ps.size;
				}
				for (k = 0; k < img.n; k++)
					size += img.size[k];
				if (split)
					printf("PRISMUI: split image %s, %d parts\n", name, img.n);
				iso_id(&img, id, sizeof id);
				printf("PRISMUI: game %s [%s] in mass%d:%s\n", name, id, mass, card_dir[d]);
				add(mass, d, name, size, id, d == CARD_DIR_CD || kind == 2);
				n++;
			}
			fileXioDclose(fd);
		}
	}
	return n;
}
