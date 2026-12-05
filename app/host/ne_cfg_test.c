/* Prism on non-BC consoles: src/ne_cfg.c, the NE module's cfg for one PS2 start, on the PC.
 * Run by host/ne_test.sh. The expected texts are what lr/netemu/tools/ne_tests_rel.py feeds the module (R2 / R5). */
#include <stdio.h>
#include <string.h>
#include "ne_cfg.h"

static int checks, fails;

static void ok(const char *what, int good, const char *got)
{
	checks++;
	if (!good)
		fails++;
	printf("%s %s%s%s\n", good ? "PASS" : "FAIL", what, good ? "" : ": got ", good ? "" : got);
}

static void text(const char *what, ne_launch_t l, int want_r, const char *want)
{
	char out[1100], got[1200];
	int r = ne_cfg_text(out, sizeof out, &l);

	snprintf(got, sizeof got, "r=%d [%s]", r, out);
	/* want_r 1 = "the text's own length" (counted from want, never by hand) */
	ok(what, r == (want_r == 1 ? (int)strlen(want) : want_r) && !strcmp(out, want), got);
}

int main(void)
{
	char long255[300], long256[300], iso256[300], out[64];
	ne_launch_t l;
	int r;

	text("usb, online", (ne_launch_t){ 1, "/PS2ISO/MGS3D2.ISO", NE_CARRIER, "SLUS_212.43", 1 }, 1,
		"mode=iso\niso=/PS2ISO/MGS3D2.ISO\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\nwait=20000\ntest=0\nid=SLUS_212.43\n"
		"smap=1\ndma=1\n");
	text("usb, online off", (ne_launch_t){ 1, "/DVD/Game.iso", NE_CARRIER, "SLES-50000", 0 }, 1,
		"mode=iso\niso=/DVD/Game.iso\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\nwait=20000\ntest=0\nid=SLES-50000\n");
	text("hdd, online", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/MGS3D2.ISO", "SLUS_212.43", 1 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/MGS3D2.ISO\nid=SLUS_212.43\nsmap=1\ndma=1\n");
	text("hdd, online off: no cfg at all", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/MGS3D2.ISO", "SLUS_212.43", 0 }, 0, "");
	text("usb, no serial (NULL): no id line", (ne_launch_t){ 1, "/CD/x.bin", NE_CARRIER, NULL, 1 }, 1,
		"mode=iso\niso=/CD/x.bin\ncarrier=/dev_hdd0/PS2ISO/Prism Launcher.iso\nwait=20000\ntest=0\nsmap=1\ndma=1\n");
	text("hdd, serial \"\": no id line", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "", 1 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nsmap=1\ndma=1\n");

	/* the module keeps 255 bytes of a path and DROPS a longer one (ne17 matched every title then): refused here */
	memset(long255, 'L', sizeof long255);
	memcpy(long255, "/dev_hdd0/PS2ISO/", 17);
	strcpy(long255 + 251, ".iso");			/* 255 bytes */
	strcpy(long256, long255);
	memmove(long256 + 252, long256 + 251, 5);	/* 256 bytes */
	long256[251] = 'L';
	l = (ne_launch_t){ 0, NULL, long255, "SLUS_212.43", 1 };
	r = ne_cfg_text((char[1100]){ 0 }, 1100, &l);
	ok("a 255-byte carrier is written", r > 0 && strlen(long255) == 255, "");
	l.mounted = long256;
	text("a 256-byte carrier is refused (-2)", l, -2, "");
	memset(iso256, 'I', 256);
	iso256[0] = '/';
	iso256[256] = 0;
	text("a 256-byte iso path is refused (-2)", (ne_launch_t){ 1, iso256, NE_CARRIER, NULL, 1 }, -2, "");

	text("a line break in a path is refused (-3)", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a\nmode=iso.iso", NULL, 1 }, -3, "");
	text("a line break in the stick path is refused (-3)", (ne_launch_t){ 1, "/PS2ISO/a\r.iso", NE_CARRIER, NULL, 1 }, -3, "");
	text("a serial with a space is left out (the game still starts)", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS 212", 1 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nsmap=1\ndma=1\n");
	text("a 16-byte serial is left out", (ne_launch_t){ 0, NULL, "/dev_hdd0/PS2ISO/a.iso", "SLUS_212.4300000", 1 }, 1,
		"mode=net\ncarrier=/dev_hdd0/PS2ISO/a.iso\nsmap=1\ndma=1\n");
	text("a usb game without its stick path is refused (-3)", (ne_launch_t){ 1, NULL, NE_CARRIER, NULL, 1 }, -3, "");
	text("a stick path without its leading / is refused (-3)", (ne_launch_t){ 1, "PS2ISO/a.iso", NE_CARRIER, NULL, 1 }, -3, "");
	text("no mounted path is refused (-3)", (ne_launch_t){ 0, NULL, NULL, NULL, 1 }, -3, "");
	l = (ne_launch_t){ 1, "/PS2ISO/MGS3D2.ISO", NE_CARRIER, "SLUS_212.43", 1 };
	out[0] = 'x';
	r = ne_cfg_text(out, sizeof out, &l);
	ok("a buffer too small: -1 and nothing usable left in it", r == -1 && out[0] == 0, out);
	printf("ne_cfg: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
