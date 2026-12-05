#ifndef PRISM_FACE_APP_H
#define PRISM_FACE_APP_H
/* src/mod27.c's only view of the app's screens (face/face_app.c). No app header comes through here. */
#define FACE_FONT_BYTES		524288
#define FACE_OPEN_MEMORY	1	/* the borrowed block was too small */
#define FACE_OPEN_FONT		2	/* the font atlas file is missing or short */
#define FACE_DO_NOTHING		0
#define FACE_DO_START		1	/* Cross on a game: face_app_chosen() says which */
#define FACE_DO_QUIT		2	/* Circle on HOME (the app's "Quit"): back to the XMB */

/* the app over the borrowed block [mem, mem + size): its font, Prism's art and played files, webMAN's list. 0, or
   FACE_OPEN_*. v[4]: font bytes read, art records, webMAN records, games kept */
int face_app_open(void *mem, unsigned long size, const char *font_path, const char *slist_path, unsigned *v);
/* the app's own button bits (face_pad_app): FACE_DO_* */
int face_app_pad(unsigned pressed, unsigned held);
/* a line on the app's own note line (ui_say) */
void face_app_say(const char *s);
/* the app draws its screen at frame_no (1/60 s), scaled to the XMB's buffer (1920 x 1080; 1280 x 720 copied as it is).
   0, or -1 for another size (nothing drawn) */
int face_app_draw(unsigned frame_no, unsigned *screen, unsigned pitch, unsigned w, unsigned h);
/* mod28: drawn into the app's canvas after the app's own frame, before the scale (NULL: nothing; mod27) */
extern void (*face_app_overlay)(void);
/* 11-28, mod28 (each set by the module before every face_app_open; mod27 leaves them 0 and is as it was):
     face_app_list    the app's own lists (lr/app games.h GAMES_LIST): read with webMAN's, every game of the app's shown
     face_app_tiles   HOME's tiles: 4 = PS1 PS2 PSP PS3 (Bananafuzzbuddy 11-28: Memory Card and Settings are the app's); 0 = 6
     face_app_clock   a clock for the split of a frame's time (the module's time base); NULL = none
   and what face_app_open / face_app_draw leave for the module's log: */
extern const char *face_app_list;
extern int face_app_tiles;
extern unsigned long long (*face_app_clock)(void);
extern int face_app_list_n;			/* games from the app's lists, or -1: not read (no file, not the lists) */
extern unsigned face_app_via_n;			/* of them, the games only the app can start */
extern unsigned long long face_app_t_ui, face_app_t_bar, face_app_t_scale;	/* clock ticks, summed over frames */
/* the game Cross chose: its path for webMAN's /play.ps3 and webMAN's type (1 PS1 .. 4 PSP); counted in the app's
   played file. Or (mod28) a game only the app can start: FACE_TYPE_APP | the app's platform (0 PS1 1 PS2 2 PS3 3 PSP),
   its path the app's own, NOT counted (the app counts it when it starts it). 0, or -1 */
#define FACE_TYPE_APP	0x100u
int face_app_chosen(char *path, unsigned n, unsigned *type);
/* mod30: set before face_app_open: screens.c's ui_backdrop_every (the backdrop's motion redrawn once every that many
   1/60 s; 0 = the app's own, every frame). mod27 / mod28 leave it 0 */
extern int face_app_backdrop;
/* mod30: the last frame, after face_app_chosen: the app's loading screen "STARTING <name>" on the XMB's buffer; the
   chosen game's name (as the lists show it) into name. 0, or -1 */
int face_app_starting(char *name, unsigned n, unsigned *screen, unsigned pitch, unsigned w, unsigned h);
/* everything of the app's that points into the block back to load time (face_reset), the block forgotten */
void face_app_close(void);
#ifdef FACE_COVER
/* mod38 (2026-12-03, the launch cover; built only with FACE_COVER: src/mod38.cflags): the canvas as it stands (the last frame
   face_app_draw or face_app_starting made; nothing drawn again) scaled into another buffer, the same pixels. 0, or -1 */
int face_app_rescale(unsigned *screen, unsigned pitch, unsigned w, unsigned h);
#endif
/* mod32 (11-29, the lag probe): set before face_app_open (mod27 .. mod31 leave both 0 and are as they were):
     face_app_parts   1 = the app's drawing timed by part (ui.c's ui_parts, on face_app_clock): face_app_part_* below
     face_app_fast    1 = ui.c's bit-exact fast paths (ui_fast: the same pixels by other arithmetic); 0 = the old code
   and what face_app_open (zeroes) / face_app_draw (adds each frame's ui_draw) leave for the module's log, by part
   FACE_PART_*: clock ticks, top-level calls, pixels visited. A primitive another one calls counts in the outer one. */
#define FACE_PART_RECT		0	/* rect hgrad vgrad frame_rect, quad as a rectangle */
#define FACE_PART_TRI		1	/* tri line stroke, quad as two triangles (untextured) */
#define FACE_PART_TEX		2	/* sprite_tex (covers), tri_tex, blit_keyed */
#define FACE_PART_TEXT		3	/* text_ex text text_centre text_w fit */
#define FACE_PART_CLEAR		4	/* ui_clear */
#define FACE_PART_BGCOPY	5	/* the backdrop copied from its cache (screens.c, every > 1) */
#define FACE_PART_BGFULL	6	/* the backdrop drawn whole and cached (every > 1): its clear, quads, prisms in it */
#define FACE_PARTS		7
extern int face_app_parts, face_app_fast;
extern unsigned long long face_app_part_t[FACE_PARTS], face_app_part_n[FACE_PARTS], face_app_part_px[FACE_PARTS];
/* mod34: the face's heap at its top (bytes of the borrowed block in use; the heap only grows within a face) */
unsigned long face_app_heap_used(void);
/* mod36 (2026-12-01, built only with FACE_DISC: src/mod36.cflags): the disc in the drive as HOME's FIRST tile (screens.c's
   face-only block). face_app_disc: what the drive holds now (kind FACE_DISC_*; FACE_DISC_NONE: no tile); id = PS1 / PS2
   SYSTEM.CNF's serial or PS3 PARAM.SFO's TITLE_ID, title = PARAM.SFO's TITLE ("" = not read). Only with the app open.
   face_app_pad answers FACE_DO_DISC for Cross on the disc's tile. */
#define FACE_DO_DISC		3	/* Cross on the disc's tile (mod36) */
#define FACE_DISC_NONE		0
#define FACE_DISC_PS1		1
#define FACE_DISC_PS2		2
#define FACE_DISC_PS3		3
#define FACE_DISC_BD		4	/* a Blu-ray film (BDMV / BDAV) */
#define FACE_DISC_DVD		5	/* a DVD film (VIDEO_TS) */
#define FACE_DISC_AVCHD		6	/* an AVCHD disc */
void face_app_disc(int kind, const char *id, const char *title);
#endif
