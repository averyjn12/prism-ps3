/* G10 (2026-11-29): helper-side GSM and Screen settings on the E01 (gxemu), in the OPL helper (LR_OPL=1, gx only).
 * lr/opl/DESIGN.md "G10"; RE lr/re_notes/gxemu_gs_regs_2026-11-29.md, gxemu_video_out_2026-11-29.md.
 *
 * Why: OPL's GSM re-applies DISPLAY / SMODE2 after a game's own writes with the EE's data breakpoint, and gxemu does not
 * emulate the EE's debug exception, so on the E01 a game's DISPLAY writes undo GSM, and its FIELD fix never runs.
 * gxemu runs every emulated-EE store to a GS privileged register through a small handler per register (store dispatcher
 * 0x19C54), with the 64-bit value at absolute 0xF8, which the handler copies into its shadow and sends on to the real
 * GS; CSR loads hand the EE their value at 0xE0, byte-reversed (0x17ED4). Hooks that rewrite those values before the
 * handler runs (stores) or after it (the CSR load) change what the GS and the game see.
 *
 * Console, 11-29 (runs A-G, GTA SA): with the FIELD fix (CSR.FIELD toggled every field), the progressive window
 * conversion and line doubling for field-mode games, OPL's GSM 480p runs on the E01.
 *
 * The hooks are installed at stage2 entry for every OPL start (nothing may be patched while the emulator runs), and do
 * nothing until OPL for Prism sends the game's own settings at launch: lr_gsm_game() / lr_gsm_offsets(), from the
 * command ranges LR_OPL_G / LR_OPL_GO (lr_opl.c). LR_GSM_LOG=1 (bench builds only) adds the register record, its
 * dumps and the trigger keys gsm= / gsmlog= / gsmfield= / gsmp= / gsmwide=.
 * Every handler's first five words are checked against this gxemu's (re/work/ps2_gxemu.elf, the E01's c0ec64b9 file)
 * before anything is hooked; any difference: nothing is hooked. Licence: GPL-3.0 (Prism). Nothing here comes from
 * OPL's AFL-3.0 GSM code. */
#include "lr.h"
#include <ps2emu/patch.h>

#define GS_VAL	(*(volatile u64 *)0xF8ULL)	/* the store dispatcher's value buffer (0x19C54) */
#define LD_VAL	(*(volatile u64 *)0xE0ULL)	/* a load's result for the EE, byte-reversed (CSR: stdbrx at 0x17ED4) */
#define TB_FIELD	1331331ULL		/* PS3 timebase ticks (79.8 MHz) in one 59.94 Hz field */

enum { R_PMODE, R_SMODE1, R_SMODE2, R_SYNCV, R_DISP1, R_DISP2, R_CSR, R_CSR8, N_REG };

static const u32 at[7] = { 0x10898, 0x109BC, 0x10AD8, 0x10F60, 0x111D4, 0x1146C, 0x17E2C };
static const u32 head[7][5] = {
	{ 0xe92292c8, 0x7c0802a6, 0xf821ff81, 0xf8010090, 0xe80000f8 },	/* PMODE */
	{ 0xe92292c8, 0x7c0802a6, 0xf821ff81, 0xf8010090, 0xe80000f8 },	/* SMODE1 */
	{ 0xf821ff81, 0x7c0802a6, 0xe8e292c8, 0xf8010090, 0xe80000f8 },	/* SMODE2 */
	{ 0xf821ff81, 0x7c0802a6, 0xe8e292c8, 0xf8010090, 0xe80000f8 },	/* SYNCV */
	{ 0xe8e292c8, 0x7c0802a6, 0xf821ff81, 0xf8010090, 0xe80000f8 },	/* DISPLAY1 */
	{ 0xe8e292c8, 0x7c0802a6, 0xf821ff81, 0xf8010090, 0xe80000f8 },	/* DISPLAY2 */
	{ 0xe92292c8, 0x7c0802a6, 0xf821ff91, 0xf8010080, 0x800901e4 },	/* CSR load */
};

static f_desc_t o[7];
static int dx, dy;
static u8 on, moved;
static u32 n_moved, n_conv, n_sm2;
static u8 field_fix, prog_fix, prog, ffmd = 1;	/* G10e: field until the game says */
static u16 vdp;		/* the last SYNCV's VDP */
static u8 wide;		/* 1080i: 1 = fill 16:9 (3 VCK a pixel), 0 = about 4:3 (2) */
static u8 game_set;	/* the game's settings have come (lr_gsm_game) */

#if defined(LR_GSM_LOG)
/* names as characters, not pointers: a pointer table in read-only data is outside the relocated range (start.S) */
static const char nm[N_REG][9] = { "PMODE", "SMODE1", "SMODE2", "SYNCV", "DISPLAY1", "DISPLAY2", "CSR @E0", "CSR @F8" };

typedef struct
{
	u32 n;
	u8 nd, sz;
	u64 last;
	u64 v[6];
} reg_t;

static reg_t rg[N_REG];
static u32 dumps, n_f1, n_ft, n_nf1;
static u64 csr_last;

static void rec(int i, u64 v, u64 sz)
{
	reg_t *r = &rg[i];
	int k;

	r->n++;
	r->last = v;
	r->sz = (u8)sz;
	for (k = 0; k < r->nd; k++)
		if (r->v[k] == v)
			return;
	if (r->nd < 6)
		r->v[r->nd++] = v;
}
#define REC(i, v, b)	rec(i, v, b)
#else
#define REC(i, v, b)	((void)0)
#endif

/* DISPLAY: DX bits 0-11, DY bits 12-22 (GS manual); the rest is left as the game wrote it */
static void shift(void)
{
	u64 v = GS_VAL;
	int x = (int)(v & 0xfff) + dx, y = (int)((v >> 12) & 0x7ff) + dy;

	if (x < 0)
		x = 0;
	if (x > 0xfff)
		x = 0xfff;
	if (y < 0)
		y = 0;
	if (y > 0x7ff)
		y = 0x7ff;
	GS_VAL = (v & ~0x7fffffULL) | ((u64)y << 12) | (u64)x;
	n_moved++;
}

/* G10b-d: an interlaced SD window (NTSC origin, 4 VCK a pixel) moved to the mode GSM forced */
static void to_prog(void)
{
	u64 v = GS_VAL;
	int x = (int)(v & 0xfff), y = (int)((v >> 12) & 0x7ff), mh = (int)((v >> 23) & 15), mv = (int)((v >> 27) & 3);
	int w = (int)((v >> 32) & 0xfff), h = (int)((v >> 44) & 0x7ff), px, k;

	if (x < 400 || mh < 1)
		return;	/* not an interlaced SD window (a game's own HD / progressive window): as written */
	if (prog)
	{
		/* 480p (G10b/c, run G: SMODE1.VHP alone decides, as on the console) */
		mh = (mh + 1) / 2 - 1;
		w = (w + 1) / 2 - 1;
		if (ffmd && mv < 2)
			mv = mv * 2 + 1;	/* G10c: half-height field pictures, each line twice */
		x = 312 + (x - 700) / 2;
		y = y - 11;
	}
	else if (vdp == 1080)
	{
		/* 1080i (G10d): k VCK a pixel; lines doubled */
		px = (w + 1) / (mh + 1);
		k = wide ? 3 : 2;
		mh = k - 1;
		w = px * k - 1;
		if (w > 1919)
			w = 1919;
		if (mv < 2)
			mv = mv * 2 + 1;
		h = (h + 1) * 2 - 1;
		if (h > 1079)
			h = 1079;
		x = 238 + (1920 - (w + 1)) / 2 + (x - 700) * k / 4;
		y = 48 + (1080 - (h + 1)) / 2 + (y - 46);
	}
	else
		return;
	if (x < 0)
		x = 0;
	if (y < 0)
		y = 0;
	GS_VAL = ((u64)h << 44) | ((u64)w << 32) | ((u64)mv << 27) | ((u64)mh << 23) | ((u64)y << 12) | (u64)x;
	n_conv++;
}

typedef u64 (*h_t)(u64, u64, u64, u64);
#define CALL(i)	(((h_t)(void *)&o[i])(a, b, c, d))

static u64 store(int i, u64 a, u64 b, u64 c, u64 d)
{
	REC(i, GS_VAL, b);
	if (i == R_SMODE1 && b == 8)
		prog = (u8)((GS_VAL >> 36) & 1);
	if (i == R_SMODE2 && b == 8 && (GS_VAL & 1))
		ffmd = (u8)((GS_VAL >> 1) & 1);	/* the game's own (INT 1) request only */
	if (i == R_SYNCV && b == 8)
		vdp = (u16)((GS_VAL >> 42) & 0x7ff);
	if (prog_fix && b == 8 && (prog || vdp == 1080))
	{
		if (prog && i == R_SMODE2 && (GS_VAL & 1))
		{
			GS_VAL &= ~1ULL;	/* INT off: progressive */
			n_sm2++;
		}
		if (i == R_DISP1 || i == R_DISP2)
			to_prog();
	}
	if ((i == R_DISP1 || i == R_DISP2) && moved && b == 8)
		shift();
	return CALL(i);
}

PS2EMU_HOOKED_FUNCTION(u64, gsm_pmode, (u64 a, u64 b, u64 c, u64 d)) { return store(R_PMODE, a, b, c, d); }
PS2EMU_HOOKED_FUNCTION(u64, gsm_smode1, (u64 a, u64 b, u64 c, u64 d)) { return store(R_SMODE1, a, b, c, d); }
PS2EMU_HOOKED_FUNCTION(u64, gsm_smode2, (u64 a, u64 b, u64 c, u64 d)) { return store(R_SMODE2, a, b, c, d); }
PS2EMU_HOOKED_FUNCTION(u64, gsm_syncv, (u64 a, u64 b, u64 c, u64 d)) { return store(R_SYNCV, a, b, c, d); }
PS2EMU_HOOKED_FUNCTION(u64, gsm_disp1, (u64 a, u64 b, u64 c, u64 d)) { return store(R_DISP1, a, b, c, d); }
PS2EMU_HOOKED_FUNCTION(u64, gsm_disp2, (u64 a, u64 b, u64 c, u64 d)) { return store(R_DISP2, a, b, c, d); }

/* CSR: the load handler leaves the EE's value at 0xE0, byte-reversed */
PS2EMU_HOOKED_FUNCTION(u64, gsm_csr, (u64 a, u64 b, u64 c, u64 d))
{
	u64 r = CALL(6);

	if (field_fix)
	{
		u64 v = __builtin_bswap64(LD_VAL);

		v = (v & ~0x2000ULL) | (((lr_tb() / TB_FIELD) & 1) << 13);
		LD_VAL = __builtin_bswap64(v);
	}
#if defined(LR_GSM_LOG)
	{
		u64 v = __builtin_bswap64(LD_VAL);

		rec(R_CSR, v, b);
		rec(R_CSR8, GS_VAL, b);
		if (v & 0x2000)
			n_f1++;
		if (v & 0x1000)
			n_nf1++;
		if ((v ^ csr_last) & 0x2000)
			n_ft++;
		csr_last = v;
	}
#endif
	return r;
}

static void *fn[7] =	/* writable: relocated */ { gsm_pmode, gsm_smode1, gsm_smode2, gsm_syncv, gsm_disp1, gsm_disp2, gsm_csr };

/* at stage2 entry (lr_opl.c lr_card_init), every OPL start: hooks in, every feature off */
int lr_gsm_install(void)
{
	int i, k;

	for (i = 0; i < 7; i++)
		for (k = 0; k < 5; k++)
			if (((u32 *)(u64)at[i])[k] != head[i][k])
			{
				lr_log("gsm: handler %x word %d is %08x, not %08x: not the gxemu this was written for; nothing hooked\n",
					at[i], k, ((u32 *)(u64)at[i])[k], head[i][k]);
				return -1;
			}
	for (i = 0; i < 7; i++)
		hook_function(at[i], fn[i], &o[i]);
	on = 1;
	lr_log("gsm: 7 handlers hooked (inactive until a game's settings come)\n");
	return 0;
}

/* G10g: gxemu's display struct (RE: D at 0x231A4E8, every field a u32 the display thread reads each frame) */
#define GX_D		0x231A4E8ULL
#define D32(o)	(*(volatile u32 *)(GX_D + (o)))

static void screen_apply(u32 out, u32 fit, u32 sm)
{
	static const u8 out_d[5] = { 0, 4, 3, 2, 1 };	/* Prism's output values -> D+0x14 */
	u32 o14 = D32(0x14), o18 = D32(0x18), o1c = D32(0x1C);

	if (!out && !fit && !sm)
		return;
	if (!D32(0x0C))
	{
		lr_log("gsm: screen settings not applied: gxemu's display is not up (D+0xC 0)\n");
		return;
	}
	if (fit)
		D32(0x18) = fit == 2 ? 1 : 0;
	if (sm)
		D32(0x1C) = sm == 2 ? 1 : 0;
	if (out && out <= 4 && D32(0x14) != out_d[out])
	{
		D32(0x14) = out_d[out];
		__asm__ volatile("sync");
		D32(0x10) = 0xFFFFFFFFu;	/* gxemu sends the new output */
	}
	lr_log("gsm: screen: output %u -> %u, fit %u -> %u, smoothing %u -> %u\n", o14, D32(0x14), o18, D32(0x18), o1c,
		D32(0x1C));
}

/* G10f: a game's own settings, from OPL for Prism at launch (LR_OPL_G + code, lr.h). GSM forcing a progressive mode
 * (6..9: the PS1 480p/576p and 480p/576p modes) or 1080i (11, 12) needs the FIELD fix and the window conversion here. */
void lr_gsm_game(u32 code)
{
	u32 vm = code & 31, gon = (code >> 5) & 1, out = (code >> 6) & 7, fit = (code >> 9) & 3, sm = (code >> 11) & 3;

	if (!on)
	{
		lr_log("gsm: game settings %x came, but nothing is hooked\n", code);
		return;
	}
	game_set = 1;
	prog_fix = field_fix = (u8)(gon && ((vm >= 6 && vm <= 9) || vm == 11 || vm == 12));
	wide = (u8)(fit == 2);
	lr_log("gsm: game settings %x: GSM %s mode %u (window + FIELD fix %s); PS3 output %u, fit %u, smoothing %u\n", code,
		gon ? "on" : "off", vm, prog_fix ? "on" : "off", out, fit, sm);
	screen_apply(out, fit, sm);	/* G10g */
}

/* G10f: the game's own H / V offsets (OPL's $GSMXOffset / $GSMYOffset do nothing on the E01), LR_OPL_GO + code */
void lr_gsm_offsets(int x, int y)
{
	if (!on)
		return;
	dx = x;
	dy = y;
	moved = (u8)(x || y);
	lr_log("gsm: game offsets dx %d dy %d\n", dx, dy);
}

#if defined(LR_GSM_LOG)
/* bench only: the trigger's keys switch features on at entry, without a game's settings */
void lr_gsm_bench(int x, int y, int move, int field, int pfix, int wd)
{
	dx = x;
	dy = y;
	moved = (u8)move;
	field_fix = (u8)field;
	prog_fix = (u8)pfix;
	wide = (u8)wd;
	lr_log("gsm: bench: DISPLAY shift %s dx %d dy %d; FIELD fix %s; window %s; wide %u; table %08x %08x\n",
		move ? "ON" : "off", dx, dy, field ? "ON" : "off", pfix ? "ON" : "off", wd, *(u32 *)0x6A0320ULL, *(u32 *)0x6A0340ULL);
}

/* a few lines per call; at most 24 calls, so the log keeps room */
void lr_gsm_dump(const char *tag)
{
	int i, k;

	if (!on || dumps >= 24)
		return;
	dumps++;
	lr_log("gsm %s: shifted %u; CSR FIELD=1 %u, FIELD flips %u, NFIELD=1 %u; prog %u ffmd %u vdp %u conv %u sm2 %u game %u\n",
		tag, n_moved, n_f1, n_ft, n_nf1, prog, ffmd, vdp, n_conv, n_sm2, game_set);
	for (i = 0; i < N_REG; i++)
	{
		reg_t *r = &rg[i];

		if (!r->n)
			continue;
		lr_log(" %s n %u sz %u last %016lx:", nm[i], r->n, r->sz, (unsigned long)r->last);
		for (k = 0; k < r->nd; k++)
			lr_log(" %lx", (unsigned long)r->v[k]);
		lr_log("\n");
	}
}
#endif
