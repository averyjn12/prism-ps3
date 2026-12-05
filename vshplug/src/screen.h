/* screen.h: finding, pausing, reading and writing the XMB's screen from inside VSH.
 *
 * The method is webMAN's (VSH menu blitting.c, feat/xmb_savebmp.h) and was confirmed on the CECHE01 by
 * mod3 on 2026-11-25: 1920 x 1080, pitch 8192, buffer at 0xCE500000. Those numbers are ASKED FOR every
 * time; nothing here assumes them. Note the pitch: it is wider than width * 4.
 *
 * WHICH BUFFER (learned 2026-11-25 20:25, Bananafuzzbuddy at the TV): the XMB has two buffers, one frame apart
 * (0xCE500000 and 0xCDC80000 were both seen), and the value at 0x60201104 moves between them. Asked for
 * BEFORE the pause it named the buffer the XMB was still drawing into: our panel went there, the screen
 * copy showed it, and the TV did not. webMAN's menu pauses first and asks then (main.c: rsx_fifo_pause(1),
 * then init_graphic). So: screen_pause(1), THEN screen_query(), then draw. An address from before the
 * pause is good for nothing but a log line.
 *
 * AND NOT STRAIGHT AFTER THE PAUSE (2026-11-25 23:07, Bananafuzzbuddy at the TV: mod15's bar opened, took eight presses,
 * and was not on the TV). The probe mod16 then measured it (23:15): in 6 of 10 pauses the value at 0x60201104
 * changed ONCE, 5 to 10 ms after the pause, and stayed; those were exactly the pauses before which the word
 * in front of it (0x60201100, the head's flip flags) had bit 0x40000000 set. So a frame the XMB had already
 * handed over still goes on the TV at the next vertical blank, pause or not, and a value read before that
 * names the buffer that is about to leave the TV. (webMAN's menu sets up its memory and font between its
 * pause and its read: time enough.) So: screen_pause(1), screen_settle(), THEN screen_query().
 * THAT THE SETTLED BUFFER IS THE ONE ON THE TV HAS STILL NOT BEEN SEEN BY ANYONE: every "works" before this
 * rested on our own copy of the buffer we had drawn into.
 *
 * Rules (emu_run.py enforces them):
 *   - ask for the buffer (screen_query) AFTER screen_pause(1) and screen_settle(), every time;
 *   - touch the buffer only between screen_pause(1) and screen_pause(0);
 *   - never leave the drawing paused: the XMB stays frozen until it is continued;
 *   - stay inside 0 <= x < w, 0 <= y < h.
 */
#ifndef SCREEN_H
#define SCREEN_H

#include "plug_util.h"

extern u64 getDisplayWidth(void);
extern u64 getDisplayHeight(void);
extern u64 getDisplayPitch(u32 *pitch, u32 *unk);

#define SC_RSX_CONTEXT_ATTRIBUTE 674
#define RSX_CTX                  0x55555555ULL
#define RSX_PAUSE                2
#define RSX_CONTINUE             3
#define LOCAL_MEMORY_BASE        0xC0000000u
#define FB_OFFSET_AT             0x60201104u
#define FB_FLAGS_AT              0x60201100u     /* the word before it: the display head's flip flags */
#define FB_FLIP_WAITING          0x40000000u     /* a finished frame is waiting for the next vertical blank */
#define SETTLE_USEC              10000
#define SETTLE_SAME              5               /* 50 ms without a change: three vertical blanks */
#define SETTLE_MAX               50              /* give up after half a second */
#define SCREEN_MAX_W             1920
#define SCREEN_MAX_H             1080
#define SCREEN_COPY_STEP         4

struct screen {
	u32 w, h, pitch, unk, start;
	u32 sane;
};

static void screen_pause(int on)
{
	lv2sc(SC_RSX_CONTEXT_ATTRIBUTE, RSX_CTX, on ? RSX_PAUSE : RSX_CONTINUE, 0, 0, 0, 0);
}

/* After screen_pause(1): wait until the buffer on the TV has stopped changing. Returns the number of 10 ms
   steps it took (5 at least; SETTLE_MAX means it never settled, and the buffer may then be the wrong one). */
static u32 screen_settle(void)
{
	u32 last = *(volatile u32 *)(u64)FB_OFFSET_AT, same = 0, steps = 0, now;

	while (steps < SETTLE_MAX) {
		lv2sc(SC_TIMER_USLEEP, SETTLE_USEC, 0, 0, 0, 0, 0);
		steps++;
		now = *(volatile u32 *)(u64)FB_OFFSET_AT;
		if (now != last || (*(volatile u32 *)(u64)FB_FLAGS_AT & FB_FLIP_WAITING)) {
			last = now;
			same = 0;
		} else if (++same >= SETTLE_SAME) {
			break;
		}
	}
	return steps;
}

static void screen_query(struct screen *s)
{
	u32 pitch = 0, unk = 0;

	s->w = (u32)getDisplayWidth();
	s->h = (u32)getDisplayHeight();
	getDisplayPitch(&pitch, &unk);
	s->pitch = pitch;
	s->unk = unk;
	s->start = LOCAL_MEMORY_BASE + *(volatile u32 *)(u64)FB_OFFSET_AT;
	s->sane = !(s->w < 480 || s->w > SCREEN_MAX_W || s->h < 480 || s->h > SCREEN_MAX_H
	            || (s->w % SCREEN_COPY_STEP) || (s->h % SCREEN_COPY_STEP)
	            || s->pitch < s->w * 4 || s->pitch > 4 * 4096 || (s->pitch & 3)
	            || s->start < LOCAL_MEMORY_BASE || s->start > 0xCF000000u);
}

static inline volatile u32 *screen_line(const struct screen *s, u32 y)
{
	return (volatile u32 *)(u64)(s->start + y * s->pitch);
}

/* Copy every 4th pixel of every 4th line to a file. Call it with the drawing PAUSED. Returns lines written. */
static u32 screen_copy_to_file(const struct screen *s, const char *path)
{
	u32 row[SCREEN_MAX_W / SCREEN_COPY_STEP];
	u32 x, y, lines = 0;
	s32 fd = -1;
	u64 wrote;

	if ((s32)cellFsOpen(path, O_WRONLY | O_CREAT | O_TRUNC, &fd, 0, 0) != 0)
		return 0;
	for (y = 0; y < s->h; y += SCREEN_COPY_STEP) {
		const volatile u32 *line = screen_line(s, y);
		for (x = 0; x < s->w; x += SCREEN_COPY_STEP)
			row[x / SCREEN_COPY_STEP] = line[x];
		cellFsWrite(fd, row, (s->w / SCREEN_COPY_STEP) * 4, &wrote);
		lines++;
	}
	cellFsClose(fd);
	return lines;
}

/* A filled rectangle. The caller keeps it inside the screen; nothing is clipped here on purpose, so that
   a wrong rectangle fails the stand-in instead of being silently cut. */
static void screen_fill(const struct screen *s, u32 x0, u32 y0, u32 w, u32 h, u32 argb)
{
	u32 x, y;

	for (y = y0; y < y0 + h; y++) {
		volatile u32 *line = screen_line(s, y);
		for (x = x0; x < x0 + w; x++)
			line[x] = argb;
	}
}

static void screen_log(const char *module, const struct screen *s)
{
	static const char *const keys[] = { " w=", " h=", " pitch=", " unk=", " start=" };
	u32 v[5];

	v[0] = s->w; v[1] = s->h; v[2] = s->pitch; v[3] = s->unk; v[4] = s->start;
	log_kv(module, "screen", 5, keys, v);
}

#endif
