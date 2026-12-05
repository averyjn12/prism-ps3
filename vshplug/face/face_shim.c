/* The Prism app's screens in the face (PLAN_APP_LOOK.md, phase 2): what the app's drawing files (lr/app/src ui.c,
 * screens.c, icons.c, titles.c, art.c, played.c, compiled UNCHANGED) need from the program around them, given from
 * what the face reads: webMAN's game list (slist.bin) instead of the app's own scan, Prism's art and played files as
 * the app reads them. The same file builds for the PC (face/face_host.c) and, later, the plugin.
 *
 * Not in the face yet (stubs that keep their screens shut): Settings and the memory cards (the HOME tiles 4 and 5),
 * the PSP launchers, webMAN shortcuts, the PS2 card setup question (the face starts every game through webMAN).
 * 11-28 (mod28): the app's own lists as well (face_games_from_lists); a game webMAN cannot start goes to the app.
 * 11-29 (mod31): a PSP game in the app's lists goes to the app even when webMAN lists the same file. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"
#include "gfx.h"
#include "games.h"
#include "screens.h"
#include "check.h"
#include "setup.h"
#include "face_shim.h"

u32 *fb;
game_t games[N_PLAT][MAX_GAMES];
int n_games[N_PLAT];
int card_state;
u64 card_dev;
int card_bad_slot = -1;
int card_read_mask;
check_t chk;
setup_t su;

/* webMAN's list: records of FACE_SL_REC bytes (webMAN-MOD include/scan/games_slaunch.h, as read by the face since
 * mod17): byte 0 the type (1 PS1, 2 PS2, 3 PS3, 4 PSP), 1..11 the title ID, 11 where the path starts in the text, 16..
 * the text (the name, then the path "/mount_ps3/dev_..."), the last byte 0 */
#define SL_PATH_POS	11
#define SL_TEXT		16

static const int plat_of_type[5] = { -1, P_PS1, P_PS2, P_PS3, P_PSP };

/* where (games.h) of a webMAN path "/dev_hdd0/...", "/dev_usb003/...", ... */
static int where_of(const char *p)
{
	if (!strncmp(p, "/dev_hdd0/", 10))
		return 2;
	if (!strncmp(p, "/dev_usb00", 10) && p[10] >= '0' && p[10] <= '7')
		return 3 + (p[10] - '0');
	if (!strncmp(p, "/dev_sd/", 8))
		return 0;
	if (!strncmp(p, "/dev_ms/", 8))
		return WHERE_MS;
	if (!strncmp(p, "/dev_cf/", 8))
		return WHERE_CF;
	if (!strncmp(p, "/dev_bdvd", 9))
		return WHERE_DISC;
	return 2;
}

/* The title ID as Prism's art file keeps it: PS1 / PS2 IDs as SYSTEM.CNF writes them ("SCUS_941.63"), webMAN keeps
 * them without the marks ("SCUS94163"); PS3 / PSP IDs are the same in both */
static void art_id(char *out, const unsigned char *r, int plat)
{
	char raw[12];
	int i, n;

	for (n = 0; n < 11 && r[1 + n] && r[1 + n] != ' '; n++)
		raw[n] = (char)r[1 + n];
	raw[n] = 0;
	if ((plat == P_PS1 || plat == P_PS2) && n == 9) {
		for (i = 0; i < 4; i++)
			out[i] = raw[i];
		out[4] = '_';
		out[5] = raw[4]; out[6] = raw[5]; out[7] = raw[6];
		out[8] = '.';
		out[9] = raw[7]; out[10] = raw[8];
		out[11] = 0;
	} else {
		strcpy(out, raw);
	}
}

static int ends_ci(const char *s, const char *e)
{
	size_t n = strlen(s), m = strlen(e), i;

	if (m > n)
		return 0;
	for (i = 0; i < m; i++) {
		char a = s[n - m + i], b = e[i];

		if (a >= 'A' && a <= 'Z')
			a = (char)(a - 'A' + 'a');
		if (a != b)
			return 0;
	}
	return 1;
}

static int hexv(char c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* webMAN writes a game's FILE name URL-encoded in its list (webMAN-MOD include/scan/games_slaunch.h add_slaunch_entry
 * calls include/init/html.h urlenc_ex with gurl false): a space as '+'; bytes above 0x7F and ' " % & + # as %XX; the
 * folder part of the path as it is. Read off the console 2026-11-27: "/mount_ps3/dev_hdd0/PS2ISO/Crazy+Taxi+(USA).bin",
 * while the app's played file says "Crazy Taxi (USA).bin". */
static void url_decode(char *dst, unsigned n, const char *src)
{
	unsigned j = 0;

	while (*src && j + 1 < n) {
		if (*src == '+') {
			dst[j++] = ' ';
			src++;
		} else if (*src == '%' && hexv(src[1]) >= 0 && hexv(src[2]) >= 0) {
			dst[j++] = (char)(hexv(src[1]) * 16 + hexv(src[2]));
			src += 3;
		} else {
			dst[j++] = *src++;
		}
	}
	dst[j] = 0;
}

/* The name the app itself gives a game (lr/app/src/games.c), because its played file (LAST PLAYED, "played N times")
 * knows games by that name: an image file is named by its file (scan_dir, scan_fs_ps2; a split "x.iso.0" without the
 * ".0"), a PSP .iso by its PARAM.SFO TITLE (psp_info, kind 3) and a folder game by its TITLE (scan_folders). webMAN's
 * own name is its TITLE in both of those cases. 11-27: the face had used webMAN's name for every game, and LAST
 * PLAYED stayed empty on the console (mod26). The file's name is webMAN's, decoded (url_decode); g->path keeps
 * webMAN's form, because it goes back to webMAN (/play.ps3). */
static void app_name(game_t *g, const char *text, int pp, int p)
{
	const char *file = strrchr(g->path, '/');
	int i, image;

	file = file ? file + 1 : g->path;
	image = ends_ci(file, ".iso") || ends_ci(file, ".iso.0") || ends_ci(file, ".bin") || ends_ci(file, ".img")
	        || ends_ci(file, ".cso");
	if (image && !(p == P_PSP && ends_ci(file, ".iso"))) {
		url_decode(g->name, sizeof g->name, file);
		if (ends_ci(g->name, ".0"))
			g->name[strlen(g->name) - 2] = 0;
		return;
	}
	for (i = 0; i < (int)sizeof g->name - 1 && i < pp && text[i]; i++)
		g->name[i] = text[i];
	g->name[i] = 0;
	if (p == P_PSP)
		g->kind = 3;		/* a title, not a file name (psp_info) */
}

int face_games_from_slist(const unsigned char *recs, int count)
{
	int k, p, total = 0;

	for (p = 0; p < N_PLAT; p++)
		n_games[p] = 0;
	for (k = 0; k < count; k++) {
		const unsigned char *r = recs + k * FACE_SL_REC;
		int type = r[0], pp = r[SL_PATH_POS];
		const char *text = (const char *)r + SL_TEXT, *path = text + pp;
		game_t *g;

		if (type < 1 || type > 4 || pp == 0 || pp >= FACE_SL_REC - SL_TEXT - 16 || r[FACE_SL_REC - 1] != 0)
			continue;
		if (strncmp(path, "/mount_ps3/dev_", 15) && strncmp(path, "/mount.ps3/dev_", 15))
			continue;
		p = plat_of_type[type];
		if (n_games[p] >= MAX_GAMES)
			continue;
		g = &games[p][n_games[p]++];
		memset(g, 0, sizeof *g);
		snprintf(g->path, sizeof g->path, "%s", path + 10);	/* "/dev_hdd0/...": what /play.ps3 takes after it */
		app_name(g, text, pp, p);
		art_id(g->id, r, p);
		g->where = (u8)where_of(g->path);
		total++;
	}
	ui_prepare();		/* the app's own: titles and covers from the art file, letters, A-Z */
	return total;
}

/* 11-28 (Bananafuzzbuddy: the face "says there are no PS3 games though and only 1 ps1 game"). webMAN's list has only what GameOS
 * can see: no card read raw, no exFAT volume. The app writes its own lists after every scan (games.c GAMES_LIST):
 *     PRISMGAMES1<TAB><version>
 *     G<TAB>plat<TAB>kind<TAB>where<TAB>slot<TAB>exfat<TAB>size<TAB>id<TAB>name<TAB>path
 * Fields are read exactly: a line with too few or too many of them, a number with anything but digits, or a text too
 * long for its game_t field is left out. */
#define LIST_FIELDS	10

/* a decimal field into *v; 0 if it is empty or not all digits */
static int list_num(const char *s, unsigned n, unsigned long long *v)
{
	unsigned i;

	if (n == 0 || n > 19)
		return 0;
	*v = 0;
	for (i = 0; i < n; i++) {
		if (s[i] < '0' || s[i] > '9')
			return 0;
		*v = *v * 10 + (unsigned)(s[i] - '0');
	}
	return 1;
}

/* a text field into out (cap bytes with its 0); 0 if it does not fit */
static int list_text(char *out, unsigned cap, const char *s, unsigned n)
{
	if (n + 1 > cap)
		return 0;
	memcpy(out, s, n);
	out[n] = 0;
	return 1;
}

/* one line [s, e) (no line end) into *g and *plat; 0 if it is not a game line as games_list_write() writes it */
static int list_line(const char *s, const char *e, game_t *g, int *plat)
{
	const char *f[LIST_FIELDS];
	unsigned len[LIST_FIELDS], k = 0;
	unsigned long long v[6];
	const char *q = s;
	int i;

	while (k < LIST_FIELDS) {
		f[k] = q;
		while (q < e && *q != '\t')
			q++;
		len[k] = (unsigned)(q - f[k]);
		k++;
		if (q >= e)
			break;
		q++;			/* past the tab */
	}
	if (k != LIST_FIELDS || f[LIST_FIELDS - 1] + len[LIST_FIELDS - 1] != e)
		return 0;		/* too few fields, or a tab after the path */
	if (len[0] != 1 || f[0][0] != 'G')
		return 0;
	for (i = 0; i < 6; i++)
		if (!list_num(f[1 + i], len[1 + i], &v[i]))
			return 0;
	if (v[0] >= N_PLAT || v[1] > 255 || v[2] > 255 || v[3] > 255 || v[4] > 255 || len[9] == 0 || len[8] == 0)
		return 0;
	memset(g, 0, sizeof *g);
	if (!list_text(g->id, sizeof g->id, f[7], len[7]) || !list_text(g->name, sizeof g->name, f[8], len[8])
	    || !list_text(g->path, sizeof g->path, f[9], len[9]))
		return 0;
	*plat = (int)v[0];
	g->kind = (u8)v[1];
	g->where = (u8)v[2];
	g->slot = (u8)v[3];
	g->exfat = (u8)(v[4] & 1);
	g->size = v[5];
	return 1;
}

/* webMAN's record k as the face uses it (the checks of face_games_from_slist): its platform, its path after
   "/mount_ps3" (webMAN's form), and *g as face_games_from_slist makes it. -1 if the record is not one the face keeps. */
static int wm_game(const unsigned char *recs, int k, game_t *g)
{
	const unsigned char *r = recs + k * FACE_SL_REC;
	int type = r[0], pp = r[SL_PATH_POS], p;
	const char *text = (const char *)r + SL_TEXT, *path = text + pp;

	if (type < 1 || type > 4 || pp == 0 || pp >= FACE_SL_REC - SL_TEXT - 16 || r[FACE_SL_REC - 1] != 0)
		return -1;
	if (strncmp(path, "/mount_ps3/dev_", 15) && strncmp(path, "/mount.ps3/dev_", 15))
		return -1;
	p = plat_of_type[type];
	memset(g, 0, sizeof *g);
	snprintf(g->path, sizeof g->path, "%s", path + 10);
	app_name(g, text, pp, p);
	art_id(g->id, r, p);
	g->where = (u8)where_of(g->path);
	return p;
}

/* the next line end in [s, end), or NULL (minilibc has no memchr) */
static const char *next_nl(const char *s, const char *end)
{
	for (; s < end; s++)
		if (*s == '\n')
			return s;
	return NULL;
}

int face_games_from_lists(const char *list, long len, const unsigned char *recs, int count, unsigned *via)
{
	const char *s = list, *end = list + (len > 0 ? len : 0), *e;
	unsigned char *used = NULL;
	char (*dec)[208] = NULL;
	int *wplat = NULL;
	int k, p, i, total = 0;
	game_t w;

	*via = 0;
	if (!list || len < 12 || memcmp(list, "PRISMGAMES1\t", 12))
		return -1;
	if (count > 0) {
		used = (unsigned char *)calloc((size_t)count, 1);
		dec = (char (*)[208])malloc((size_t)count * sizeof *dec);
		wplat = (int *)malloc((size_t)count * sizeof *wplat);
		if (!used || !dec || !wplat)
			count = 0;		/* no room: every game of the app's goes through the app */
	}
	/* webMAN's paths as plain text, once: the app's path is the file's real name, webMAN's has '+' and %XX */
	for (k = 0; k < count; k++) {
		wplat[k] = wm_game(recs, k, &w);
		if (wplat[k] >= 0)
			url_decode(dec[k], sizeof dec[k], w.path);
	}
	for (p = 0; p < N_PLAT; p++)
		n_games[p] = 0;
	/* the app's games, past the header line */
	e = next_nl(s, end);
	s = e ? e + 1 : end;
	for (; s < end; s = e + 1) {
		const char *le;
		game_t *g;

		e = next_nl(s, end);
		if (!e)
			e = end;
		le = e > s && e[-1] == '\r' ? e - 1 : e;
		if (!list_line(s, le, &w, &p) || n_games[p] >= MAX_GAMES)
			continue;
		g = &games[p][n_games[p]++];
		*g = w;
		for (k = 0; k < count; k++)
			if (wplat[k] == p && !used[k] && !strcmp(dec[k], g->path))
				break;
		if (k < count)
			used[k] = 1;		/* webMAN has this very file: its copy is not added a second time */
		if (k < count && p != P_PSP) {
			const unsigned char *r = recs + k * FACE_SL_REC;

			/* webMAN starts it, by its own path */
			snprintf(g->path, sizeof g->path, "%s", (const char *)r + SL_TEXT + r[SL_PATH_POS] + 10);
		} else {
			/* a game webMAN does not list, or (mod31, 11-29) a PSP game even where webMAN lists the same file: the
			   app starts it, by the app's path. webMAN knows only Sony's PSP launchers; the app starts a PSP game
			   with PPSSPP or a launcher, as its own table says (lr/app launch.c psp_table_write). On the console
			   mod30 sent Spider-Man 3 to webMAN's /play.ps3 twice, and nothing started. */
			g->exfat |= FACE_VIA_APP;
			(*via)++;
		}
		total++;
	}
	/* webMAN's games the app does not have (by name: a card game's webMAN shortcut is the same game) */
	for (k = 0; k < count; k++) {
		if (wplat[k] < 0 || used[k])
			continue;
		p = wm_game(recs, k, &w);
		for (i = 0; i < n_games[p]; i++)
			if (!strcmp(games[p][i].name, w.name))
				break;
		if (i < n_games[p] || n_games[p] >= MAX_GAMES)
			continue;
		games[p][n_games[p]++] = w;
		total++;
	}
	ui_prepare();
	return total;
}

const char *where_name(int w)
{
	static const char *const n[] = { "SD", "SD", "HDD", "USB 0", "USB 1", "USB 2", "USB 3", "USB 4", "USB 5", "USB 6", "USB 7",
	                                 "DISC", "MS", "CF" };

	return w >= 0 && w < 14 ? n[w] : "?";
}

const char *game_where_name(const game_t *g)
{
	return where_name(g->where);
}

const char *slot_name(int s)
{
	static const char *const nm[3] = { "Memory Stick", "SD", "CompactFlash" };

	return s >= 0 && s < 3 ? nm[s] : "card";
}

/* every game in the face starts through webMAN, as the face always has: no PS2 setup question */
int ps2_ready(char *why, int n)
{
	(void)why; (void)n;
	return 1;
}

int psp_launchers_installed(void) { return 0; }
int psp_launcher_for(const void *g) { (void)g; return 0; }
int wm_shortcut_has(const void *g) { (void)g; return 0; }

/* 1.00: the app's loading-screen ticker (app/src/busy.c, a thread of its own) is not in the face: progress() there
 * draws once per call, as before */
void busy_save(const void *g, const char *head, const char *title, float done, const char *what)
{
	(void)g; (void)head; (void)title; (void)done; (void)what;
}
void busy_lend(void) {}

/* Settings and the memory cards: not in the face yet */
void settings_open(void) {}
void settings_draw(void) {}
int settings_pad(unsigned pressed) { (void)pressed; return -1; }
unsigned settings_nav_sig(void) { return 0; }
void mc_open(void) {}
void mc_draw(void) {}
int mc_pad(unsigned pressed) { (void)pressed; return 1; }
unsigned mc_nav_sig(void) { return 0; }
