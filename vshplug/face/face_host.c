/* PC build of the face's drawing path (PLAN_APP_LOOK.md phase 2): the app's own screens (lr/app/src, unchanged) fed
 * from a webMAN list through face_shim.c, the font atlas from font_cov.bin (tools/font_split.py), the canvas scaled to
 * the XMB's 1920 x 1080 by face_scale.c. Writes PPMs of the canvas and of the screen.
 *   face_host <slist.bin> <art file> <font_cov.bin> <out dir> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "games.h"
#include "screens.h"
#include "played.h"
#include "face_shim.h"
#include "face_scale.h"
#include "face_bar.h"	/* mod28: the XMB bar (FACE_BAR=<xmb_bar.bin>) */

const unsigned char *face_font_cov;
static const char *outdir;
static unsigned screen_buf[FACE_SW * FACE_SH];

void gfx_present(void) {}

static void *slurp(const char *path, long *len)
{
	FILE *f = fopen(path, "rb");
	void *p;

	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	*len = ftell(f);
	fseek(f, 0, SEEK_SET);
	p = malloc(*len ? *len : 1);
	if (fread(p, 1, *len, f) != (size_t)*len) {
		free(p);
		p = NULL;
	}
	fclose(f);
	return p;
}

static void ppm(const char *name, const unsigned *px, int w, int h, int pitch_px)
{
	char p[600];
	FILE *f;
	int x, y;

	snprintf(p, sizeof p, "%s/%s.ppm", outdir, name);
	f = fopen(p, "wb");
	fprintf(f, "P6\n%d %d\n255\n", w, h);
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++) {
			unsigned v = px[y * pitch_px + x];
			unsigned char c[3] = { (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v };

			fwrite(c, 1, 3, f);
		}
	fclose(f);
}

/* the canvas as the PS3 build writes it (mod26's CANVAS_PATH): 0xAARRGGBB words, big-endian */
static void raw(const char *name)
{
	char p[600];
	FILE *f;
	int i;

	snprintf(p, sizeof p, "%s/%s.raw", outdir, name);
	f = fopen(p, "wb");
	for (i = 0; i < FACE_CW * FACE_CH; i++) {
		unsigned char be[4] = { (unsigned char)(fb[i] >> 24), (unsigned char)(fb[i] >> 16), (unsigned char)(fb[i] >> 8), (unsigned char)fb[i] };

		fwrite(be, 1, 4, f);
	}
	fclose(f);
}

static void shot(const char *name, unsigned at_frame)
{
	char n2[80];

	frame = at_frame;
	ui_draw();
	face_bar_draw();	/* nothing unless a pack was loaded (FACE_BAR) */
	raw(name);
	ppm(name, fb, FACE_CW, FACE_CH, FACE_CW);
	face_scale(fb, screen_buf, FACE_SW * 4);
	snprintf(n2, sizeof n2, "%s_1080", name);
	ppm(n2, screen_buf, FACE_SW, FACE_SH, FACE_SW);
}

int main(int argc, char **argv)
{
	long n_sl = 0, n_font = 0;
	unsigned char *sl;
	int kept;

	if (argc != 5) {
		fprintf(stderr, "usage: face_host <slist.bin> <art file> <font_cov.bin> <out dir>\n");
		return 2;
	}
	outdir = argv[4];
	sl = slurp(argv[1], &n_sl);
	face_font_cov = slurp(argv[3], &n_font);
	if (!sl || !face_font_cov || n_font != 1024 * 512) {
		fprintf(stderr, "face_host: cannot read %s or %s (font %ld bytes)\n", argv[1], argv[3], n_font);
		return 1;
	}
	fb = calloc(FACE_CW * FACE_CH, 4);
	printf("art records: %d\n", art_load_from(argv[2]));
	played_file("/nonexistent/played.txt");
	played_load();
	kept = face_games_from_slist(sl, (int)(n_sl / FACE_SL_REC));
	printf("webMAN records %ld, games kept %d (PS1 %d, PS2 %d, PS3 %d, PSP %d)\n", n_sl / FACE_SL_REC, kept,
	       n_games[P_PS1], n_games[P_PS2], n_games[P_PS3], n_games[P_PSP]);

	if (getenv("FACE_TILES"))		/* 11-28: mod28's HOME (face_app_tiles 4) */
		ui_home_tiles = atoi(getenv("FACE_TILES"));
	if (getenv("FACE_BACKDROP"))		/* 11-28: mod30's backdrop, redrawn every N 1/60 s */
		ui_backdrop_every = atoi(getenv("FACE_BACKDROP"));
	if (getenv("FACE_STARTING"))		/* 11-28: mod30's last frame (face_app_starting draws exactly this) */
	{
		frame = 50;
		progress_draw(NULL, "STARTING", getenv("FACE_STARTING"), 0.1f, "One moment");
		raw("s01_starting");
		ppm("s01_starting", fb, FACE_CW, FACE_CH, FACE_CW);
		face_scale(fb, screen_buf, FACE_SW * 4);
		ppm("s01_starting_1080", screen_buf, FACE_SW, FACE_SH, FACE_SW);
	}
	ui_home_go(1);
	shot("f01_home", 120);
	ui_pad(PAD_CROSS, 0);			/* PS2 */
	shot("f02_ps2_games", 300);
	ui_pad(PAD_RIGHT, 0);
	shot("f03_ps2_next", 420);
	ui_pad(PAD_CIRCLE, 0);
	ui_home_go(3);				/* PS3 */
	ui_pad(PAD_CROSS, 0);
	shot("f04_ps3_games", 600);
	ui_pad(PAD_CIRCLE, 0);
	ui_home_go(0);				/* PS1 */
	ui_pad(PAD_CROSS, 0);
	shot("f05_ps1_games", 700);
	if (getenv("FACE_BAR"))
	{
		/* mod28: the bar, as the face passes the pad (face_bar_pad first, the app only when the bar leaves it) */
		static const unsigned walk[][2] = {
			{ 0, 0 }, { PAD_UP, 1 }, { PAD_LEFT, 0 }, { PAD_LEFT, 0 }, { PAD_LEFT, 0 }, { PAD_LEFT, 0 }, { PAD_LEFT, 2 },
			{ PAD_CROSS, 3 }, { PAD_RIGHT, 0 }, { PAD_RIGHT, 0 }, { PAD_RIGHT, 0 }, { PAD_RIGHT, 0 }, { PAD_RIGHT, 0 },
			{ PAD_RIGHT, 0 }, { PAD_RIGHT, 0 }, { PAD_RIGHT, 0 }, { PAD_RIGHT, 0 }, { PAD_RIGHT, 0 }, { PAD_RIGHT, 4 },
			{ PAD_CIRCLE, 0 }, { PAD_RIGHT, 0 }, { PAD_RIGHT, 0 }, { PAD_RIGHT, 0 }, { PAD_RIGHT, 0 }, { PAD_RIGHT, 0 },
			{ PAD_RIGHT, 0 }, { PAD_CROSS, 5 }, { PAD_RIGHT, 6 }, { PAD_DOWN, 7 },
		};
		const char *cat, *seg, *key;
		unsigned k, f = 1000;
		char nm[40];
		int r = face_bar_load(getenv("FACE_BAR"));

		printf("bar pack: %d categories\n", r);
		ui_pad(PAD_CIRCLE, 0);
		ui_home_go(1);
		for (k = 0; k < sizeof walk / sizeof walk[0]; k++)
		{
			if (walk[k][0] && face_bar_pad(walk[k][0]) == FACE_BAR_NOT_MINE)
				ui_pad(walk[k][0], 0);
			f += 20;
			if (walk[k][1])
			{
				unsigned s;

				for (s = 0; s < 12; s++)	/* the strip eases to its place */
					face_bar_draw();
				snprintf(nm, sizeof nm, "b%02u_bar", walk[k][1]);
				shot(nm, f);
				face_bar_chosen(&cat, &seg, &key);
				printf("%s: focus %d, Cross would open category %s segment %s item %s\n", nm, face_bar_focus(), cat, seg, key);
			}
		}
	}
	return 0;
}
