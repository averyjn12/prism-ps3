/* The bridge between the face (src/mod27.c, which speaks src/pad.h's cellPad bits and never includes the app's
 * headers) and the Prism app's screens (lr/app/src, unchanged, which have their own PAD_* in screens.h).
 * PLAN_APP_LOOK.md phase 3. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"
#include "gfx.h"
#include "games.h"
#include "screens.h"
#include "played.h"
#include "face_shim.h"
#include "face_scale.h"
#include "minilibc.h"
#include "face_reset.h"
#include "face_app.h"

const unsigned char *face_font_cov;	/* NOT in src/mod27.ld's group: face_app_close() clears it itself */
void (*face_app_overlay)(void);		/* mod28's bar (face_bar_draw); set by the module, never by the app */
/* 11-28 (face_app.h): NOT in the reset group either; the module sets the first three before every open */
const char *face_app_list;
int face_app_tiles;
unsigned long long (*face_app_clock)(void);
int face_app_list_n = -1;
unsigned face_app_via_n;
int face_app_backdrop;		/* mod30: screens.c's ui_backdrop_every (0: the app's own, every frame) */
unsigned long long face_app_t_ui, face_app_t_bar, face_app_t_scale;
/* mod32 (face_app.h): NOT in the reset group either (the module reads the totals after the face's last frame) */
int face_app_parts, face_app_fast;
unsigned long long face_app_part_t[FACE_PARTS], face_app_part_n[FACE_PARTS], face_app_part_px[FACE_PARTS];
typedef char face_parts_are_ui_parts[FACE_PARTS == UI_PARTS && FACE_PART_RECT == UI_P_RECT && FACE_PART_TRI == UI_P_TRI
                                     && FACE_PART_TEX == UI_P_TEX && FACE_PART_TEXT == UI_P_TEXT && FACE_PART_CLEAR == UI_P_CLEAR
                                     && FACE_PART_BGCOPY == UI_P_BGCOPY && FACE_PART_BGFULL == UI_P_BGFULL ? 1 : -1];
void gfx_present(void) {}

/* the app's lists file, whole, into the heap; its length in *len, or NULL */
static char *read_whole(const char *path, long *len)
{
	char *b = NULL;
	FILE *f = fopen(path, "rb");

	*len = 0;
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	*len = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (*len > 0 && *len < 4L * 1024 * 1024)
		b = (char *)malloc((size_t)*len);
	if (b && fread(b, 1, (size_t)*len, f) != (size_t)*len)
		b = NULL;
	fclose(f);
	return b;
}

int face_app_open(void *mem, unsigned long size, const char *font_path, const char *slist_path, unsigned *v)
{
	unsigned char *font, *sl = NULL;
	long len;
	FILE *f;

	face_app_list_n = -1;
	face_app_via_n = 0;
	face_app_t_ui = face_app_t_bar = face_app_t_scale = 0;
	memset(face_app_part_t, 0, sizeof face_app_part_t);
	memset(face_app_part_n, 0, sizeof face_app_part_n);
	memset(face_app_part_px, 0, sizeof face_app_part_px);
	/* mod32: ui.c's switches and screens.c's clock are in the reset group's .bss: 0 (the app's own) again at every close */
	ui_fast = face_app_fast ? 1 : 0;
	if (face_app_parts && face_app_clock) {
		ui_clock = face_app_clock;
		ui_parts = 1;
	}

	v[0] = v[1] = v[2] = v[3] = 0;
	face_heap_set(mem, size);
	font = (unsigned char *)malloc(FACE_FONT_BYTES);
	if (!font)
		return FACE_OPEN_MEMORY;
	f = fopen(font_path, "rb");
	if (!f)
		return FACE_OPEN_FONT;
	v[0] = (unsigned)fread(font, 1, FACE_FONT_BYTES, f);
	fclose(f);
	if (v[0] != FACE_FONT_BYTES)
		return FACE_OPEN_FONT;
	face_font_cov = font;
	v[1] = (unsigned)art_load();
	played_load();
	f = fopen(slist_path, "rb");
	if (f) {
		fseek(f, 0, SEEK_END);
		len = ftell(f);
		fseek(f, 0, SEEK_SET);
		sl = len > 0 ? (unsigned char *)malloc((size_t)len) : NULL;
		if (sl && fread(sl, 1, (size_t)len, f) == (size_t)len)
			v[2] = (unsigned)(len / FACE_SL_REC);
		fclose(f);
	}
	if (face_app_list) {
		long ll;
		char *list = read_whole(face_app_list, &ll);

		if (list)
			face_app_list_n = face_games_from_lists(list, ll, sl ? sl : (const unsigned char *)"", (int)v[2],
			                                        &face_app_via_n);
		if (list)
			free(list);
	}
	if (face_app_list_n >= 0)
		v[3] = (unsigned)face_app_list_n;
	else
		v[3] = (unsigned)face_games_from_slist(sl ? sl : (const unsigned char *)"", (int)v[2]);
	if (sl)
		free(sl);
	fb = (u32 *)malloc(CW * CH * 4);
	if (!fb)
		return FACE_OPEN_MEMORY;
	if (face_app_tiles)
		ui_home_tiles = face_app_tiles;	/* screens.c's: back to the app's 6 at every close (face_reset) */
	if (face_app_backdrop)
		ui_backdrop_every = face_app_backdrop;	/* screens.c's too: back to 1 at every close */
	ui_home_go(1);
	return 0;
}

/* mod30 (11-28, Bananafuzzbuddy: "seamless almost like I was already in the app"): the face's last frame for the game Cross chose:
   the app's own loading screen, "STARTING" <the name the lists show> "One moment", exactly what the app draws first when
   it starts from the face (lr/app main.c, the request's fourth line). Its name into name (n bytes). 0, or -1 */
int face_app_starting(char *name, unsigned n, unsigned *screen, unsigned pitch, unsigned w, unsigned h)
{
	const game_t *g = (const game_t *)ui_chosen();
	unsigned y, x;

	if (!g || n == 0 || !((w == FACE_SW && h == FACE_SH) || (w == FACE_CW && h == FACE_CH)))
		return -1;
	snprintf(name, n, "%s", g->shown);
	progress_draw(NULL, "STARTING", name, 0.1f, "One moment");
	if (w == FACE_SW)
		face_scale(fb, screen, pitch);
	else
		for (y = 0; y < FACE_CH; y++)
			for (x = 0; x < FACE_CW; x++)
				((unsigned *)((char *)screen + y * pitch))[x] = fb[y * FACE_CW + x] | 0xFF000000u;
	return 0;
}

/* The app's answers the face cannot carry out yet say so on the app's own note line (ui_say) instead. MEMORY CARD and
   SETTINGS (their screens are not in the face: face_shim.c stubs them) go back to HOME at once. */
#ifdef FACE_DISC
/* mod36: screens.c's face-only block (FACE_DISC): the disc's tile, and the answer for Cross on it */
extern const int ui_do_disc;
void ui_disc_set(int kind, const char *id, const char *title);

void face_app_disc(int kind, const char *id, const char *title)
{
	ui_disc_set(kind, id, title);
}
#endif

int face_app_pad(unsigned pressed, unsigned held)
{
	int r = ui_pad(pressed, held);

#ifdef FACE_DISC
	if (r == ui_do_disc)
		return FACE_DO_DISC;	/* mod36: the module starts it (the XMB's own disc item, once the face has closed) */
#endif
	if (screen == SCR_MC || screen == SCR_SETTINGS) {
		screen = SCR_HOME;
		ui_say("Memory Card and Settings are in the Prism app.");
		return FACE_DO_NOTHING;
	}
	if (r == DO_START)
		return FACE_DO_START;
	if (r == DO_QUIT)
		return FACE_DO_QUIT;
	if (r != DO_NOTHING)
		ui_say("That is in the Prism app.");
	return FACE_DO_NOTHING;
}

void face_app_say(const char *s)
{
	ui_say(s);
}

int face_app_draw(unsigned frame_no, unsigned *screen, unsigned pitch, unsigned w, unsigned h)
{
	unsigned y, x;

	if (!((w == FACE_SW && h == FACE_SH) || (w == FACE_CW && h == FACE_CH)))
		return -1;
	frame = frame_no;
	{
		/* 11-28 (Bananafuzzbuddy: "a little laggy"): where a frame's time goes, for the module's log */
		unsigned long long t0, t1, t2, t3;
		int k;

		if (ui_parts) {				/* mod32: this frame's ui_draw alone (not the bar's drawing after it) */
			memset(ui_part_t, 0, sizeof ui_part_t);
			memset(ui_part_n, 0, sizeof ui_part_n);
			memset(ui_part_px, 0, sizeof ui_part_px);
		}
		t0 = face_app_clock ? face_app_clock() : 0;
		ui_draw();
		t1 = face_app_clock ? face_app_clock() : 0;
		if (ui_parts)
			for (k = 0; k < FACE_PARTS; k++) {
				face_app_part_t[k] += ui_part_t[k];
				face_app_part_n[k] += ui_part_n[k];
				face_app_part_px[k] += ui_part_px[k];
			}
		if (face_app_overlay)
			face_app_overlay();
		t2 = face_app_clock ? face_app_clock() : 0;
		if (w == FACE_SW)
			face_scale(fb, screen, pitch);
		else
			for (y = 0; y < FACE_CH; y++)
				for (x = 0; x < FACE_CW; x++)
					((unsigned *)((char *)screen + y * pitch))[x] = fb[y * FACE_CW + x] | 0xFF000000u;
		t3 = face_app_clock ? face_app_clock() : 0;
		face_app_t_ui += t1 - t0;
		face_app_t_bar += t2 - t1;
		face_app_t_scale += t3 - t2;
	}
	return 0;
}

int face_app_chosen(char *path, unsigned n, unsigned *type)
{
	static const unsigned type_of_plat[N_PLAT] = { 1, 2, 3, 4 };	/* P_PS1 .. P_PSP -> webMAN's 1 PS1 2 PS2 3 PS3 4 PSP */
	const game_t *g = (const game_t *)ui_chosen();
	int p;

	if (!g || n == 0)
		return -1;
	snprintf(path, n, "%s", g->path);
	*type = 0;
	for (p = 0; p < N_PLAT; p++)
		if (g >= games[p] && g < games[p] + n_games[p]) {
			if (g->exfat & FACE_VIA_APP) {
				*type = FACE_TYPE_APP | (unsigned)p;	/* the app starts it, and counts it then */
				continue;
			}
			*type = type_of_plat[p];
			played_mark(p, g->name, 0);	/* LAST PLAYED, as the app does on a start (the clock: 0 = not known) */
		}
	return 0;
}

/* mod34: the face's heap at its top (face/minilibc.c face_heap_used), for the module's log */
unsigned long face_app_heap_used(void)
{
	return (unsigned long)face_heap_used();
}

void face_app_close(void)
{
	face_font_cov = NULL;
	face_reset_restore();		/* fb, games, the heap, the app's own pointers: back to load time */
}

#ifdef FACE_COVER
/* mod38 (2026-12-03): the launch cover's second display buffer gets exactly the pixels of the first: the canvas as the last
   face_app_draw / face_app_starting left it, scaled again (not drawn again: the backdrop moves with the clock). */
int face_app_rescale(unsigned *screen, unsigned pitch, unsigned w, unsigned h)
{
	unsigned y, x;

	if (!fb || !((w == FACE_SW && h == FACE_SH) || (w == FACE_CW && h == FACE_CH)))
		return -1;
	if (w == FACE_SW)
		face_scale(fb, screen, pitch);
	else
		for (y = 0; y < FACE_CH; y++)
			for (x = 0; x < FACE_CW; x++)
				((unsigned *)((char *)screen + y * pitch))[x] = fb[y * FACE_CW + x] | 0xFF000000u;
	return 0;
}
#endif
