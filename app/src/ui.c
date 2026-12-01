/* Software rasteriser for the launcher's primitives (see ui.h). Logical (PS2) coordinates are
 * mapped to the canvas by X = OX + x * S, Y = y * S. Pixels are covered when their centres are
 * inside; colours blend over the canvas with the GS's alpha (0x80 = opaque).
 *
 * 2026-11-29 (lr/vshplug mod32, the XMB face's lag probe; ui.h): two switches, both 0 in the app, which then draws
 * exactly as before:
 *   ui_parts  1 = each TOP-LEVEL primitive's time (ui_clock ticks), its calls and the pixels it visits are added to
 *             ui_part_t / ui_part_n / ui_part_px by kind (UI_P_*). A primitive that another one calls (quad -> crect,
 *             frame_rect -> rect, text_centre -> text_w + text_ex, the backdrop's redraw -> ui_clear, quad, tri) counts
 *             in the outer one only (part_depth). Off, it costs one test a call.
 *   ui_fast   1 = the "_x" code below: the same pixels by other arithmetic, each change proven exact on the PC
 *             (lr/vshplug tests/ui_fast_proof.c: floorf / ceilf over all 2^32 floats against face/minilibc.c's, the
 *             blend over every d, s, w, the cover filter's reordering; HANDOFF 2026-11-29 mod32). 0 = the code as it
 *             was: each rasteriser is ONE body compiled twice (FAST 0 / 1, always inlined), so the old path is the old
 *             code, not the new one with a test in it. */
#include <string.h>
#include <math.h>
#include "ui.h"
#include "gfx.h"
#include "font_ps3.h"

#if defined(UI_RSX) && (FONT_TEX_W != GX_FONT_W || FONT_TEX_H != GX_FONT_H)
#error "gfx.h GX_FONT_W / GX_FONT_H must be the font's FONT_TEX_W / FONT_TEX_H"
#endif

#define S	(720.0f / 448.0f)
#define OX	((1280.0f - 640.0f * S) / 2.0f)
#define XC(x)	(OX + (x) * S)
#define YC(y)	((y) * S)

static int clx0 = 0, clx1 = CW, cly0 = 0, cly1 = CH;

typedef struct { float r, g, b, a; } fcol;	/* r, g, b 0..255, a 0..256 weight */

static fcol fc(col_t c)
{
	fcol f;
	u32 a = c & 0xFF;

	f.r = (float)(c >> 24);
	f.g = (float)((c >> 16) & 0xFF);
	f.b = (float)((c >> 8) & 0xFF);
	f.a = a >= 0x80 ? 256.0f : (float)(a * 2);
	return f;
}

/* ---- 2026-11-29: the parts' clocks (ui_parts, above; ui.h) ---- */
int ui_parts, ui_fast;
u64 ui_part_t[UI_PARTS], ui_part_n[UI_PARTS], ui_part_px[UI_PARTS];
static int part_depth, part_kind;
static u64 part_t0;

/* 0: not counted (off, or no clock); 1: counted, and part_out(1) must follow on every way out */
static inline int part_in(int kind)
{
	if (!ui_parts || !ui_clock)
		return 0;
	if (part_depth++ == 0)
	{
		part_kind = kind;
		part_t0 = ui_clock();
	}
	return 1;
}

static inline void part_out(int in)
{
	if (in && --part_depth == 0)
	{
		ui_part_t[part_kind] += ui_clock() - part_t0;
		ui_part_n[part_kind]++;
	}
}

int ui_part_in(int kind)
{
	return part_in(kind);
}

void ui_part_out(int in)
{
	part_out(in);
}

/* pixels visited, for the part being timed (none while nothing is) */
#define PART_PX(n)	do { if (part_depth) ui_part_px[part_kind] += (u64)(n); } while (0)

#ifdef UI_RSX
/* ---- v0.67: the same shapes handed to the RSX (gfx.h). Same coordinates, same colours; the RSX
 * covers a pixel when its centre is inside, as the loops below do. What differs, on purpose: the
 * 3D icons' texels are smoothed (the CPU takes the nearest). ---- */

static gxv_t *g_plain(int n)
{
	static int font_sent;

	if (!font_sent)
	{
		gx_font(font_cov);
		font_sent = 1;
	}
	return gx_prims(NULL, 0, 0, n);
}

static inline void g_v(gxv_t *p, float X, float Y, fcol c)
{
	gx_put(p, X, Y, GX_WHITE_U, GX_WHITE_V, c.r * (1.0f / 255.0f), c.g * (1.0f / 255.0f), c.b * (1.0f / 255.0f), c.a * (1.0f / 256.0f));
}

static fcol mix(fcol a, fcol b, float t)
{
	fcol f;

	f.r = a.r + (b.r - a.r) * t; f.g = a.g + (b.g - a.g) * t; f.b = a.b + (b.b - a.b) * t; f.a = a.a + (b.a - a.a) * t;
	return f;
}

static int flat_plane(float a, float b, float c, float d)
{
	float e = a + d - b - c;

	return e > -0.01f && e < 0.01f;
}

static void g_crect(float X0, float Y0, float X1, float Y1, fcol tl, fcol tr, fcol bl, fcol br)
{
	gxv_t *p;

	if (X1 <= X0 || Y1 <= Y0)
		return;
	if (flat_plane(tl.r, tr.r, bl.r, br.r) && flat_plane(tl.g, tr.g, bl.g, br.g) && flat_plane(tl.b, tr.b, bl.b, br.b) && flat_plane(tl.a, tr.a, bl.a, br.a))
	{
		/* one colour, or a gradient along one direction: two triangles carry it exactly */
		p = g_plain(6);
		if (!p)
			return;
		g_v(p + 0, X0, Y0, tl); g_v(p + 1, X1, Y0, tr); g_v(p + 2, X0, Y1, bl);
		g_v(p + 3, X1, Y0, tr); g_v(p + 4, X1, Y1, br); g_v(p + 5, X0, Y1, bl);
		return;
	}
	{
		/* four unrelated corners (the backdrop's two soft lights): the CPU blends them bilinearly,
		 * which two triangles cannot; a 16 x 16 grid of them is within a 1/1000 of it */
		enum { N = 16 };
		int i, j;

		p = g_plain(N * N * 6);
		if (!p)
			return;
		for (j = 0; j < N; j++)
		{
			float t0 = (float)j / N, t1 = (float)(j + 1) / N, ya = Y0 + (Y1 - Y0) * t0, yb = Y0 + (Y1 - Y0) * t1;
			fcol l0 = mix(tl, bl, t0), r0 = mix(tr, br, t0), l1 = mix(tl, bl, t1), r1 = mix(tr, br, t1);

			for (i = 0; i < N; i++, p += 6)
			{
				float s0 = (float)i / N, s1 = (float)(i + 1) / N, xa = X0 + (X1 - X0) * s0, xb = X0 + (X1 - X0) * s1;
				fcol a = mix(l0, r0, s0), b = mix(l0, r0, s1), c = mix(l1, r1, s0), d = mix(l1, r1, s1);

				g_v(p + 0, xa, ya, a); g_v(p + 1, xb, ya, b); g_v(p + 2, xa, yb, c);
				g_v(p + 3, xb, ya, b); g_v(p + 4, xb, yb, d); g_v(p + 5, xa, yb, c);
			}
		}
	}
}

static const float *g_depth;	/* v0.72: the three depths of the triangle tri_tex_z is drawing, or NULL */

static void g_ctri(const float *X, const float *Y, const fcol *c, const tex_t *tex, const float *U, const float *V)
{
	gxv_t *p;
	int k;

	if (!tex)
	{
		p = g_plain(3);
		if (p)
			for (k = 0; k < 3; k++)
				g_v(p + k, X[k], Y[k], c[k]);
		return;
	}
	if (!tex->px)
		return;
	p = gx_prims(tex->px, tex->w, tex->h, 3);
	if (p)
		for (k = 0; k < 3; k++)	/* the colour modulates the texel, 0x80 = unchanged */
		{
			gx_put(p + k, X[k], Y[k], U[k], V[k], c[k].r * (1.0f / 128.0f), c[k].g * (1.0f / 128.0f), c[k].b * (1.0f / 128.0f), c[k].a * (1.0f / 256.0f));
			if (g_depth)
				gx_z(p + k, g_depth[k]);
		}
}
#endif

static inline void put(u32 *p, int r, int g, int b, int w)
{
	u32 d;
	int dr, dg, db;

	if (w <= 0)
		return;
	if (w >= 256)
	{
		*p = ((u32)r << 16) | ((u32)g << 8) | (u32)b;
		return;
	}
	d = *p;
	dr = (int)((d >> 16) & 0xFF);
	dg = (int)((d >> 8) & 0xFF);
	db = (int)(d & 0xFF);
	dr += ((r - dr) * w) >> 8;
	dg += ((g - dg) * w) >> 8;
	db += ((b - db) * w) >> 8;
	*p = ((u32)dr << 16) | ((u32)dg << 8) | (u32)db;
}

static int ci(float v)
{
	return (int)ceilf(v - 0.5f);
}

/* ---- 2026-11-29 (ui_fast): the same results by other arithmetic ---- */

/* face/minilibc.c's floorf / ceilf, bit for bit (+0 for -0 and for ceilf of -1 < x < 0, NaN as it came), without its
 * two float <-> integer conversions (each a store and a load on the PPU): for |x| < 2^23, x + 2^23 (or x - 2^23 for a
 * negative x) has no bits below the units, so adding and taking away 2^23 rounds x to a whole number exactly */
static inline float floorf_x(float x)
{
	float y;

	if (x >= 8388608.0f || x <= -8388608.0f || x != x)	/* already whole, or not a number */
		return x;
	y = x >= 0.0f ? (x + 8388608.0f) - 8388608.0f : (x - 8388608.0f) + 8388608.0f;
	return y > x ? y - 1.0f : y;
}

static inline float ceilf_x(float x)
{
	float y;

	if (x >= 8388608.0f || x <= -8388608.0f || x != x)
		return x;
	y = x >= 0.0f ? (x + 8388608.0f) - 8388608.0f : (x - 8388608.0f) + 8388608.0f;
	return y < x ? y + 1.0f : y;
}

/* face/minilibc.c's fminf / fmaxf, the same expressions, inlined (the face's are calls: -fno-builtin) */
static inline float fminf_x(float a, float b) { return a != a ? b : b != b ? a : a < b ? a : b; }
static inline float fmaxf_x(float a, float b) { return a != a ? b : b != b ? a : a > b ? a : b; }

/* put() in two multiplies: for d, s in 0..255 and w in 1..255, d + (((s - d) * w) >> 8) == (d * (256 - w) + s * w) >> 8
 * (>> of a negative int is a floor here, as in put), and d * 256 + (s - d) * w is the same number; each colour's value
 * is under 65536, so R and B are worked together in one 32-bit word (R's 16 bits above B's: no carry between them,
 * and the unsigned wrap of (s - d) * w comes out exact) and G in another */
static inline void put_x(u32 *p, int r, int g, int b, int w)
{
	u32 d, drb, dg, rb, gg;

	if (w <= 0)
		return;
	if (w >= 256)
	{
		*p = ((u32)r << 16) | ((u32)g << 8) | (u32)b;
		return;
	}
	d = *p;
	drb = d & 0xFF00FFu;
	dg = d & 0xFF00u;
	rb = (drb << 8) + ((((u32)r << 16) | (u32)b) - drb) * (u32)w;
	gg = (dg << 8) + (((u32)g << 8) - dg) * (u32)w;
	*p = ((rb >> 8) & 0xFF00FFu) | ((gg >> 8) & 0xFF00u);
}

/* n pixels of one colour and one weight (put's arguments the same for each): s * w once, then d * (256 - w) + s * w */
static inline void span_x(u32 *p, int n, int r, int g, int b, int w)
{
	u32 srb, sg, iw, d;

	if (w <= 0 || n <= 0)
		return;
	if (w >= 256)
	{
		u32 v = ((u32)r << 16) | ((u32)g << 8) | (u32)b;

		while (n-- > 0)
			*p++ = v;
		return;
	}
	srb = (((u32)r << 16) | (u32)b) * (u32)w;
	sg = ((u32)g << 8) * (u32)w;
	iw = 256u - (u32)w;
	while (n-- > 0)
	{
		d = *p;
		*p++ = ((((d & 0xFF00FFu) * iw + srb) >> 8) & 0xFF00FFu) | ((((d & 0xFF00u) * iw + sg) >> 8) & 0xFF00u);
	}
}

/* one body, two builds: FAST is a constant in every caller below */
#define BODY	static inline __attribute__((always_inline))

/* mod35 (2026-11-30): float -> int conversions in a set. On the PPU (int) is fctiwz, a store of the word (stfiwx) and a
 * load of it, and a load that follows its own store that closely waits for the store to land (load-hit-store, ~150
 * cycles in lr/vshplug's cost model fitted to the console's part times). Here the set's stores all go first, then the
 * loads: one wait for the set. The same instruction (fctiwz), so the same integers. Elsewhere (the PC tests): (int). */
#if defined(__powerpc64__) || defined(__powerpc__)
static inline void cvt2(float a, float b, int *o)
{
	double t0, t1;

	__asm__ ("fctiwz %0,%2\n\tfctiwz %1,%3" : "=&f"(t0), "=&f"(t1) : "f"(a), "f"(b));
	__asm__ volatile ("stfiwx %0,0,%2\n\tstfiwx %1,0,%3" : : "f"(t0), "f"(t1), "r"(o), "r"(o + 1) : "memory");
}

static inline void cvt4(float a, float b, float c, float d, int *o)
{
	double t0, t1, t2, t3;

	__asm__ ("fctiwz %0,%4\n\tfctiwz %1,%5\n\tfctiwz %2,%6\n\tfctiwz %3,%7"
		: "=&f"(t0), "=&f"(t1), "=&f"(t2), "=&f"(t3) : "f"(a), "f"(b), "f"(c), "f"(d));
	__asm__ volatile ("stfiwx %0,0,%4\n\tstfiwx %1,0,%5\n\tstfiwx %2,0,%6\n\tstfiwx %3,0,%7"
		: : "f"(t0), "f"(t1), "f"(t2), "f"(t3), "r"(o), "r"(o + 1), "r"(o + 2), "r"(o + 3) : "memory");
}
#else
static inline void cvt2(float a, float b, int *o)
{
	o[0] = (int)a; o[1] = (int)b;
}

static inline void cvt4(float a, float b, float c, float d, int *o)
{
	o[0] = (int)a; o[1] = (int)b; o[2] = (int)c; o[3] = (int)d;
}
#endif

static inline void cvt8(const float *v, int *o)
{
	cvt4(v[0], v[1], v[2], v[3], o);
	cvt4(v[4], v[5], v[6], v[7], o + 4);
}

/* the cover test of inside_px with the pixel's x as a float (fx == (float)x: no conversion) */
static inline int inside_pf(float c0, float c1, float a0, float a1, float x1v, float x2v, float fx)
{
	float px = fx + 0.5f + 1.0f / 512.0f;
	float w0 = c0 + a0 * (px - x1v), w1 = c1 + a1 * (px - x2v);

	return !(w0 < 0.0f || w1 < 0.0f || 1.0f - w0 - w1 < 0.0f);
}

/* v + d * (n - 1) and v both in [lo, hi] (64-bit: no wrap), so every step between is (the steps are linear) */
static inline int span_in(int v, int d, int n, long long lo, long long hi)
{
	long long e = (long long)v + (long long)d * (n - 1);

	return v >= lo && v <= hi && e >= lo && e <= hi;
}

BODY void put_v(u32 *p, int r, int g, int b, int w, const int FAST)
{
	if (FAST)
		put_x(p, r, g, b, w);
	else
		put(p, r, g, b, w);
}

BODY int ci_v(float v, const int FAST)
{
	return FAST ? (int)ceilf_x(v - 0.5f) : ci(v);
}

BODY float floor_v(float x, const int FAST) { return FAST ? floorf_x(x) : floorf(x); }
BODY float ceil_v(float x, const int FAST) { return FAST ? ceilf_x(x) : ceilf(x); }
BODY float fmin_v(float a, float b, const int FAST) { return FAST ? fminf_x(a, b) : fminf(a, b); }
BODY float fmax_v(float a, float b, const int FAST) { return FAST ? fmaxf_x(a, b) : fmaxf(a, b); }

void ui_clear(col_t c)
{
	int in = part_in(UI_P_CLEAR);
	u32 v = (c >> 8) & 0xFFFFFF, *p = fb, *e = fb + CW * CH;

#ifdef UI_RSX
	if (gfx_gpu)
	{
		gx_clear(v);
		part_out(in);
		return;
	}
#endif
	PART_PX(CW * CH);
	if (ui_fast && !((unsigned long)p & 7))
	{
		/* two pixels a store (the two halves alike: the same on either byte order) */
		u64 vv = ((u64)v << 32) | v, *q = (u64 *)p, *qe = (u64 *)e;

		while (q < qe)
			*q++ = vv;
	}
	else
		while (p < e)
			*p++ = v;
	part_out(in);
}

/* canvas-space rectangle with a colour at each corner (top left, top right, bottom left, right) */
BODY void crect_b(float X0, float Y0, float X1, float Y1, fcol tl, fcol tr, fcol bl, fcol br, int flat, const int FAST)
{
	int x0 = ci_v(X0, FAST), x1 = ci_v(X1, FAST), y0 = ci_v(Y0, FAST), y1 = ci_v(Y1, FAST), x, y;
	float dx = X1 - X0, dy = Y1 - Y0;

#ifdef UI_RSX
	if (gfx_gpu)
	{
		g_crect(X0, Y0, X1, Y1, tl, tr, bl, br);
		return;
	}
#endif
	if (x0 < clx0) x0 = clx0;
	if (y0 < cly0) y0 = cly0;
	if (x1 > clx1) x1 = clx1;
	if (y1 > cly1) y1 = cly1;
	if (x0 >= x1 || y0 >= y1 || dx <= 0.0f || dy <= 0.0f)
		return;
	PART_PX((x1 - x0) * (y1 - y0));
	for (y = y0; y < y1; y++)
	{
		u32 *p = fb + y * CW;
		float t = ((float)y + 0.5f - Y0) / dy;
		fcol L, R;

		if (flat)
		{
			int r = (int)tl.r, g = (int)tl.g, b = (int)tl.b, w = (int)tl.a;

			if (FAST)
				span_x(p + x0, x1 - x0, r, g, b, w);
			else
				for (x = x0; x < x1; x++)
					put(p + x, r, g, b, w);
			continue;
		}
		L.r = tl.r + (bl.r - tl.r) * t; L.g = tl.g + (bl.g - tl.g) * t; L.b = tl.b + (bl.b - tl.b) * t; L.a = tl.a + (bl.a - tl.a) * t;
		R.r = tr.r + (br.r - tr.r) * t; R.g = tr.g + (br.g - tr.g) * t; R.b = tr.b + (br.b - tr.b) * t; R.a = tr.a + (br.a - tr.a) * t;
		{
			/* 16.16 fixed point along the row: four conversions per row, not per pixel (v0.10) */
			float s0 = ((float)x0 + 0.5f - X0) / dx, k = 65536.0f / dx;
			int r = (int)((L.r + (R.r - L.r) * s0) * 65536.0f), dr = (int)((R.r - L.r) * k);
			int g = (int)((L.g + (R.g - L.g) * s0) * 65536.0f), dg = (int)((R.g - L.g) * k);
			int b = (int)((L.b + (R.b - L.b) * s0) * 65536.0f), db = (int)((R.b - L.b) * k);
			int a = (int)((L.a + (R.a - L.a) * s0) * 65536.0f), da = (int)((R.a - L.a) * k);

			for (x = x0; x < x1; x++, r += dr, g += dg, b += db, a += da)
			{
				int rr = r >> 16, gg = g >> 16, bb = b >> 16, aa = a >> 16;

				put_v(p + x, rr < 0 ? 0 : rr > 255 ? 255 : rr, gg < 0 ? 0 : gg > 255 ? 255 : gg, bb < 0 ? 0 : bb > 255 ? 255 : bb, aa, FAST);
			}
		}
	}
}

static __attribute__((noinline)) void crect_0(float X0, float Y0, float X1, float Y1, fcol tl, fcol tr, fcol bl, fcol br, int flat)
{
	crect_b(X0, Y0, X1, Y1, tl, tr, bl, br, flat, 0);
}

static __attribute__((noinline)) void crect_1(float X0, float Y0, float X1, float Y1, fcol tl, fcol tr, fcol bl, fcol br, int flat)
{
	crect_b(X0, Y0, X1, Y1, tl, tr, bl, br, flat, 1);
}

static void crect(float X0, float Y0, float X1, float Y1, fcol tl, fcol tr, fcol bl, fcol br, int flat)
{
	if (ui_fast)
		crect_1(X0, Y0, X1, Y1, tl, tr, bl, br, flat);
	else
		crect_0(X0, Y0, X1, Y1, tl, tr, bl, br, flat);
}

void rect(float x0, float y0, float x1, float y1, col_t c)
{
	int in = part_in(UI_P_RECT);
	fcol f = fc(c);

	crect(XC(x0), YC(y0), XC(x1), YC(y1), f, f, f, f, 1);
	part_out(in);
}

void hgrad(float x0, float y0, float x1, float y1, col_t ca, col_t cb)
{
	int in = part_in(UI_P_RECT);
	fcol a = fc(ca), b = fc(cb);

	crect(XC(x0), YC(y0), XC(x1), YC(y1), a, b, a, b, 0);
	part_out(in);
}

void vgrad(float x0, float y0, float x1, float y1, col_t ca, col_t cb)
{
	int in = part_in(UI_P_RECT);
	fcol a = fc(ca), b = fc(cb);

	crect(XC(x0), YC(y0), XC(x1), YC(y1), a, a, b, b, 0);
	part_out(in);
}

static float edge(float ax, float ay, float bx, float by, float px, float py)
{
	return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}

/* the exact cover test of ctri for pixel x of a row (row constants c0, c1, a0, a1) */
static inline int inside_px(float c0, float c1, float a0, float a1, float x1v, float x2v, int x)
{
	float px = (float)x + 0.5f + 1.0f / 512.0f;
	float w0 = c0 + a0 * (px - x1v), w1 = c1 + a1 * (px - x2v);

	return !(w0 < 0.0f || w1 < 0.0f || 1.0f - w0 - w1 < 0.0f);
}

/* canvas-space triangle; tex may be NULL (then uv is ignored) */
BODY void ctri_b(const float *X, const float *Y, const fcol *c, const tex_t *tex, const float *U, const float *V, const int FAST)
{
	float area = edge(X[0], Y[0], X[1], Y[1], X[2], Y[2]), mnx, mxx, mny, mxy, inv, a0, a1;
	float fx0 = 0.0f, fx1 = 0.0f, fy = 0.0f;	/* FAST: (float)x0, (float)x1, (float)y, kept without conversions */
	int fl4[4] = { 0, 0, 0, 0 };	/* FAST: a flat triangle's colour as (int) */
	int x0, x1, y0, y1, x, y, flat;

	if (area > -1e-4f && area < 1e-4f)
		return;
#ifdef UI_RSX
	if (gfx_gpu)
	{
		g_ctri(X, Y, c, tex, U, V);
		return;
	}
#endif
	mnx = fmin_v(X[0], fmin_v(X[1], X[2], FAST), FAST);
	mxx = fmax_v(X[0], fmax_v(X[1], X[2], FAST), FAST);
	mny = fmin_v(Y[0], fmin_v(Y[1], Y[2], FAST), FAST);
	mxy = fmax_v(Y[0], fmax_v(Y[1], Y[2], FAST), FAST);
	if (FAST)
	{
		int b4[4];

		cvt4(ceilf_x(mnx - 0.5f), ceilf_x(mxx - 0.5f), ceilf_x(mny - 0.5f), ceilf_x(mxy - 0.5f), b4);
		x0 = b4[0]; x1 = b4[1] + 1; y0 = b4[2]; y1 = b4[3] + 1;
	}
	else
	{
		x0 = ci_v(mnx, FAST); x1 = ci_v(mxx, FAST) + 1; y0 = ci_v(mny, FAST); y1 = ci_v(mxy, FAST) + 1;
	}
	if (x0 < clx0) x0 = clx0;
	if (y0 < cly0) y0 = cly0;
	if (x1 > clx1) x1 = clx1;
	if (y1 > cly1) y1 = cly1;
	inv = 1.0f / area;
	a0 = -(Y[2] - Y[1]) * inv;		/* w0 = (edge 1->2) / area, linear in px along a row */
	a1 = -(Y[0] - Y[2]) * inv;		/* w1 = (edge 2->0) / area */
	flat = !tex && c[0].r == c[1].r && c[0].r == c[2].r && c[0].g == c[1].g && c[0].g == c[2].g &&
		c[0].b == c[1].b && c[0].b == c[2].b && c[0].a == c[1].a && c[0].a == c[2].a;
	if (FAST)
	{
		fx0 = (float)x0;
		fx1 = (float)x1;
		fy = (float)y0;
		if (flat)
			cvt4(c[0].r, c[0].g, c[0].b, c[0].a, fl4);
	}

	/* 2026-11-22 v0.10: each row is walked only between the triangle's edges (the span is found
	 * from the three weights, widened by a pixel, and every pixel still passes the exact test
	 * below), with no division per pixel. v0.9 tested every pixel of the bounding box with two
	 * divisions each: 68% of a PS2-list frame, most of it outside thin lines and the big prisms. */
	for (y = y0; y < y1; y++, fy += 1.0f)
	{
		u32 *p = fb + y * CW;
		/* sample points a hair off the pixel centres: a shared edge through a centre (a disc's
		 * diameter) rounded it out of BOTH triangles; off-centre it belongs to exactly one */
		float py = FAST ? fy + 0.5f + 1.0f / 1024.0f : (float)y + 0.5f + 1.0f / 1024.0f;
		float fxs = 0.0f, fxe = 0.0f;	/* FAST: (float)xs and (float)(xe - 1) */
		float c0 = (X[2] - X[1]) * (py - Y[1]) * inv, c1 = (X[0] - X[2]) * (py - Y[2]) * inv;
		/* the three weights as m * px + q, for the span */
		float lo = -1.0e9f, hi = 1.0e9f;
		int k, xs, xe;

		if (FAST)
		{
			/* mod35: the same three steps, the weights in registers (the arrays were a store and a load a row) */
			float m0 = a0, m1 = a1, m2 = -a0 - a1;
			float q0 = c0 - a0 * X[1], q1 = c1 - a1 * X[2], q2 = 1.0f - (c0 - a0 * X[1]) - (c1 - a1 * X[2]);

			if (m0 > 1e-7f)
				lo = fmaxf_x(lo, -q0 / m0);
			else if (m0 < -1e-7f)
				hi = fminf_x(hi, -q0 / m0);
			if (m1 > 1e-7f)
				lo = fmaxf_x(lo, -q1 / m1);
			else if (m1 < -1e-7f)
				hi = fminf_x(hi, -q1 / m1);
			if (m2 > 1e-7f)
				lo = fmaxf_x(lo, -q2 / m2);
			else if (m2 < -1e-7f)
				hi = fminf_x(hi, -q2 / m2);
		}
		else
		{
			float m[3] = { a0, a1, -a0 - a1 };
			float q[3] = { c0 - a0 * X[1], c1 - a1 * X[2], 1.0f - (c0 - a0 * X[1]) - (c1 - a1 * X[2]) };

			for (k = 0; k < 3; k++)
			{
				if (m[k] > 1e-7f)
					lo = fmax_v(lo, -q[k] / m[k], FAST);
				else if (m[k] < -1e-7f)
					hi = fmin_v(hi, -q[k] / m[k], FAST);
			}
		}
		if (lo > hi + 2.0f)
			continue;
		if (FAST)
		{
			/* the old expressions' integers (both conversions in one set), and their floats with no conversion:
			 * where they are used (x0 <= xs < xe <= x1), fs and fe are whole numbers far below 2^24 */
			float fs = floorf_x(lo - 0.5f), fe = ceilf_x(hi - 0.5f);
			int s2[2];

			cvt2(fs, fe, s2);
			xs = lo < fx0 ? x0 : s2[0] - 1;
			xe = hi > fx1 ? x1 : s2[1] + 2;
			if (xs < x0) xs = x0;
			if (xe > x1) xe = x1;
			fxs = xs == x0 ? fx0 : fs - 1.0f;
			fxe = (xe == x1 ? fx1 : fe + 2.0f) - 1.0f;
		}
		else
		{
			xs = lo < (float)x0 ? x0 : (int)floor_v(lo - 0.5f, FAST) - 1;
			xe = hi > (float)x1 ? x1 : (int)ceil_v(hi - 0.5f, FAST) + 2;
			if (xs < x0) xs = x0;
			if (xe > x1) xe = x1;
		}

		/* v0.22: the covered pixels of a row are ONE run (a triangle is convex), so the exact
		 * inside test is made only at the run's two ends, walking in from the widened span; the
		 * pixels between are filled without it. v0.10-v0.21 tested every pixel, and the three
		 * big backdrop prisms (~170,000 blended pixels a frame) were 25 of a menu frame's 55 ms. */
#define TRI_IN(xx) inside_px(c0, c1, a0, a1, X[1], X[2], (xx))
		if (FAST)
		{
			while (xs < xe && !inside_pf(c0, c1, a0, a1, X[1], X[2], fxs))
			{
				xs++;
				fxs += 1.0f;
			}
			while (xe > xs && !inside_pf(c0, c1, a0, a1, X[1], X[2], fxe))
			{
				xe--;
				fxe -= 1.0f;
			}
		}
		else
		{
			while (xs < xe && !TRI_IN(xs))
				xs++;
			while (xe > xs && !TRI_IN(xe - 1))
				xe--;
		}
#undef TRI_IN
		if (xs >= xe)
			continue;
		PART_PX(xe - xs);

		if (flat)
		{
			int fr = (int)c[0].r, fg = (int)c[0].g, fbb = (int)c[0].b, fa = (int)c[0].a;

			if (FAST)
				span_x(p + xs, xe - xs, fl4[0], fl4[1], fl4[2], fl4[3]);	/* the same four, converted once a call */
			else
				for (x = xs; x < xe; x++)
					put(p + x, fr, fg, fbb, fa);
			continue;
		}

		if (!tex && FAST)
		{
			/* mod35: the same eight numbers in one set of conversions; and a span that needs no clamp blended
			 * without one (put_x's arithmetic) */
			float px0 = fxs + 0.5f + 1.0f / 512.0f;
			float w0 = c0 + a0 * (px0 - X[1]), w1 = c1 + a1 * (px0 - X[2]), w2 = 1.0f - w0 - w1, a2 = -a0 - a1;
			float v8[8] = {
				(w0 * c[0].r + w1 * c[1].r + w2 * c[2].r) * 65536.0f, (a0 * c[0].r + a1 * c[1].r + a2 * c[2].r) * 65536.0f,
				(w0 * c[0].g + w1 * c[1].g + w2 * c[2].g) * 65536.0f, (a0 * c[0].g + a1 * c[1].g + a2 * c[2].g) * 65536.0f,
				(w0 * c[0].b + w1 * c[1].b + w2 * c[2].b) * 65536.0f, (a0 * c[0].b + a1 * c[1].b + a2 * c[2].b) * 65536.0f,
				(w0 * c[0].a + w1 * c[1].a + w2 * c[2].a) * 65536.0f, (a0 * c[0].a + a1 * c[1].a + a2 * c[2].a) * 65536.0f };
			int i8[8], r, dr, g, dg, b, db, a, da, n = xe - xs;

			cvt8(v8, i8);
			r = i8[0]; dr = i8[1]; g = i8[2]; dg = i8[3]; b = i8[4]; db = i8[5]; a = i8[6]; da = i8[7];
			if (span_in(r, dr, n, 0, (256 << 16) - 1) && span_in(g, dg, n, 0, (256 << 16) - 1) &&
				span_in(b, db, n, 0, (256 << 16) - 1) && span_in(a, da, n, 1 << 16, (256 << 16) - 1))
			{
				u32 *q = p + xs, *qe = p + xe;

				for (; q < qe; q++, r += dr, g += dg, b += db, a += da)
				{
					u32 d = *q, w = (u32)(a >> 16), drb = d & 0xFF00FFu, dg8 = d & 0xFF00u;
					u32 rb = (drb << 8) + ((((u32)(r >> 16) << 16) | (u32)(b >> 16)) - drb) * w;
					u32 gg = (dg8 << 8) + (((u32)(g >> 16) << 8) - dg8) * w;

					*q = ((rb >> 8) & 0xFF00FFu) | ((gg >> 8) & 0xFF00u);
				}
				continue;
			}
			for (x = xs; x < xe; x++, r += dr, g += dg, b += db, a += da)
			{
				int rr, gg, bb, aa;

				rr = r >> 16; gg = g >> 16; bb = b >> 16; aa = a >> 16;
				put_v(p + x, rr < 0 ? 0 : rr > 255 ? 255 : rr, gg < 0 ? 0 : gg > 255 ? 255 : gg, bb < 0 ? 0 : bb > 255 ? 255 : bb, aa < 0 ? 0 : aa, FAST);
			}
			continue;
		}

		if (!tex)
		{
			/* colour along the row in 16.16 fixed point, stepped per pixel (v0.10): the colour is
			 * linear in px, so four conversions per row replace four per pixel */
			float px0 = (float)xs + 0.5f + 1.0f / 512.0f;
			float w0 = c0 + a0 * (px0 - X[1]), w1 = c1 + a1 * (px0 - X[2]), w2 = 1.0f - w0 - w1, a2 = -a0 - a1;
			int r = (int)((w0 * c[0].r + w1 * c[1].r + w2 * c[2].r) * 65536.0f), dr = (int)((a0 * c[0].r + a1 * c[1].r + a2 * c[2].r) * 65536.0f);
			int g = (int)((w0 * c[0].g + w1 * c[1].g + w2 * c[2].g) * 65536.0f), dg = (int)((a0 * c[0].g + a1 * c[1].g + a2 * c[2].g) * 65536.0f);
			int b = (int)((w0 * c[0].b + w1 * c[1].b + w2 * c[2].b) * 65536.0f), db = (int)((a0 * c[0].b + a1 * c[1].b + a2 * c[2].b) * 65536.0f);
			int a = (int)((w0 * c[0].a + w1 * c[1].a + w2 * c[2].a) * 65536.0f), da = (int)((a0 * c[0].a + a1 * c[1].a + a2 * c[2].a) * 65536.0f);

			for (x = xs; x < xe; x++, r += dr, g += dg, b += db, a += da)
			{
				int rr, gg, bb, aa;

				rr = r >> 16; gg = g >> 16; bb = b >> 16; aa = a >> 16;
				put_v(p + x, rr < 0 ? 0 : rr > 255 ? 255 : rr, gg < 0 ? 0 : gg > 255 ? 255 : gg, bb < 0 ? 0 : bb > 255 ? 255 : bb, aa < 0 ? 0 : aa, FAST);
			}
			continue;
		}

		/* v0.27: textured rows stepped in 16.16 fixed point like the untextured ones (colour, u, v
		 * are linear in px), with the texel modulation in integers; the span is already trimmed to
		 * the covered run above. v0.10-v0.26 recomputed every weight, colour and u/v in floats per
		 * pixel: the Memory Card screen's turning 3D save icons drew at 8 fps (105 ms a frame on
		 * the console, owner: "kind of laggy", 2026-11-23). */
		{
			float px0 = FAST ? fxs + 0.5f + 1.0f / 512.0f : (float)xs + 0.5f + 1.0f / 512.0f;
			float w0 = c0 + a0 * (px0 - X[1]), w1 = c1 + a1 * (px0 - X[2]), w2 = 1.0f - w0 - w1, a2 = -a0 - a1;
			int r = (int)((w0 * c[0].r + w1 * c[1].r + w2 * c[2].r) * 65536.0f), dr = (int)((a0 * c[0].r + a1 * c[1].r + a2 * c[2].r) * 65536.0f);
			int g = (int)((w0 * c[0].g + w1 * c[1].g + w2 * c[2].g) * 65536.0f), dg = (int)((a0 * c[0].g + a1 * c[1].g + a2 * c[2].g) * 65536.0f);
			int b = (int)((w0 * c[0].b + w1 * c[1].b + w2 * c[2].b) * 65536.0f), db = (int)((a0 * c[0].b + a1 * c[1].b + a2 * c[2].b) * 65536.0f);
			int a = (int)((w0 * c[0].a + w1 * c[1].a + w2 * c[2].a) * 65536.0f), da = (int)((a0 * c[0].a + a1 * c[1].a + a2 * c[2].a) * 65536.0f);
			int u = (int)((w0 * U[0] + w1 * U[1] + w2 * U[2]) * 65536.0f), du = (int)((a0 * U[0] + a1 * U[1] + a2 * U[2]) * 65536.0f);
			int v = (int)((w0 * V[0] + w1 * V[1] + w2 * V[2]) * 65536.0f), dv = (int)((a0 * V[0] + a1 * V[1] + a2 * V[2]) * 65536.0f);
			int tw = tex->w, th = tex->h;

			for (x = xs; x < xe; x++, r += dr, g += dg, b += db, a += da, u += du, v += dv)
			{
				int tu = u >> 16, tv = v >> 16, rr = r >> 16, gg = g >> 16, bb = b >> 16, aa = a >> 16;
				const u8 *t;

				if (tu < 0) tu = 0;
				if (tv < 0) tv = 0;
				if (tu >= tw) tu = tw - 1;
				if (tv >= th) tv = th - 1;
				t = tex->px + (tv * tw + tu) * 4;
				rr = rr < 0 ? 0 : (rr * t[0]) >> 7;
				gg = gg < 0 ? 0 : (gg * t[1]) >> 7;
				bb = bb < 0 ? 0 : (bb * t[2]) >> 7;
				if (t[3] < 0x80)
					aa = (aa * t[3]) >> 7;
				put_v(p + x, rr > 255 ? 255 : rr, gg > 255 ? 255 : gg, bb > 255 ? 255 : bb, aa, FAST);
			}
		}
	}
}

static __attribute__((noinline)) void ctri_0(const float *X, const float *Y, const fcol *c, const tex_t *tex, const float *U, const float *V)
{
	ctri_b(X, Y, c, tex, U, V, 0);
}

static __attribute__((noinline)) void ctri_1(const float *X, const float *Y, const fcol *c, const tex_t *tex, const float *U, const float *V)
{
	ctri_b(X, Y, c, tex, U, V, 1);
}

static void ctri(const float *X, const float *Y, const fcol *c, const tex_t *tex, const float *U, const float *V)
{
	if (ui_fast)
		ctri_1(X, Y, c, tex, U, V);
	else
		ctri_0(X, Y, c, tex, U, V);
}

void canvas_point(float x, float y, int *cx, int *cy)
{
	*cx = ci(XC(x));
	*cy = ci(YC(y));
}

BODY void blit_b(const u32 *src, int w, int h, u32 key, float lx, float ly, int ox, int oy, int a, const int FAST)
{
	int X0, Y0, x, y, wt = a >= 0x80 ? 256 : a * 2;

	if (GFX_GPU)
		return;		/* a CPU-drawn still: its one user (mcard.c) draws the live icon instead */
	canvas_point(lx, ly, &X0, &Y0);
	X0 += ox;
	Y0 += oy;
	PART_PX(w * h);
	for (y = 0; y < h; y++)
	{
		int Y = Y0 + y;
		const u32 *s = src + y * w;
		u32 *p;

		if (Y < cly0 || Y >= cly1)
			continue;
		p = fb + Y * CW;
		for (x = 0; x < w; x++)
		{
			int X = X0 + x;
			u32 c = s[x];

			if (c == key || X < clx0 || X >= clx1)
				continue;
			put_v(p + X, (int)((c >> 16) & 0xFF), (int)((c >> 8) & 0xFF), (int)(c & 0xFF), wt, FAST);
		}
	}
}

static __attribute__((noinline)) void blit_0(const u32 *src, int w, int h, u32 key, float lx, float ly, int ox, int oy, int a)
{
	blit_b(src, w, h, key, lx, ly, ox, oy, a, 0);
}

static __attribute__((noinline)) void blit_1(const u32 *src, int w, int h, u32 key, float lx, float ly, int ox, int oy, int a)
{
	blit_b(src, w, h, key, lx, ly, ox, oy, a, 1);
}

void blit_keyed(const u32 *src, int w, int h, u32 key, float lx, float ly, int ox, int oy, int a)
{
	int in = part_in(UI_P_TEX);

	if (ui_fast)
		blit_1(src, w, h, key, lx, ly, ox, oy, a);
	else
		blit_0(src, w, h, key, lx, ly, ox, oy, a);
	part_out(in);
}

void tri(float x0, float y0, float x1, float y1, float x2, float y2, col_t c0, col_t c1, col_t c2)
{
	int in = part_in(UI_P_TRI);
	float X[3] = { XC(x0), XC(x1), XC(x2) }, Y[3] = { YC(y0), YC(y1), YC(y2) };
	fcol c[3] = { fc(c0), fc(c1), fc(c2) };

	ctri(X, Y, c, NULL, NULL, NULL);
	part_out(in);
}

void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, col_t c0, col_t c1, col_t c2, col_t c3)
{
	if (x0 == x2 && x1 == x3 && y0 == y1 && y2 == y3 && x1 > x0 && y2 > y0)
	{
		int in = part_in(UI_P_RECT);

		crect(XC(x0), YC(y0), XC(x1), YC(y2), fc(c0), fc(c1), fc(c2), fc(c3), 0);
		part_out(in);
		return;
	}
	{
		int in = part_in(UI_P_TRI);

		tri(x0, y0, x1, y1, x2, y2, c0, c1, c2);
		tri(x1, y1, x3, y3, x2, y2, c1, c3, c2);
		part_out(in);
	}
}

static void line_w(float x0, float y0, float x1, float y1, col_t c, float w)
{
	float X0 = XC(x0), Y0 = YC(y0), X1 = XC(x1), Y1 = YC(y1), dx = X1 - X0, dy = Y1 - Y0, n = sqrtf(dx * dx + dy * dy), nx, ny;
	float X[3], Y[3];
	fcol f = fc(c), cc[3] = { f, f, f };

	if (n < 1e-3f)
		return;
	nx = -dy / n * w * 0.5f;
	ny = dx / n * w * 0.5f;
	X[0] = X0 + nx; Y[0] = Y0 + ny; X[1] = X1 + nx; Y[1] = Y1 + ny; X[2] = X0 - nx; Y[2] = Y0 - ny;
	ctri(X, Y, cc, NULL, NULL, NULL);
	X[0] = X1 + nx; Y[0] = Y1 + ny; X[1] = X1 - nx; Y[1] = Y1 - ny; X[2] = X0 - nx; Y[2] = Y0 - ny;
	ctri(X, Y, cc, NULL, NULL, NULL);
}

void line(float x0, float y0, float x1, float y1, col_t c)
{
	int in = part_in(UI_P_TRI);

	line_w(x0, y0, x1, y1, c, 2.0f * S);
	part_out(in);
}

void stroke(float x0, float y0, float x1, float y1, col_t c)
{
	int in = part_in(UI_P_TRI);

	line_w(x0 + 0.5f, y0 + 0.5f, x1 + 0.5f, y1 + 0.5f, c, 2.0f * S);
	part_out(in);
}

void frame_rect(float x0, float y0, float x1, float y1, float t, col_t c)
{
	int in = part_in(UI_P_RECT);

	rect(x0, y0, x1, y0 + t, c);
	rect(x0, y1 - t, x1, y1, c);
	rect(x0, y0 + t, x0 + t, y1 - t, c);
	rect(x1 - t, y0 + t, x1, y1 - t, c);
	part_out(in);
}

/* bilinear sample, texel centres at i + 0.5 */
static void sample(const tex_t *t, float u, float v, float *o)
{
	int i0, j0, i1, j1, k;
	float fu, fv;
	const u8 *a, *b, *c, *d;

	u -= 0.5f;
	v -= 0.5f;
	if (u < 0.0f) u = 0.0f;
	if (v < 0.0f) v = 0.0f;
	i0 = (int)u; j0 = (int)v;
	fu = u - i0; fv = v - j0;
	if (i0 >= t->w - 1) { i0 = t->w - 1; fu = 0.0f; }
	if (j0 >= t->h - 1) { j0 = t->h - 1; fv = 0.0f; }
	i1 = i0 + 1 < t->w ? i0 + 1 : i0;
	j1 = j0 + 1 < t->h ? j0 + 1 : j0;
	a = t->px + (j0 * t->w + i0) * 4; b = t->px + (j0 * t->w + i1) * 4;
	c = t->px + (j1 * t->w + i0) * 4; d = t->px + (j1 * t->w + i1) * 4;
	for (k = 0; k < 4; k++)
		o[k] = (a[k] * (1 - fu) + b[k] * fu) * (1 - fv) + (c[k] * (1 - fu) + d[k] * fu) * fv;
}

/* one texel coordinate (texel centres at i + 0.5) -> left index, right index, 8-bit fraction */
static void taps(float u, int n, int *i0, int *i1, int *f)
{
	int i;

	u -= 0.5f;
	if (u < 0.0f)
		u = 0.0f;
	i = (int)u;
	*f = (int)((u - (float)i) * 256.0f);
	if (i >= n - 1)
	{
		i = n - 1;
		*f = 0;
	}
	*i0 = i;
	*i1 = i + 1 < n ? i + 1 : i;
}

/* ui_fast's cover filter: the texel rows' vertical mix once per texel column a canvas row uses (VCOL_MAX columns) */
#define VCOL_MAX	512

/* 2026-11-22 v0.10: integer bilinear, the column taps worked out once per sprite. v0.9 called
 * sample() per pixel in floats and converted r, g, b, a to int per pixel: on the PPU every
 * float -> int conversion stalls (load-hit-store), and the covers were half of a PS2-list frame. */
BODY void sprite_b(const tex_t *t, float x0, float y0, float u0, float v0, float x1, float y1, float u1, float v1, col_t c, const int FAST)
{
	static int cu0[CW], cu1[CW], cfu[CW];
	static int vcol[VCOL_MAX * 4];
	float X0 = XC(x0), Y0 = YC(y0), X1 = XC(x1), Y1 = YC(y1), du, dv;
	int ix0 = ci_v(X0, FAST), ix1 = ci_v(X1, FAST), iy0 = ci_v(Y0, FAST), iy1 = ci_v(Y1, FAST), x, y;
	int mr = (int)(c >> 24), mg = (int)((c >> 16) & 0xFF), mb = (int)((c >> 8) & 0xFF);
	int ma = (c & 0xFF) >= 0x80 ? 256 : (int)(c & 0xFF) * 2;
	int cmin = 1 << 30, cmax = -1, bycol;

	if (!t || !t->px || X1 <= X0 || Y1 <= Y0 || ma <= 0)
		return;
#ifdef UI_RSX
	if (gfx_gpu)
	{
		gxv_t *p = gx_prims(t->px, t->w, t->h, 6);
		float r = mr * (1.0f / 128.0f), g = mg * (1.0f / 128.0f), b = mb * (1.0f / 128.0f), a = ma * (1.0f / 256.0f);

		if (!p)
			return;
		gx_put(p + 0, X0, Y0, u0, v0, r, g, b, a); gx_put(p + 1, X1, Y0, u1, v0, r, g, b, a); gx_put(p + 2, X0, Y1, u0, v1, r, g, b, a);
		gx_put(p + 3, X1, Y0, u1, v0, r, g, b, a); gx_put(p + 4, X1, Y1, u1, v1, r, g, b, a); gx_put(p + 5, X0, Y1, u0, v1, r, g, b, a);
		return;
	}
#endif
	if (ix0 < clx0) ix0 = clx0;
	if (iy0 < cly0) iy0 = cly0;
	if (ix1 > clx1) ix1 = clx1;
	if (iy1 > cly1) iy1 = cly1;
	if (ix1 > ix0 && iy1 > iy0)
		PART_PX((ix1 - ix0) * (iy1 - iy0));
	du = (u1 - u0) / (X1 - X0);
	dv = (v1 - v0) / (Y1 - Y0);
	for (x = ix0; x < ix1; x++)
	{
		int i0, i1, f;

		taps(u0 + ((float)x + 0.5f - X0) * du, t->w, &i0, &i1, &f);
		cu0[x] = i0 * 4;
		cu1[x] = i1 * 4;
		cfu[x] = f;
		if (FAST)
		{
			if (i0 < cmin) cmin = i0;
			if (i1 > cmax) cmax = i1;
		}
	}
	/* ui_fast: ((a*gu + b*fu)*gv + (e*gu + d*fu)*fv) == (a*gv + e*fv)*gu + (b*gv + d*fv)*fu, the same integer (every term
	 * non-negative, the sum under 2^24): the vertical mix of each texel column once a row, then two multiplies a
	 * colour a pixel instead of six. Only where the row uses no more than twice as many columns as it has pixels */
	bycol = FAST && cmax >= 0 && cmax < VCOL_MAX && cmax - cmin + 1 <= 2 * (ix1 - ix0);
	for (y = iy0; y < iy1; y++)
	{
		u32 *p = fb + y * CW;
		int j0, j1, fv, gv;
		const u8 *r0, *r1;

		taps(v0 + ((float)y + 0.5f - Y0) * dv, t->h, &j0, &j1, &fv);
		gv = 256 - fv;
		r0 = t->px + j0 * t->w * 4;
		r1 = t->px + j1 * t->w * 4;
		if (FAST && bycol)
		{
			int cc, k;

			for (cc = cmin * 4; cc < cmax * 4 + 4; cc += 4)
				for (k = 0; k < 4; k++)
					vcol[cc + k] = r0[cc + k] * gv + r1[cc + k] * fv;
			for (x = ix0; x < ix1; x++)
			{
				const int *a = vcol + cu0[x], *b = vcol + cu1[x];
				int fu = cfu[x], gu = 256 - fu, s0, s1, s2, s3, r, g, bl, w;

				s0 = (a[0] * gu + b[0] * fu) >> 16;
				s1 = (a[1] * gu + b[1] * fu) >> 16;
				s2 = (a[2] * gu + b[2] * fu) >> 16;
				s3 = (a[3] * gu + b[3] * fu) >> 16;
				r = (s0 * mr) >> 7;
				g = (s1 * mg) >> 7;
				bl = (s2 * mb) >> 7;
				w = s3 >= 128 ? ma : (ma * s3) >> 7;
				put_x(p + x, r > 255 ? 255 : r, g > 255 ? 255 : g, bl > 255 ? 255 : bl, w);
			}
			continue;
		}
		for (x = ix0; x < ix1; x++)
		{
			const u8 *a = r0 + cu0[x], *b = r0 + cu1[x], *e = r1 + cu0[x], *d = r1 + cu1[x];
			int fu = cfu[x], gu = 256 - fu, s0, s1, s2, s3, r, g, bl, w;

			s0 = ((a[0] * gu + b[0] * fu) * gv + (e[0] * gu + d[0] * fu) * fv) >> 16;
			s1 = ((a[1] * gu + b[1] * fu) * gv + (e[1] * gu + d[1] * fu) * fv) >> 16;
			s2 = ((a[2] * gu + b[2] * fu) * gv + (e[2] * gu + d[2] * fu) * fv) >> 16;
			s3 = ((a[3] * gu + b[3] * fu) * gv + (e[3] * gu + d[3] * fu) * fv) >> 16;
			r = (s0 * mr) >> 7;
			g = (s1 * mg) >> 7;
			bl = (s2 * mb) >> 7;
			w = s3 >= 128 ? ma : (ma * s3) >> 7;
			put_v(p + x, r > 255 ? 255 : r, g > 255 ? 255 : g, bl > 255 ? 255 : bl, w, FAST);
		}
	}
}

static __attribute__((noinline)) void sprite_0(const tex_t *t, float x0, float y0, float u0, float v0, float x1, float y1, float u1, float v1, col_t c)
{
	sprite_b(t, x0, y0, u0, v0, x1, y1, u1, v1, c, 0);
}

static __attribute__((noinline)) void sprite_1(const tex_t *t, float x0, float y0, float u0, float v0, float x1, float y1, float u1, float v1, col_t c)
{
	sprite_b(t, x0, y0, u0, v0, x1, y1, u1, v1, c, 1);
}

void sprite_tex(const tex_t *t, float x0, float y0, float u0, float v0, float x1, float y1, float u1, float v1, col_t c)
{
	int in = part_in(UI_P_TEX);

	if (ui_fast)
		sprite_1(t, x0, y0, u0, v0, x1, y1, u1, v1, c);
	else
		sprite_0(t, x0, y0, u0, v0, x1, y1, u1, v1, c);
	part_out(in);
}

void tri_tex(const tex_t *t, const float *xy, const float *uv, const col_t *c)
{
	int in = part_in(UI_P_TEX);
	float X[3], Y[3], U[3], V[3];
	fcol f[3];
	int k;

	for (k = 0; k < 3; k++)
	{
		X[k] = XC(xy[2 * k]);
		Y[k] = YC(xy[2 * k + 1]);
		U[k] = uv[2 * k];
		V[k] = uv[2 * k + 1];
		f[k] = fc(c[k]);
	}
	ctri(X, Y, f, t, U, V);
	part_out(in);
}

void tri_tex_z(const tex_t *t, const float *xy, const float *depth, const float *uv, const col_t *c)
{
	int in = part_in(UI_P_TEX);

#ifdef UI_RSX
	g_depth = depth;
#endif
	(void)depth;
	tri_tex(t, xy, uv, c);
#ifdef UI_RSX
	g_depth = NULL;
#endif
	part_out(in);
}

void ui_depth(int on)
{
#ifdef UI_RSX
	if (gfx_gpu)
		gx_depth(on);
#endif
	(void)on;
}

void scissor(float x0, float x1, float y0, float y1)
{
	clx0 = ci(XC(x0)); clx1 = ci(XC(x1)); cly0 = ci(YC(y0)); cly1 = ci(YC(y1));
	if (clx0 < 0) clx0 = 0;
	if (cly0 < 0) cly0 = 0;
	if (clx1 > CW) clx1 = CW;
	if (cly1 > CH) cly1 = CH;
#ifdef UI_RSX
	if (gfx_gpu)
		gx_scissor(clx0, cly0, clx1, cly1);
#endif
}

void scissor_reset(void)
{
	clx0 = 0; clx1 = CW; cly0 = 0; cly1 = CH;
#ifdef UI_RSX
	if (gfx_gpu)
		gx_scissor(0, 0, CW, CH);
#endif
}

/* ---- text ---- */

static const glyph_t *glyph(int f, unsigned c)
{
	if (c < FONT_FIRST || c > FONT_LAST)
		c = '?';
	return &font_glyphs[f][c - FONT_FIRST];
}

int font_h(int f)
{
	return (int)(font_height[f] / S + 0.5f);
}

int text_w(int f, const char *s, int track)
{
	int in = part_in(UI_P_TEXT);
	float w = 0.0f;

	for (; *s; s++)
		w += glyph(f, (unsigned char)*s)->adv / S + track;
	part_out(in);
	return (int)(w + 0.5f);
}

BODY int text_b(int f, int x, int y, float scale, int track, col_t c, const char *s, const int FAST)
{
	float pen = XC((float)x), top = YC((float)y);
	fcol m = fc(c);
	/* integers per pixel (v0.10): the glyph step in 16.16 and the colour once per string */
	int mr = (int)m.r, mg = (int)m.g, mb = (int)m.b, ma = (int)m.a;
	int step = (int)(65536.0f / scale);

	for (; *s; s++)
	{
		const glyph_t *g = glyph(f, (unsigned char)*s);

		if (g->w)
		{
			int gw = (int)(g->w * scale + 0.5f), gh = (int)(g->h * scale + 0.5f), i, j;
			int bx = (int)(pen + g->ox * scale + 0.5f), by = (int)(top + g->oy * scale + 0.5f);

#ifdef UI_RSX
			if (gfx_gpu)
			{
				/* the glyph's box, its texels stepped 1 / scale a pixel as below */
				gxv_t *p = gw > 0 && gh > 0 ? g_plain(6) : NULL;
				float X0 = (float)bx, Y0 = (float)by, X1 = (float)(bx + gw), Y1 = (float)(by + gh), d = (float)step * (1.0f / 65536.0f);
				float u0 = (float)g->u, v0 = (float)g->v, u1, v1;
				float r = mr * (1.0f / 255.0f), gg = mg * (1.0f / 255.0f), b = mb * (1.0f / 255.0f), a = ma * (1.0f / 256.0f);

				if (gx_exact && step != 65536)
				{
					/* scaled text on a 1280 x 720 TV: the CPU loop takes texel floor(i / scale) for pixel i. The RSX
					 * samples at the pixel's centre, so the box starts half a pixel's worth of texels early, plus
					 * 1/32 texel to stay clear of the texel edges; then it picks the same texels */
					u0 += 1.0f / 32.0f - 0.5f * d;
					v0 += 1.0f / 32.0f - 0.5f * d;
				}
				u1 = u0 + gw * d;
				v1 = v0 + gh * d;
				if (p)
				{
					gx_put(p + 0, X0, Y0, u0, v0, r, gg, b, a); gx_put(p + 1, X1, Y0, u1, v0, r, gg, b, a); gx_put(p + 2, X0, Y1, u0, v1, r, gg, b, a);
					gx_put(p + 3, X1, Y0, u1, v0, r, gg, b, a); gx_put(p + 4, X1, Y1, u1, v1, r, gg, b, a); gx_put(p + 5, X0, Y1, u0, v1, r, gg, b, a);
				}
				gh = 0;		/* nothing for the CPU loop */
			}
#endif
			if (gw > 0 && gh > 0)
				PART_PX(gw * gh);
			for (j = 0; j < gh; j++)
			{
				int py = by + j, sv = (j * step) >> 16, su16 = 0;
				const unsigned char *row;
				u32 *dst;

				if (py < cly0 || py >= cly1 || sv >= g->h)
					continue;
				row = font_cov + (g->v + sv) * FONT_TEX_W + g->u;
				dst = fb + py * CW;
				for (i = 0; i < gw; i++, su16 += step)
				{
					int px = bx + i, su = su16 >> 16;
					unsigned cov;

					if (px < clx0 || px >= clx1 || su >= g->w)
						continue;
					cov = row[su];
					if (cov)
						put_v(dst + px, mr, mg, mb, (ma * (int)cov * 257 + 32768) >> 16, FAST);
				}
			}
		}
		pen += (g->adv + track * S) * scale;
	}
	return (int)((pen - OX) / S + 0.5f);
}

static __attribute__((noinline)) int text_0(int f, int x, int y, float scale, int track, col_t c, const char *s)
{
	return text_b(f, x, y, scale, track, c, s, 0);
}

static __attribute__((noinline)) int text_1(int f, int x, int y, float scale, int track, col_t c, const char *s)
{
	return text_b(f, x, y, scale, track, c, s, 1);
}

int text_ex(int f, int x, int y, float scale, int track, col_t c, const char *s)
{
	int in = part_in(UI_P_TEXT), r;

	r = ui_fast ? text_1(f, x, y, scale, track, c, s) : text_0(f, x, y, scale, track, c, s);
	part_out(in);
	return r;
}

int text(int f, int x, int y, col_t c, const char *s)
{
	return text_ex(f, x, y, 1.0f, 0, c, s);
}

void text_centre(int f, int cx, int y, int track, col_t c, const char *s)
{
	int in = part_in(UI_P_TEXT);

	text_ex(f, cx - (text_w(f, s, track) - track) / 2, y, 1.0f, track, c, s);
	part_out(in);
}

void fit(char *out, unsigned n, int f, const char *s, int w)
{
	int in = part_in(UI_P_TEXT);
	unsigned len;

	strncpy(out, s, n - 1);
	out[n - 1] = 0;
	len = strlen(out);
	while (len > 4 && text_w(f, out, 0) > w)
	{
		len--;
		strcpy(out + len - 3, "...");
	}
	part_out(in);
}
