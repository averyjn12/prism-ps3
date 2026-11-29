/* prism_stream.h (OPL for Prism, G1X, 2026-11-28): the in-game build of prism_bd reads the emulated disc by raw
 * drive commands (READ N-command 0x06, DMA channel 3 polled; OPL-G0 / G1 on the E01). This file is that reading,
 * with STREAMS, shared by prism_bd.c (PRISM_BD_INGAME) and the G1X bench module (lr/opl/g1x), so the bench tests
 * the very code the game runs.
 *
 * Why: the PS3's emulator hands a command to the helper in 128-sector calls and paces the FIRST call of every
 * command at ~7.2 MB/s; later calls of the same command go at the helper's speed (G1T / G1U: 4096-sector commands
 * fed in 16-sector DMA pieces reached 54 MB/s synthetic). OPL in game asks for 10-32 sectors at a time, so every
 * request was a new, paced command. Here a request that carries on where the last one ended opens ONE command of
 * ST_N sectors (not past the window's end), and later requests that keep going sequentially are fed from it by
 * re-arming the DMA into each request's own buffer: the drive waits, its data held, between requests (G1U tested
 * pauses of 200 us; G1X tests longer). A request anywhere else first DRAINS the open command (its remaining
 * sectors read into a scratch sector and dropped, so every command ends the normal way) and is read plain. A
 * run's commands start at ST_MIN sectors and double while it goes on, up to ST_N, so a jump costs at most what
 * the last command still held. ps_breaks = 1 breaks instead (CDVD register 07 = 1, as sceCdBreak): the PCSX2
 * stand-in (11-28) left its drive busy for good after a break, so it is off unless a bench turns it on.
 * G1X b (11-28): a game that alternates between two places on the disc every few requests loses with streams
 * (each switch cuts a command whose paced first part was mostly unused: 5.6 MB/s against 6.95 plain), so a run
 * must be ps_need requests long before a stream opens: a stream cut short by a jump doubles ps_need
 * (up to ST_NEED_MAX), one used to its end halves it (down to 1).
 * G3 on the E01 (11-28): GTA SA hung at its start with streams on and ran with them off. The first guess: OPL's
 * in-game cdvdman busy-waits with no timeout for S-commands of its own (the clock, ...), and an open command of ours
 * holds them up. So an open command is never left alone for long: a timer (PS_IDLE_US after the request that left
 * it open) breaks it if no request came meanwhile, in interrupt context, so it fires even while some thread spins
 * on the drive. (11-29: that guess was RULED OUT on the console by G1X f, OPL's clock S-command completing in
 * 100 us with a stream open; cdvdman_writeSCmd touches only registers 16-18. The hang was the IOP reboot below.
 * The timer stays for the IOP's next owner that has no ps_init: a game's own exit goes through ee_core's
 * IGR_Exit without oplIGRShutdown, into the BIOS's modules. In GTA SA's start, 4 ms carries 61% of the sectors
 * in a stream and 10-20 ms 77% (DESIGN.md, "11-29 night"): PS_IDLE_US=20000 is the G3R_I20 test build.)
 * After ST_FAIL_MAX failures streaming stays off.
 * G3 TRACE (opl3e-trace, 11-28 ~23:15): the hang was an IOP REBOOT. A game's IOP image is read through this driver
 * by UDNL, which reboots the IOP the moment the read ends; the stream it came through was still open in the drive
 * (the idle timer died with the old IOP kernel), and the next instance of this driver, started by the reboot, never
 * got a command through: its header read never reached the helper, so it never connected, and OPL waited for its
 * device for good. So a new instance first ends what an old one left (ps_init), and the driver retries its header
 * once after a break (prism_bd.c).
 * DPCR (11-29, the PCSX2 end-to-end stand-in): nothing here ever ENABLED DMA channel 3. The BIOS's cdvdman does (its
 * own DMA), so the bench always had it; OPL's in-game cdvdman never uses DMA, so in game it was off. PCSX2 starts an
 * IOP DMA only when its DPCR bit is set (IopHw.h DmaExec): a command's data that is already there is taken anyway,
 * but a stream that had parked waiting for its next request never resumed, and the read timed out. Real IOP
 * hardware needs the bit as well. ps_init sets it (read-modify-write with interrupts held off, as dmacman does).
 *
 * Licence: Academic Free License 3.0, as OPL (../LICENSE_OPL_AFL-3.0.txt). */
#ifndef PRISM_STREAM_H
#define PRISM_STREAM_H

#define CDVD		((volatile u8 *)0xBF402000)
#define DMA3_MADR	(*(volatile u32 *)0xBF8010B0)
#define DMA3_BCR	(*(volatile u32 *)0xBF8010B4)
#define DMA3_CHCR	(*(volatile u32 *)0xBF8010B8)
#define DMA_DPCR	(*(volatile u32 *)0xBF8010F0)	/* 4 bits a channel: bit 3 of each = enabled (channel 3: 0x8000) */
#ifndef SPIN_MAX
#define SPIN_MAX	20000000u
#endif
#ifndef ST_N
#define ST_N		1024u	/* sectors in one streamed command (2 MB); 0 = no streams */
#endif
#ifndef ST_MIN
#define ST_MIN		64u	/* the first command of a run: a jump soon after costs at most this (the PCSX2 stand-in, 11-28: 256 drained ~3x the data read when two runs interleave) */
#endif
#define ST_FAIL_MAX	4u
#ifndef PS_IDLE_US
#define PS_IDLE_US	4000u	/* an open command left alone this long is broken (0 = never) */
#endif
#define ST_NEED_MAX	8u

/* what a caller (the bench) may read back */
static struct
{
	u32 plain, opened, fed, broken, completed, fails, timeouts, drained, idled;
	u32 init_status, init_drained, init_broke;	/* ps_init: register 05 at the start, sectors it drained, 1 if it broke */
} ps;

/* the window's last sector + 1 (prism_bd sets it: W + N) */
static u32 ps_limit = 0xffffffffu;
static u32 ps_open, ps_next, ps_left, ps_prev_end = 0xffffffffu;
#ifndef PS_SPEED
#define PS_SPEED	133u	/* what sceCdRead0 sends for a DVD (G0S: the PS3's emulator ignores it). PCSX2 does not: it reads
			 * 133 (0x85) as speed x24, which it refuses on a DVD (error 0x22, CDVD.cpp N_CD_READ, 11-29), so its
			 * stand-in builds pass -DPS_SPEED=131u (x4) */
#endif
static u8 ps_speed = PS_SPEED;
static u8 ps_on = 1, ps_breaks;
static u32 ps_len = ST_MIN;
static u32 ps_seq, ps_need = 1, ps_start, ps_cmdlen;	/* requests in a row; needed; the open command */
static u8 ps_scratch[2048] __attribute__((aligned(64)));
static volatile u8 ps_inside;	/* a request is being served: the timer leaves the drive alone */
static volatile u8 ps_alarm_set;
static iop_sys_clock_t ps_idle_clk;

static int ps_wait_ready(void)
{
	u32 t;

	for (t = 0; (CDVD[0x05] & 0xC0) != 0x40; t++)
		if (t > SPIN_MAX)
			return -1;
	return 0;
}

static int ps_wait_dma(void)
{
	u32 t;

	for (t = 0; DMA3_CHCR & 0x01000000; t++)
		if (t > SPIN_MAX)
			return -1;
	return 0;
}

static void ps_arm(void *buf, u32 n)
{
	DMA3_CHCR = 0;
	(void)DMA3_CHCR;
	DMA3_MADR = (u32)buf & 0x1FFFFFFF;
	DMA3_BCR = ((n * 16) << 16) | 32;
	DMA3_CHCR = 0x41000200;
}

/* stop whatever command is running: break it, wait for the drive (no stream is open afterwards) */
static void ps_break(void)
{
	CDVD[0x07] = 1;
	DMA3_CHCR = 0;
	(void)DMA3_CHCR;
	ps_wait_ready();
	ps_open = 0;
}

/* the open command's remaining sectors read into the scratch sector and dropped, then its end: 0 or -1 */
static int ps_finish(void);

static int ps_drain(void)
{
	while (ps_left)
	{
		ps_arm(ps_scratch, 1);
		if (ps_wait_dma())
		{
			ps.timeouts++;
			ps_break();
			return -1;
		}
		ps_left--;
		ps_next++;
		ps.drained++;
	}
	return ps_finish();
}

/* A NEW INSTANCE, before its first command (G3, 11-28: an IOP reboot in the middle of a stream). While the drive is
 * busy, the command an old instance left is read on into the scratch sector and dropped, one sector at a time, as
 * ps_drain does, but with the count unknown: it ends when the drive is ready again (a sector's DMA that never comes
 * while the drive turns ready is stopped). If the drive is still busy after PS_INIT_MAX sectors, or no data comes
 * for SPIN_MAX polls, the command is broken. Draining comes first because it is how every command here ends on
 * every console and on the PCSX2 stand-in; a break is proven on the E01 only. 0: the drive is ready. */
#define PS_INIT_MAX	8192u	/* sectors: more than any command this driver opens (ST_N) */

static int ps_ready_now(void)
{
	return (CDVD[0x05] & 0xC0) == 0x40;
}

/* DMA channel 3 (CDVD) enabled in DPCR: see the top of this file */
static void ps_dma_on(void)
{
	int st;

	CpuSuspendIntr(&st);
	DMA_DPCR |= 0x8000u;
	CpuResumeIntr(st);
}

static int ps_init(void)
{
	u32 n, t;

	ps_dma_on();
	ps.init_status = CDVD[0x05];
	for (n = 0; n < PS_INIT_MAX && !ps_ready_now(); n++)
	{
		ps_arm(ps_scratch, 1);
		for (t = 0; (DMA3_CHCR & 0x01000000) && !ps_ready_now() && t <= SPIN_MAX; t++)
			;
		if (DMA3_CHCR & 0x01000000)
		{
			/* no sector came: either the command just ended (ready), or nothing will come (break below) */
			DMA3_CHCR = 0;
			(void)DMA3_CHCR;
			break;
		}
		ps.init_drained++;
	}
	if (!ps_ready_now())
	{
		ps.init_broke = 1;
		ps_break();
	}
	ps_open = 0;
	return ps_ready_now() ? 0 : -1;
}

/* the open command ended before its time: drained (or broken, ps_breaks); nothing is open afterwards */
static int ps_stop(void)
{
	if (!ps_open)
		return 0;
	ps_len = ST_MIN;	/* the next run starts short again */
	if (ps_need < ST_NEED_MAX)
		ps_need *= 2;	/* cut short by a jump: runs here end early (G1X c stand-in: the half-used test seldom fired) */
	if (ps_breaks)
	{
		ps_break();
		return 0;
	}
	return ps_drain();
}

/* one command of total sectors at lsn; the first n of them by DMA into buf (the rest wait for ps_feed) */
static int ps_command(u32 lsn, u32 total, u32 n, void *buf)
{
	u8 p[11];
	int i;

	if (ps_wait_ready())
		return -1;
	if (DMA3_CHCR & 0x01000000)
		CDVD[0x07] = 1;
	CDVD[0x06] = 128;
	ps_arm(buf, n);
	*(u32 *)&p[0] = lsn;
	*(u32 *)&p[4] = total;
	p[8] = 0;		/* trycount */
	p[9] = ps_speed;
	p[10] = 0;		/* 2048-byte sectors */
	for (i = 0; i < 11; i++)
		CDVD[0x05] = p[i];
	CDVD[0x04] = 0x06;
	if (ps_wait_dma())
	{
		ps.timeouts++;
		ps_break();
		return -1;
	}
	return 0;
}

/* the end of a command: the drive ready again, no error */
static int ps_finish(void)
{
	ps_open = 0;
	if (ps_wait_ready())
	{
		ps.timeouts++;
		ps_break();
		return -1;
	}
	ps.completed++;
	return (DMA3_CHCR & 0x01000000) || CDVD[0x06] ? -1 : 0;
}

/* a plain command: exactly these sectors */
static int ps_plain(u32 lsn, u32 n, void *buf)
{
	ps.plain++;
	if (ps_command(lsn, n, n, buf))
		return -1;
	return ps_finish();
}

static int ps_fail(void)
{
	if (ps_open)
		ps_break();
	ps_len = ST_MIN;
	ps.fails++;
	if (ps.fails >= ST_FAIL_MAX)
		ps_on = 0;
	ps_prev_end = 0xffffffffu;
	return -1;
}

/* the idle timer, in interrupt context: the game went quiet with a command of ours open; end it so the drive
 * is free for anyone else. The next request waits for the drive to be ready (ps_command) and carries on. */
static unsigned int ps_idle(void *arg)
{
	(void)arg;
	ps_alarm_set = 0;
	if (ps_open && !ps_inside)
	{
		CDVD[0x07] = 1;
		DMA3_CHCR = 0;
		ps_open = 0;
		ps_len = ST_MIN;
		ps.idled++;
	}
	return 0;
}

static int ps_read2(u32 lsn, u32 n, void *buf);

/* n sectors at lsn into buf (word aligned): 0, or -1 (nothing open afterwards; the caller may try again) */
static int ps_read(u32 lsn, u32 n, void *buf)
{
	int r;

	ps_inside = 1;
	if (ps_alarm_set)
	{
		CancelAlarm(ps_idle, NULL);
		ps_alarm_set = 0;
	}
	r = ps_read2(lsn, n, buf);
	if (ps_open && PS_IDLE_US)
	{
		USec2SysClock(PS_IDLE_US, &ps_idle_clk);
		if (SetAlarm(&ps_idle_clk, ps_idle, NULL) == 0)
			ps_alarm_set = 1;
		else if (ps_stop())	/* no timer: never leave a command open */
			r = ps_fail();
	}
	ps_inside = 0;
	return r;
}

static int ps_read2(u32 lsn, u32 n, void *buf)
{
	u8 *out = (u8 *)buf;

	ps_seq = (lsn == ps_prev_end) ? ps_seq + 1 : 0;
	if (ps_open && lsn != ps_next)
	{
		ps.broken++;
		if (ps_stop())	/* a read elsewhere */
			return ps_fail();
	}
	while (n)
	{
		u32 k;

		if (ps_open)
		{
			/* carry on: this request's sectors straight from the open command */
			k = n < ps_left ? n : ps_left;
			ps_arm(out, k);
			if (ps_wait_dma())
			{
				ps.timeouts++;
				return ps_fail();
			}
			ps.fed++;
			ps_next += k;
			ps_left -= k;
			if (!ps_left)
			{
				if (ps_need > 1)
					ps_need /= 2;	/* used to its end: runs here are long */
				if (ps_finish())
					return ps_fail();
			}
		}
		else if (ST_N && ps_on && lsn == ps_prev_end && ps_seq >= ps_need && lsn + (ps_len < ST_N ? ps_len : ST_N) <= ps_limit &&
			 n < (ps_len < ST_N ? ps_len : ST_N))
		{
			/* a run: one long command from here, this request's part first */
			u32 len = ps_len < ST_N ? ps_len : ST_N;

			k = n;
			if (ps_command(lsn, len, k, out))
				return ps_fail();
			ps.opened++;
			ps_open = 1;
			ps_start = lsn;
			ps_cmdlen = len;
			ps_next = lsn + k;
			ps_left = len - k;
			if (ps_len < ST_N)
				ps_len *= 2;	/* the run goes on: the next command is longer */
		}
		else
		{
			k = n;
			if (ps_plain(lsn, k, out))
				return ps_fail();
		}
		out += k * 2048;
		lsn += k;
		n -= k;
		ps_prev_end = lsn;
	}
	return 0;
}

#endif
