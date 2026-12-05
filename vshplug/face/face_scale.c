/* The app's 1280 x 720 canvas onto the XMB's 1920 x 1080 screen buffer, x1.5 (PLAN_APP_LOOK.md). Every 2 x 2 canvas
 * pixels become 3 x 3 screen pixels: the corners are the canvas pixels, the middles their averages (the middle of the
 * middle, the average of the four). Rows of the screen are `pitch` bytes apart. Pixels are 0xAARRGGBB in both (the
 * canvas as ui.c writes it, the screen as the XMB's buffer holds it); the screen gets alpha 0xFF.
 *
 * 11-28 (Bananafuzzbuddy: "a little laggy"; the scale was 16.4 ms of a 52 ms frame on the console): the same pixels, written
 * differently. Before, each step stored one 32-bit word into each of the three screen rows in turn; now each screen row
 * is written start to end, two pixels a 64-bit store (the buffer is the RSX's memory: long runs of wide stores are its
 * best case). Pixel for pixel the same as before (scratchpad prototype face_scale2.c, random canvases, 2026-11-28). */
#include "face_scale.h"

typedef unsigned long long u64s;

/* two screen pixels, the first at the lower address, in one 64-bit word (the PPU is big-endian, the PC is not) */
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define PAIR(f, s) ((u64s)((s) | 0xFF000000u) << 32 | ((f) | 0xFF000000u))
#else
#define PAIR(f, s) ((u64s)((f) | 0xFF000000u) << 32 | ((s) | 0xFF000000u))
#endif

static inline unsigned avg(unsigned a, unsigned b)
{
	return ((a & 0xFEFEFEFEu) >> 1) + ((b & 0xFEFEFEFEu) >> 1);
}

void face_scale(const unsigned *canvas, unsigned *screen, unsigned pitch)
{
	unsigned y, x;

	for (y = 0; y < FACE_CH; y += 2) {
		const unsigned *s0 = canvas + y * FACE_CW, *s1 = s0 + FACE_CW;
		u64s *d0 = (u64s *)((char *)screen + (y / 2 * 3) * pitch);
		u64s *d1 = (u64s *)((char *)d0 + pitch);
		u64s *d2 = (u64s *)((char *)d1 + pitch);

		/* four canvas pixels a step = six screen pixels = three 64-bit words of each row */
		for (x = 0; x < FACE_CW; x += 4) {				/* the top row: the canvas row itself */
			unsigned a = s0[x], b = s0[x + 1], a2 = s0[x + 2], b2 = s0[x + 3], o = x / 4 * 3;

			d0[o] = PAIR(a, avg(a, b));
			d0[o + 1] = PAIR(b, a2);
			d0[o + 2] = PAIR(avg(a2, b2), b2);
		}
		for (x = 0; x < FACE_CW; x += 4) {				/* the middle row: averages of the two */
			unsigned a = s0[x], b = s0[x + 1], c = s1[x], d = s1[x + 1];
			unsigned a2 = s0[x + 2], b2 = s0[x + 3], c2 = s1[x + 2], dd = s1[x + 3], o = x / 4 * 3;

			d1[o] = PAIR(avg(a, c), avg(avg(a, b), avg(c, d)));
			d1[o + 1] = PAIR(avg(b, d), avg(a2, c2));
			d1[o + 2] = PAIR(avg(avg(a2, b2), avg(c2, dd)), avg(b2, dd));
		}
		for (x = 0; x < FACE_CW; x += 4) {				/* the bottom row: the next canvas row */
			unsigned c = s1[x], d = s1[x + 1], c2 = s1[x + 2], dd = s1[x + 3], o = x / 4 * 3;

			d2[o] = PAIR(c, avg(c, d));
			d2[o + 1] = PAIR(d, c2);
			d2[o + 2] = PAIR(avg(c2, dd), dd);
		}
	}
}
