/* PC test of the face's round 2 (2026-11-28): the app's own lists beside webMAN's (face_shim.c face_games_from_lists),
 * the hand-off type of a game only the app can start (face_app.c face_app_chosen), and HOME with four tiles
 * (screens.c ui_home_tiles). The app's screens and the face's files are compiled UNCHANGED (face_lists_test.sh).
 * 11-29 (mod31): a PSP game in both lists (Spider-Man 3) goes to the app, by the app's path, and is kept once.
 * Prints one line per check, "N passed, M FAILED", exits 1 on any failure. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "games.h"
#include "screens.h"
#include "played.h"
#include "face_shim.h"
#include "face_app.h"

/* what face_app.c takes from the plugin's own files */
void face_heap_set(void *base, size_t size) { (void)base; (void)size; }
size_t face_heap_used(void) { return 0; }
void face_reset_restore(void) {}

static int pass, fail;

static void check(int ok, const char *what)
{
	printf("%s  %s\n", ok ? "ok    " : "FAILED", what);
	if (ok)
		pass++;
	else
		fail++;
}

/* one webMAN record (face_shim.c's layout: type, title ID, where the path starts, the text) */
static void wm_rec(unsigned char *r, int type, const char *id, const char *name, const char *path)
{
	int pp = (int)strlen(name) + 1;

	memset(r, 0, FACE_SL_REC);
	r[0] = (unsigned char)type;
	memcpy(r + 1, id, strlen(id) < 10 ? strlen(id) : 10);
	r[11] = (unsigned char)pp;
	strcpy((char *)r + 16, name);
	strcpy((char *)r + 16 + pp, path);
}

static const game_t *find(int p, const char *name)
{
	int i;

	for (i = 0; i < n_games[p]; i++)
		if (!strcmp(games[p][i].name, name))
			return &games[p][i];
	return NULL;
}

static int count_name(int p, const char *name)
{
	int i, n = 0;

	for (i = 0; i < n_games[p]; i++)
		n += !strcmp(games[p][i].name, name);
	return n;
}

/* Cross on HOME tile t, then Right through that list until Cross starts the game called name: face_app_chosen's
   answer for it (-2: never started) */
static int choose(int tile, const char *name, char *path, unsigned n, unsigned *type)
{
	static const int plat_of_tile[4] = { P_PS1, P_PS2, P_PSP, P_PS3 };
	int i, p = plat_of_tile[tile];

	ui_home_go(tile);
	ui_pad(PAD_CROSS, PAD_CROSS);
	for (i = 0; i <= n_games[p] && screen == SCR_GAMES; i++) {
		if (ui_pad(PAD_CROSS, PAD_CROSS) == DO_START) {
			const game_t *g = (const game_t *)ui_chosen();

			if (g && !strcmp(g->name, name))
				return face_app_chosen(path, n, type);
		}
		ui_pad(PAD_RIGHT, PAD_RIGHT);
	}
	return -2;
}

int main(void)
{
	static unsigned char wm[8 * FACE_SL_REC];
	static const char list[] =
		"PRISMGAMES1\t1.00 (2026-11-28)\n"
		/* PS3 on the HDD, and webMAN lists the same file (its name URL-encoded): webMAN starts it */
		"G\t2\t0\t2\t0\t0\t1000\tBLUS30001\tGame A\t/dev_hdd0/PS3ISO/Game A.iso\n"
		/* PS3 on an exFAT USB volume: webMAN cannot see it */
		"G\t2\t0\t3\t0\t1\t2000\tBLUS30002\tBorderlands\t/dev_usb000/PS3ISO/Borderlands.iso\n"
		/* PS2 on the card read raw, and webMAN has the app's shortcut to it (another path, the same name) */
		"G\t1\t0\t1\t1\t1\t3000\tSLUS_212.69\tBully (USA).iso\tPS2ISO/Bully (USA).iso\n"
		/* PS1 on the SD card, CRLF line end */
		"G\t0\t1\t0\t1\t0\t4000\tSCUS_941.63\tCrash.bin\t/dev_sd/PSXISO/Crash.bin\r\n"
		/* the same path as webMAN's PSP record but on the PS1 list: no match across platforms */
		"G\t0\t1\t2\t0\t0\t4000\t\tCross.iso\t/dev_hdd0/PSPISO/Zed.iso\n"
		/* mod31 (11-29): PSP on the HDD, and webMAN lists the same file (its name URL-encoded): the app starts it
		   (PPSSPP), not webMAN (Sony's PSP launchers only: Spider-Man 3 on the console, twice, nothing started) */
		"G\t3\t3\t2\t0\t0\t6000\tULUS10199\tSpider-Man 3\t/dev_hdd0/PSPISO/Spider-Man 3 (USA).iso\n"
		/* bad lines, every one left out */
		"G\t2\t0\t2\t0\t0\t1000\tX\tToo Few\n"
		"G\tx\t0\t2\t0\t0\t1000\tX\tBad Plat\t/dev_hdd0/PS3ISO/b.iso\n"
		"G\t7\t0\t2\t0\t0\t1000\tX\tPlat Seven\t/dev_hdd0/PS3ISO/c.iso\n"
		"G\t2\t0\t2\t0\t0\t1000\tX\tTab In Path\t/dev_hdd0/PS3ISO/d\te.iso\n"
		"G\t2\t0\t2\t0\t0\t1000\tX\tNo Path\t\n"
		"G\t2\t0\t2\t0\t0\t1000\tX\tAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\t/dev_hdd0/PS3ISO/f.iso\n"
		"H\t2\t0\t2\t0\t0\t1000\tX\tNot G\t/dev_hdd0/PS3ISO/g.iso\n"
		/* the last line with no line end: kept */
		"G\t3\t3\t2\t0\t0\t5000\tULUS10041\tLast PSP\t/dev_hdd0/PSPISO/Last.iso";
	const game_t *g;
	char path[300];
	unsigned via = 99, type = 0;
	int n, r;

	wm_rec(wm + 0 * FACE_SL_REC, 3, "BLUS30001", "Game A", "/mount_ps3/dev_hdd0/PS3ISO/Game+A.iso");
	wm_rec(wm + 1 * FACE_SL_REC, 2, "SLUS21269", "Bully (USA)", "/mount_ps3/dev_hdd0/PS2ISO/SDCARD/Bully+%28USA%29.iso");
	wm_rec(wm + 2 * FACE_SL_REC, 4, "ULUS10001", "Zed", "/mount_ps3/dev_hdd0/PSPISO/Zed.iso");
	wm_rec(wm + 3 * FACE_SL_REC, 1, "SLUS00001", "Only WM", "/mount_ps3/dev_usb001/PSXISO/Only+WM.bin");
	/* mod31: the app's Spider-Man 3, as webMAN lists it. Its TITLE is spelled otherwise than the app's name, so that
	   only the record being marked used (not the name) keeps webMAN's copy from being added a second time */
	wm_rec(wm + 4 * FACE_SL_REC, 4, "ULUS10199", "SPIDER-MAN(TM) 3", "/mount_ps3/dev_hdd0/PSPISO/Spider-Man+3+(USA).iso");

	/* not the app's lists: nothing changes */
	n_games[P_PS3] = 5;
	r = face_games_from_lists("PRISMGAMES2\tx\n", 14, wm, 5, &via);
	check(r == -1 && n_games[P_PS3] == 5, "a file that is not the app's lists: -1, the games as they were");
	r = face_games_from_lists(NULL, 0, wm, 5, &via);
	check(r == -1, "no file: -1");

	n = face_games_from_lists(list, (long)strlen(list), wm, 5, &via);
	printf("kept %d, via %u; PS1 %d PS2 %d PS3 %d PSP %d\n", n, via, n_games[P_PS1], n_games[P_PS2], n_games[P_PS3],
	       n_games[P_PSP]);
	/* the app's 7 good lines + webMAN's "Zed" (PSP, not the app's) + "Only WM" (PS1); webMAN's Spider-Man 3 is the app's */
	check(n == 9, "9 games: the app's 7 good lines, and webMAN's 2 the app does not have");
	check(n_games[P_PS3] == 2 && n_games[P_PS2] == 1 && n_games[P_PS1] == 3 && n_games[P_PSP] == 3,
	      "per platform: PS3 2, PS2 1, PS1 3, PSP 3");
	check(via == 6, "6 games go to the app (Borderlands, Bully, Crash, Cross, Last PSP: none in webMAN's list; Spider-Man 3: "
	      "a PSP game, which webMAN also lists)");

	g = find(P_PS3, "Game A");
	check(g && !(g->exfat & FACE_VIA_APP) && !strcmp(g->path, "/dev_hdd0/PS3ISO/Game+A.iso"),
	      "Game A: webMAN has the same file: webMAN's path, not via the app");
	g = find(P_PS3, "Borderlands");
	check(g && (g->exfat & FACE_VIA_APP) && !strcmp(g->path, "/dev_usb000/PS3ISO/Borderlands.iso") && g->where == 3
	      && (g->exfat & 1), "Borderlands (exFAT): via the app, the app's path, where and exfat as listed");
	g = find(P_PS2, "Bully (USA).iso");
	check(g && (g->exfat & FACE_VIA_APP) && !strcmp(g->path, "PS2ISO/Bully (USA).iso") && g->slot == 1,
	      "Bully (card): via the app, the app's trigger path, its slot");
	check(count_name(P_PS2, "Bully (USA).iso") == 1, "Bully once: webMAN's shortcut to it is not added again");
	g = find(P_PS1, "Crash.bin");
	check(g && (g->exfat & FACE_VIA_APP) && !strcmp(g->path, "/dev_sd/PSXISO/Crash.bin") && !strcmp(g->id, "SCUS_941.63"),
	      "Crash (CRLF line): kept, the line end not in its path, its ID");
	g = find(P_PS1, "Cross.iso");
	check(g && (g->exfat & FACE_VIA_APP), "a PS1 game with a PSP record's path: no match across platforms");
	g = find(P_PSP, "Zed");
	check(g && !(g->exfat & FACE_VIA_APP) && !strcmp(g->path, "/dev_hdd0/PSPISO/Zed.iso"),
	      "Zed (webMAN only): added, webMAN's path, not via the app");
	g = find(P_PSP, "Spider-Man 3");
	check(g && (g->exfat & FACE_VIA_APP) && !strcmp(g->path, "/dev_hdd0/PSPISO/Spider-Man 3 (USA).iso"),
	      "Spider-Man 3 (PSP, webMAN lists the same file): via the app, the app's path (mod31)");
	check(count_name(P_PSP, "Spider-Man 3") == 1 && !find(P_PSP, "SPIDER-MAN(TM) 3"),
	      "Spider-Man 3 once: webMAN's copy of it is not added a second time");
	g = find(P_PS1, "Only WM.bin");
	check(g && !(g->exfat & FACE_VIA_APP) && !strcmp(g->path, "/dev_usb001/PSXISO/Only+WM.bin"),
	      "Only WM (webMAN only, an image): added by its file's name");
	g = find(P_PSP, "Last PSP");
	check(g && (g->exfat & FACE_VIA_APP) && g->kind == 3, "the last line with no line end: kept");
	check(!find(P_PS3, "Too Few") && !find(P_PS3, "Bad Plat") && !find(P_PS3, "Plat Seven") && !find(P_PS3, "Tab In Path")
	      && !find(P_PS3, "No Path") && !find(P_PS3, "Not G"), "the bad lines: none kept");
	{
		int i, longone = 0;

		for (i = 0; i < n_games[P_PS3]; i++)
			longone |= games[P_PS3][i].name[0] == 'A';
		check(!longone, "a name too long for game_t: left out, not cut");
	}

	/* the start: through the app's own screens, as the face's Cross */
	ui_home_tiles = 4;
	r = choose(3, "Borderlands", path, sizeof path, &type);
	check(r == 0 && type == (FACE_TYPE_APP | P_PS3) && !strcmp(path, "/dev_usb000/PS3ISO/Borderlands.iso"),
	      "Cross on Borderlands: FACE_TYPE_APP | PS3, the app's path");
	check(!played_find(P_PS3, "Borderlands"), "... not counted by the face (the app counts it when it starts it)");
	r = choose(3, "Game A", path, sizeof path, &type);
	check(r == 0 && type == 3 && !strcmp(path, "/dev_hdd0/PS3ISO/Game+A.iso"), "Cross on Game A: webMAN's type 3, webMAN's path");
	check(played_find(P_PS3, "Game A") != NULL, "... counted by the face, as before");
	r = choose(2, "Spider-Man 3", path, sizeof path, &type);
	check(r == 0 && type == (FACE_TYPE_APP | P_PSP) && !strcmp(path, "/dev_hdd0/PSPISO/Spider-Man 3 (USA).iso"),
	      "Cross on Spider-Man 3: FACE_TYPE_APP | PSP, the app's path (mod31; mod30 sent webMAN's type 4, webMAN's path)");
	check(!played_find(P_PSP, "Spider-Man 3"), "... not counted by the face (the app counts it when it starts it)");
	r = choose(2, "Zed", path, sizeof path, &type);
	check(r == 0 && type == 4 && !strcmp(path, "/dev_hdd0/PSPISO/Zed.iso"),
	      "Cross on Zed (PSP, webMAN only): webMAN's type 4, webMAN's path, as before");

	/* HOME with four tiles: PS1 PS2 PSP PS3, and round */
	ui_home_go(0);
	ui_pad(PAD_LEFT, PAD_LEFT);
	ui_pad(0, 0);
	ui_pad(PAD_CROSS, PAD_CROSS);
	ui_pad(0, 0);
	check(screen == SCR_GAMES && plat == P_PS3, "four tiles: Left from PS1 is PS3");
	ui_home_go(3);
	ui_pad(PAD_RIGHT, PAD_RIGHT);
	ui_pad(0, 0);
	ui_pad(PAD_CROSS, PAD_CROSS);
	ui_pad(0, 0);
	check(screen == SCR_GAMES && plat == P_PS1, "four tiles: Right from PS3 is PS1 (no Memory Card)");
	ui_home_go(5);
	check(screen == SCR_HOME, "ui_home_go(5) with four tiles: HOME");
	ui_pad(PAD_CROSS, PAD_CROSS);
	ui_pad(0, 0);
	check(screen == SCR_GAMES && plat == P_PS1, "... at the first tile, not Settings");
	ui_home_tiles = 6;
	ui_home_go(3);
	ui_pad(PAD_RIGHT, PAD_RIGHT);
	ui_pad(0, 0);
	ui_pad(PAD_CROSS, PAD_CROSS);	/* no empty press after it: the face's mc_pad stub says "leave" */
	check(screen == SCR_MC, "six tiles (the app): Right from PS3 is Memory Card");

	printf("%d passed, %d FAILED\n", pass, fail);
	return fail ? 1 : 0;
}
