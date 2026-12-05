/* OPL for Prism, gate OPL-G1 (2026-11-28): the OPL helper's card layer. Built INSTEAD of lr_card.c
 * and lr_fs.c when the Makefile is given LR_OPL=1 (lr/opl/DESIGN.md). The emulator wiring
 * (gxemu/main.c, hwemu/main.c) and the USB / controller code are the same objects as in the
 * card-game helper.
 *
 * Trigger: the same one-shot file (LR_CFG_FILE) or the carrier's marker at LR_MARK_OFF, with
 *     PRISMLR1
 *     mode=opl
 *     lun=N            (optional; the slot Prism picked)
 * Any other mode, or no trigger: nothing is touched and the carrier is served as it is.
 *
 * In mode=opl the carrier keeps running from the hard disk and the disc is reported full size
 * (lr_iso_take returns 2, as the launcher does). Disc sectors:
 *     0 .. LR_OPL_W              the carrier, as Cobra serves it
 *     LR_OPL_W .. +LR_OPL_N      the card window: 2048 bytes = four 512-byte card blocks, from
 *                                window k's start (k x LR_OPL_N x 2048 bytes into the card)
 *     LR_OPL_C .. +LR_OPL_K      command sectors: reading C + k selects window k and returns the
 *                                header (layout in lr.h, little-endian, the PS2's byte order)
 *     LR_OPL_T .. +LR_OPL_TN     tuning sectors (G1S, 11-28): reading T + x sets tuning x (card
 *                                blocks per command, read-ahead cache on/off) and returns the header
 *     anything else              zeroes
 * Each header read ends a "step": the header carries that step's call count and times (lr.h).
 * The card is only ever READ. A read error re-enumerates the card (as lr_card.c); if that fails,
 * the window serves zeroes and the header's state says why. */
#include <ps2emu/ps2emu.h>
#include <ps2emu/libc.h>
#include <ps2emu/io.h>
#include <ps2emu/symbols.h>
#include "lr.h"

#if !defined(LR_OPL)
#error "lr_opl.c is the OPL helper's card layer: build it with LR_OPL=1"
#endif

#define CFG_SZ		512
#define MAX_RECOVER	3
#define LR_STAT_MS	60000ULL

static struct
{
	u8 valid, opl, keep;
	int lun;
#if defined(LR_GSM_LOG)
	u8 gsm_log, gsm_move, gsm_field, gsm_prog, gsm_wide;
	int gsm_dx, gsm_dy;
#endif
} cfg;

static int carrier_fd = -1;
static u8 opl_on, card_ready;
static int card_r = LR_E_STATE;
static u32 cur_k;
static u32 saved_blocks;

/* G12 (11-30, every card at once): each LUN's medium as first found (0 = none), its state while it is not the current
 * one, and its own window (v3 layout). The current LUN's live state is card_ready / card_r; the default LUN (the
 * trigger's lun if ready, else the first ready) serves the old layout. v3: the layout the last command sector chose. */
static u32 lun_blk[LR_OPL_LUNS], lun_k[LR_OPL_LUNS];
static int lun_st[LR_OPL_LUNS];
static int dlun = -1, cur_lun = -1;
static u8 v3;

static struct
{
	u32 reads, cmds, errs, recov, max_us;
	u64 bytes, tb;
} st;

/* G1S (11-28): one step's numbers, reported and cleared by each header read (lr.h, version 2) */
static struct
{
	u32 calls, sectors, min_sec, max_sec, card_cmds, hit, fetched, n_short, n_long, pf_started, pf_used, pf_failed;
	u32 st_opened, st_drained, st_failed, st_dropped;
	u64 busy, card, first, last, copy, g_short, g_long, pf_wait, st_wait;
} sp;
static u8 sp_clear;

/* tuning (lr.h LR_OPL_T) and the read-ahead cache: card blocks [c_lba, c_lba + c_n) sit at
 * lr_dma + LR_OPL_BUF_OFF while c_ok. Card byte offsets, so a window switch does not touch it. */
static u32 tune, ra = LR_OPL_RA_DEF;
static u8 cache_on, c_ok, synth, fused, pf_on, pf_pend;
static u32 pf_lba, pf_n;
static u8 c_pf;	/* the cache line came from a prefetch and no call has used it yet */
static u32 c_lba, c_n;

/* G1W stream (tuning bit 10, lr.h): a READ(10) whose data stage is open. The device sends block s_next next and
 * s_left blocks are still to come; s_pend: a piece of s_pn blocks is in flight into the card buffer.
 * opl3e (G1X on the E01, 11-28): by default a stream is ONE READ for the rest of one emulator call, ended inside
 * it: the PS3's reader drops a READ whose data waits ~20-200 ms between calls (a STALL in the data stage), and a
 * jump never has anything to drain. s_span (bits 11-14 set) keeps G1W's streams across calls: opened only for a
 * call that carries on where the last one ended (last_end), so random reads cost what they did. */
static u8 st_on, s_open, s_pend, s_span, s_drops;	/* s_drops: in a row, no good stream between */
static u32 s_next, s_left, s_pn, s_len = LR_OPL_ST_MIN, s_max = LR_OPL_ST_MAX_DEF;
static u64 last_end = ~0ULL;

static int starts(const char *s, const char *key)
{
	while (*key)
	{
		if (*s++ != *key++)
			return 0;
	}
	return 1;
}

#if defined(LR_GSM_LOG)
static int num(char **pp)
{
	char *p = *pp;
	int s = 1, v = 0;

	if (*p == '-')
	{
		s = -1;
		p++;
	}
	while (*p >= '0' && *p <= '9')
		v = v * 10 + (*p++ - '0');
	*pp = p;
	return s * v;
}
#endif

static int cfg_read(int fd, u64 off, u64 size)
{
	char buf[CFG_SZ + 1];
	char *p, *end;

	if (size > CFG_SZ)
		size = CFG_SZ;
	memset(buf, 0, sizeof(buf));
	if (size < 16 || ufs_read(fd, off, buf, size) <= 0 || !starts(buf, "PRISMLR1"))
		return 0;
	buf[size] = 0;

	for (p = buf; *p; p = end)
	{
		for (end = p; *end && *end != '\n'; end++)
			;
		if (*end)
			*end++ = 0;
		if (starts(p, "mode="))
			cfg.opl = starts(p + 5, "opl");
		else if (starts(p, "lun=") && p[4] >= '0' && p[4] <= '7')
			cfg.lun = p[4] - '0';
		else if (starts(p, "keep=1"))
			cfg.keep = 1;
#if defined(LR_GSM_LOG)
		else if (starts(p, "gsmlog=1"))
			cfg.gsm_log = 1;
		else if (starts(p, "gsmfield=1"))
			cfg.gsm_field = 1;
		else if (starts(p, "gsmp=1"))
			cfg.gsm_prog = 1;
		else if (starts(p, "gsmwide=1"))
			cfg.gsm_wide = 1;
		else if (starts(p, "gsm="))
		{
			/* G10 probe: gsm=<dx>,<dy> (signed): added to DISPLAY1/2's DX / DY (lr_gsm.c) */
			char *q = p + 4;

			cfg.gsm_dx = num(&q);
			if (*q == ',')
				q++;
			cfg.gsm_dy = num(&q);
			cfg.gsm_move = 1;
		}
#endif
	}
	return 1;
}

static void cfg_load(void)
{
	const char *src = "trigger";
	int fd = ufs_open(0, LR_CFG_FILE);

	cfg.valid = cfg.opl = cfg.keep = 0;
	cfg.lun = -1;
#if defined(LR_GSM_LOG)
	cfg.gsm_log = cfg.gsm_move = cfg.gsm_field = cfg.gsm_prog = cfg.gsm_wide = 0;
	cfg.gsm_dx = cfg.gsm_dy = 0;
#endif
	if (fd >= 0)
	{
		cfg.valid = (u8)cfg_read(fd, 0, lr_file_size(fd));
		if (cfg.valid && !cfg.keep)
		{
			char x = 'x';

			ufs_write(fd, 0, &x, 1);
		}
		ufs_close(fd);
	}
	if (!cfg.valid && carrier_fd >= 0)
	{
		src = "carrier";
		cfg.valid = (u8)cfg_read(carrier_fd, LR_MARK_OFF, CFG_SZ);
	}
	if (cfg.valid)
		lr_log("cfg: %s opl %d lun %d keep %d\n", src, cfg.opl, cfg.lun, cfg.keep);
	else
		lr_log("cfg: none, nothing touched\n");
}

static int bring_up(int first)
{
	int r;

	if (!lr_emu_usb_started())
	{
		lr_log("opl: the emulator's USB is not up at stage2 entry\n");
		return LR_E_STATE;
	}
	if (first)
	{
		r = lr_hc_attach();
		if (r)
			return r;
	}
	r = lr_hc_port_reset();
	if (r)
		return r;
	r = lr_usb_enumerate();
	if (r)
		return r;

	/* G12: every LUN. Recovery takes the current LUN's medium again (card_recover compares its size); the first
	 * bring-up records them all and makes the default one current. */
	{
		u32 blk[LR_OPL_LUNS];
		int l;

		memset(blk, 0, sizeof(blk));
		r = lr_msc_scan(blk, (int)LR_OPL_LUNS, first ? LR_MSC_WAIT_FIRST : LR_MSC_WAIT_AGAIN);
		if (r < 0)
			return r;
		if (!first)
		{
			if (cur_lun < 0 || !blk[cur_lun])
				return LR_E_NOMEDIUM;
			lr_lun = cur_lun;
			lr_blk_count = blk[cur_lun];
			return 0;
		}
		memcpy(lun_blk, blk, sizeof(blk));
		memset(lun_k, 0, sizeof(lun_k));
		dlun = -1;
		for (l = (int)LR_OPL_LUNS - 1; l >= 0; l--)
		{
			lun_st[l] = lun_blk[l] ? 0 : LR_E_NOMEDIUM;
			if (lun_blk[l])
				dlun = l;
		}
		if (cfg.lun >= 0 && cfg.lun < (int)LR_OPL_LUNS && lun_blk[cfg.lun])
			dlun = cfg.lun;
		lr_log("opl: cards: lun 0 %u, lun 1 %u, lun 2 %u blocks; default lun %d\n", lun_blk[0], lun_blk[1], lun_blk[2], dlun);
		cur_lun = dlun;
		if (dlun < 0)
			return LR_E_NOMEDIUM;
		lr_lun = dlun;
		lr_blk_count = lun_blk[dlun];
		return 0;
	}
}

void lr_carrier(int fd)
{
	carrier_fd = fd;
}

#if defined(PS2HWEMU)
/* a01c (11-29, the CECHA01 field log; lr_hc.c lr_hc_emu_bt_up): while the emulator's Bluetooth is not addressed, the
 * reader is left alone (our queue heads are in the ring, nothing is sent). The card comes up on the first PS2 read that
 * finds the BT addressed, or after LR_OPL_BT_WAIT_MS, or at once when the PS2 asks for the card (a window or command
 * sector: OPL's driver is starting). The last two log that the BT was NOT addressed: the old hazard, kept as a fallback. */
#define LR_OPL_BT_WAIT_MS	8000u	/* the OPL helper waits without blocking: longer */
static u8 card_wait;
static u64 wait_t0;

static void card_up(const char *why)
{
	card_wait = 0;
	lr_log("opl: card brought up %u ms after entry: %s\n", (u32)((lr_tb() - wait_t0) / LR_TB_PER_MS), why);
	card_r = bring_up(1);
	card_ready = (card_r == 0);
	saved_blocks = lr_blk_count;
	lr_log("opl: card %d, %u blocks; window at %u (+%u), commands at %u\n", card_r, lr_blk_count, LR_OPL_W, LR_OPL_N,
		LR_OPL_C);
	lr_log_flush();
}

static void card_wait_step(int need)
{
	if (lr_hc_emu_bt_up())
		card_up("the emulator's Bluetooth is addressed");
	else if (need)
		card_up("the PS2 asked for the card first; the emulator's Bluetooth is NOT addressed");
	else if (lr_tb() - wait_t0 > (u64)LR_OPL_BT_WAIT_MS * LR_TB_PER_MS)
		card_up("waited the limit; the emulator's Bluetooth is NOT addressed");
}
#endif

void lr_card_init(void)
{
	cfg_load();
	lr_log_flush();
	if (!cfg.valid || !cfg.opl)
		return;

	opl_on = 1;
#if defined(LR_GA)
	{
		/* 12-04 (a session; approved by a session for LR_GA builds only): game audio into the headset, the USB frame
		 * walker hooked at entry like the GSM handlers (lr_usbcen.c ga_*) */
		int lr_usbcen_install(void);

		lr_usbcen_install();
	}
#endif
#if defined(LR_GSM)
	/* G10f: hooks in at entry for every OPL start; inactive until the game's settings come (LR_OPL_G) */
	if (lr_gsm_install() == 0)
	{
#if defined(LR_GSM_LOG)
		if (cfg.gsm_log || cfg.gsm_move || cfg.gsm_field || cfg.gsm_prog)
			lr_gsm_bench(cfg.gsm_dx, cfg.gsm_dy, cfg.gsm_move, cfg.gsm_field, cfg.gsm_prog, cfg.gsm_wide);
#endif
	}
#endif
#if defined(PS2HWEMU)
	if (lr_emu_usb_started() && lr_hc_attach() == 0 && !lr_hc_emu_bt_up())
	{
		card_wait = 1;
		wait_t0 = lr_tb();
		card_r = LR_E_STATE;
		card_ready = 0;
		lr_log("opl: the emulator has not addressed its Bluetooth yet (no bulk queue head at 29..31): the card waits\n");
		lr_log_flush();
		return;
	}
#endif
	card_r = bring_up(1);
	card_ready = (card_r == 0);
	saved_blocks = lr_blk_count;
	lr_log("opl: card %d, %u blocks; window at %u (+%u), commands at %u\n", card_r, lr_blk_count, LR_OPL_W, LR_OPL_N,
		LR_OPL_C);
	lr_log_flush();
}

int lr_iso_take(u64 *size, int *is_cd, int *is_raw)
{
	(void)size;
	(void)is_cd;
	(void)is_raw;
	return opl_on ? 2 : 0;
}

int lr_event(const u8 *cmd, u8 *out)
{
	(void)cmd;
	(void)out;
	return 0;
}

void lr_swap_tick(void)
{
}

static void put32(u8 *p, u32 v)
{
	p[0] = (u8)v;
	p[1] = (u8)(v >> 8);
	p[2] = (u8)(v >> 16);
	p[3] = (u8)(v >> 24);
}

#if defined(LR_OPL_TRACE)
/* G2 diagnosis (11-28): on the E01 OPL listed no games with this helper running, and the log's counters
 * cannot say why (DESIGN.md "G2 console try 2"). Every PS2 read past the carrier is recorded in
 * LR_TRACE_FILE, written at once (open, write, close: the session may end at any moment). The file must
 * pre-exist at LR_TRACE_SZ bytes or nothing is written (writes are in place and never grow it):
 *     0 .. 32 KB     512 records of 48 bytes: seq, kind, sector, bytes, window, ms, slot, carrier reads so far,
 *                    then the first 16 bytes served (kind 1 window, 2 command, 3 tuning, 4 outside every
 *                    region: zeroes)
 *     32 KB ..       112 slots: the first 2048 bytes served by each of the first 112 window reads */
#define LR_TRACE_FILE	"/tmp/prism_opl_trace.bin"
#define LR_TRACE_RECS	512u
#define LR_TRACE_SLOTS	112u
#define LR_TRACE_SZ	(32768u + LR_TRACE_SLOTS * 2048u)
static u32 tr_seq, tr_slots, tr_carrier;

static void trace(u32 kind, u64 sec, u32 bytes, const u8 *data)
{
	u8 rec[48];
	u32 i, slot = 0xffffffffu;
	int fd;

	if (tr_seq >= LR_TRACE_RECS)
		return;
	if (kind == 1 && tr_slots < LR_TRACE_SLOTS)
		slot = tr_slots++;
	memset(rec, 0, sizeof(rec));
	put32(rec, tr_seq);
	put32(rec + 4, kind);
	put32(rec + 8, (u32)sec);
	put32(rec + 12, bytes);
	put32(rec + 16, cur_k);
	put32(rec + 20, (u32)(lr_tb() / LR_TB_PER_MS));
	put32(rec + 24, slot);
	put32(rec + 28, tr_carrier);
	for (i = 0; i < 16 && i < bytes; i++)
		rec[32 + i] = data[i];
	fd = ufs_open(0, LR_TRACE_FILE);
	if (fd >= 0)
	{
		if (lr_file_size(fd) >= LR_TRACE_SZ)
		{
			ufs_write(fd, (u64)tr_seq * 48, rec, sizeof(rec));
			if (slot != 0xffffffffu)
				ufs_write(fd, 32768 + (u64)slot * 2048, (void *)data, bytes < 2048 ? bytes : 2048);
		}
		ufs_close(fd);
	}
	tr_seq++;
}
#endif

static void header(u8 *p)
{
	u64 blocks = card_ready ? (u64)lr_blk_count : 0;
	const char *v = LR_VERSION;
	int i;

	memset(p, 0, 2048);
	memcpy(p, LR_OPL_MAGIC, 8);
	put32(p + 8, LR_OPL_HDR_VER);
	put32(p + 12, (u32)(card_ready ? 0 : card_r));
	put32(p + 16, (u32)blocks);
	put32(p + 20, (u32)(blocks >> 32));
	put32(p + 24, 512);
	put32(p + 28, LR_OPL_W);
	put32(p + 32, LR_OPL_N);
	put32(p + 36, LR_OPL_C);
	put32(p + 40, (u32)((blocks + (u64)LR_OPL_N * 4 - 1) / ((u64)LR_OPL_N * 4)));
	put32(p + 44, cur_k);
	put32(p + 48, st.reads);
	put32(p + 52, st.errs);
	for (i = 0; v[i] && i < 31; i++)
		p[64 + i] = (u8)v[i];
	put32(p + 96, sp.calls);
	put32(p + 100, sp.sectors);
	put32(p + 104, sp.min_sec);
	put32(p + 108, sp.max_sec);
	put32(p + 112, (u32)(sp.busy * 1000 / LR_TB_PER_MS));
	put32(p + 116, (u32)(sp.card * 1000 / LR_TB_PER_MS));
	put32(p + 120, sp.calls ? (u32)((sp.last - sp.first) * 1000 / LR_TB_PER_MS) : 0);
	put32(p + 124, sp.card_cmds);
	put32(p + 128, sp.hit);
	put32(p + 132, sp.fetched);
	put32(p + 136, tune);
	put32(p + 140, ra);
	put32(p + 144, cache_on);
	put32(p + 148, synth);
	put32(p + 152, fused);
	put32(p + 156, (u32)(sp.copy * 1000 / LR_TB_PER_MS));
	put32(p + 160, sp.n_short);
	put32(p + 164, (u32)(sp.g_short * 1000 / LR_TB_PER_MS));
	put32(p + 168, sp.n_long);
	put32(p + 172, (u32)(sp.g_long * 1000 / LR_TB_PER_MS));
	put32(p + 176, pf_on);
	put32(p + 180, sp.pf_started);
	put32(p + 184, sp.pf_used);
	put32(p + 188, (u32)(sp.pf_wait * 1000 / LR_TB_PER_MS));
	put32(p + 192, sp.pf_failed);
	put32(p + 196, sp.st_opened);
	put32(p + 200, sp.st_drained);
	put32(p + 204, sp.st_failed);
	put32(p + 208, (u32)(sp.st_wait * 1000 / LR_TB_PER_MS));
	put32(p + 212, sp.st_dropped);
	if (v3 && cur_lun >= 0)
		put32(p + 44, lun_k[cur_lun]);
	put32(p + 216, (u32)cur_lun);
	put32(p + 220, LR_OPL_N3);
	put32(p + 224, LR_OPL_LC);
	put32(p + 228, LR_OPL_K3);
	put32(p + 232, LR_OPL_LUNS);
	put32(p + 236, (u32)dlun);
	put32(p + 240, v3);
	for (i = 0; i < (int)LR_OPL_LUNS; i++)
	{
		int s = (i == cur_lun) ? (card_ready ? 0 : card_r) : lun_st[i];	/* the current LUN's state is live */

		put32(p + 256 + 16 * i, (u32)(lun_blk[i] ? s : LR_E_NOMEDIUM));
		put32(p + 260 + 16 * i, lun_blk[i]);
	}
	sp_clear = 1;	/* the step ends with the call that carries this header */
}

/* G1U prefetch: the next line's card command, left running (lr_blk_read_start). pf_finish() ends it:
 * on success the line becomes the cache line; on any failure the card is brought up again (the
 * plain path then reads the blocks, with its own recovery). Everything that uses the bus, or the
 * card buffer, calls pf_finish() first. */
static int bring_up(int first);

/* After a failed prefetch: prefetching stops until the tuning is set again (one failure costs one reset, never
 * one per call), and the card is brought up again with card_fill's retries. A reset that fails, or brings back a
 * different medium, marks the card DEAD so the header says so: G1U on the E01 (11-28) had a failed reset leave
 * the block count at 0 with the header still "ready", and the window served zeroes nobody could tell from data. */
static void card_recover(const char *why)
{
	int r = 1, tries;

	for (tries = 0; r && tries < MAX_RECOVER; tries++)
	{
		r = bring_up(0);
		if (r == 0 && lr_blk_count != saved_blocks)
		{
			lr_log("opl: a different medium came back (%u blocks, was %u)\n", lr_blk_count, saved_blocks);
			r = LR_E_STATE;
			break;
		}
	}
	if (r)
	{
		card_ready = 0;
		card_r = r;
		lr_log("opl: card DEAD after a failed %s (%d); the window serves zeroes\n", why, r);
		lr_log_flush();
	}
	else
		st.recov++;
}

static void pf_recover(void)
{
	pf_on = 0;
	lr_log("opl: prefetch off until the tuning is set again\n");
	card_recover("prefetch");
}

static void pf_begin(u32 lba)
{
	u32 n = ra;
	int r;

	if ((u64)lba + n > lr_blk_count)
		n = lr_blk_count - lba;
	c_ok = 0;
	r = lr_blk_read_start(lba, n, LR_OPL_BUF_OFF);
	if (r)
	{
		sp.pf_failed++;
		st.errs++;
		if (sp.pf_failed <= 4)
			lr_log("opl: prefetch at block %x did not start (%d)\n", lba, r);
		if (lr_hc_in2_busy())
			lr_blk_read_poll(1);
		pf_recover();
		return;
	}
	pf_pend = 1;
	pf_lba = lba;
	pf_n = n;
	sp.pf_started++;
	sp.card_cmds++;
}

static void pf_finish(void)
{
	u64 t0;
	int r;

	if (!pf_pend)
		return;
	t0 = lr_tb();
	pf_pend = 0;
	r = lr_blk_read_poll(1);
	sp.pf_wait += lr_tb() - t0;
	if (r)
	{
		sp.pf_failed++;
		st.errs++;
		if (sp.pf_failed <= 4)
			lr_log("opl: prefetch at block %x failed %d; bringing the card up again\n", pf_lba, r);
		c_ok = 0;
		pf_recover();
		return;
	}
	sp.fetched += pf_n * 512;
	c_lba = pf_lba;
	c_n = pf_n;
	c_ok = 1;
	c_pf = 1;
}

/* ---------------------------------------------------------------- G1W: one card READ across many calls */

/* After a stream failure: no stream is open any more (whatever the device thinks), streaming stays off until the
 * tuning is set again (one failure costs one reset), and the card is brought up again (dead if that fails). */
static void st_fail(const char *what, int r)
{
	sp.st_failed++;
	st.errs++;
	if (sp.st_failed <= 4)
		lr_log("opl: stream %s failed %d (block %x, %u to come); streaming off until the tuning is set again\n", what, r,
			s_next, s_left);
	s_open = s_pend = 0;
	c_ok = 0;
	st_on = 0;
	card_recover("stream");
}

/* The reader gave up on the open stream: a STALL in its data stage (the PS3's GL819 does that to a READ whose data
 * waits too long, G1X 11-28). Its status is read the BOT way (lr_blk_stream_end clears the halt, then reads the
 * CSW); when that works the stream is simply over: the caller reads on plain, streaming stays on, no reset.
 * 1 = handled, 0 = not a drop (or the status could not be read: the caller's st_fail recovers the card). */
static int s_dropped(int r)
{
	int e;

	if (r != LR_E_STALL)
		return 0;
	s_open = s_pend = 0;
	c_ok = 0;
	e = lr_blk_stream_end();
	if (e < 0)
		return 0;
	sp.st_dropped++;
	if (++s_drops >= 3)
	{
		st_on = 0;	/* a reader that drops every stream: plain until the tuning is set again */
		lr_log("opl: three streams dropped in a row; streaming off until the tuning is set again\n");
	}
	if (sp.st_dropped <= 4)
		lr_log("opl: the reader dropped a stream at block %x (%u to come, status %d); reading on plain\n", s_next,
			s_left, e);
	return 1;
}

/* n blocks of the stream arrived in the card buffer: they become the cache line. At the stream's end its status
 * is read; a stream the device says it failed leaves no cache line. 0, 1 = failed, < 0 = transport. */
static int s_took(u32 n)
{
	int r = 0;

	sp.fetched += n * 512;
	c_lba = s_next;
	c_n = n;
	s_next += n;
	s_left -= n;
	if (!s_left)
	{
		s_open = 0;
		r = lr_blk_stream_end();
		if (r == 0)
			s_drops = 0;
	}
	c_ok = (r == 0);
	return r;
}

/* 64 blocks (32 KB): the emulator's calls (256 KB, G1U) and OPL's in-game reads (multiples of 16 sectors) end on a
 * piece boundary, so the next piece can be left running when a call ends */
#define ST_PIECE	64u

static u32 s_piece_n(void)
{
	return s_left < ST_PIECE ? s_left : ST_PIECE;
}

/* the next piece, waited for */
static int s_piece(void)
{
	u32 n = s_piece_n();
	u64 t0 = lr_tb();
	int r;

	c_ok = 0;	/* the buffer is being overwritten */
	r = lr_hc_bulk(LR_Q_IN, LR_OPL_BUF_OFF, n * 512, 5000);
	if (r == 0)
		r = s_took(n);
	sp.card += lr_tb() - t0;
	return r;
}

/* the next piece, left running while the emulator works (s_piece_end takes it) */
static int s_piece_begin(void)
{
	u32 n = s_piece_n();
	int r;

	c_ok = 0;
	r = lr_hc_in2_start(LR_OPL_BUF_OFF, n * 512, 0, 0);
	if (r)
		return r;
	s_pend = 1;
	s_pn = n;
	return 0;
}

static int s_piece_end(void)
{
	u64 t0 = lr_tb();
	int r;

	s_pend = 0;
	r = lr_hc_in2_poll(5000, 1);
	if (r == 0)
		r = s_took(s_pn);
	sp.st_wait += lr_tb() - t0;
	sp.card += lr_tb() - t0;
	return r;
}

/* The bus must be free: the piece in flight is taken, the rest of an open stream read and thrown away (the cache
 * keeps its last piece), its status read. On a failure the stream machinery recovers the card itself. */
static void s_close(void)
{
	int r = 0;

	if (s_pend)
		r = s_piece_end();
	while (!r && s_open)
	{
		sp.st_drained += s_piece_n();
		r = s_piece();
	}
	if (r && !s_dropped(r))
		st_fail("drain", r);
}

/* opens a stream at lba: n blocks (one call's), or with n 0 this run's length (doubling while the run goes on) */
static int s_open_at(u32 lba, u32 want)
{
	u32 n = want ? want : s_len;
	int r;

	if ((u64)lba + n > lr_blk_count)
		n = lr_blk_count - lba;
	r = lr_blk_stream_open(lba, n);
	if (r)
		return r;
	s_open = 1;
	s_next = lba;
	s_left = n;
	sp.st_opened++;
	sp.card_cmds++;
	if (!want && s_len < s_max)
		s_len = (s_len * 2 < s_max) ? s_len * 2 : s_max;
	return 0;
}

/* blocks [lba, lba + n) into the card buffer, with re-enumeration on an error. 0 or LR_E_*;
 * on an error the card is marked dead (the window serves zeroes from then on). */
static int card_fill(u32 lba, u32 n)
{
	u64 t0 = lr_tb();
	int r, tries;

	pf_finish();
	if (s_open || s_pend)
		s_close();	/* G1W: the bus must be free */
	c_ok = 0;	/* the buffer is being overwritten (and bring-up uses it too) */
	sp.card_cmds++;
	r = lr_blk_read(lba, n, LR_OPL_BUF_OFF);
	for (tries = 0; r && tries < MAX_RECOVER; tries++)
	{
		st.errs++;
		if (st.errs <= 8)
			lr_log("opl: card read at block %x failed %d, recovering (%d)\n", lba, r, tries + 1);
		r = bring_up(0);
		if (r == 0 && lr_blk_count != saved_blocks)
		{
			lr_log("opl: a different medium came back (%u blocks, was %u)\n", lr_blk_count, saved_blocks);
			r = LR_E_STATE;
			break;
		}
		if (r == 0)
		{
			st.recov++;
			sp.card_cmds++;
			r = lr_blk_read(lba, n, LR_OPL_BUF_OFF);
		}
	}
	if (r)
	{
		card_ready = 0;
		card_r = r;
		lr_log("opl: card DEAD at block %x (%d); the window serves zeroes\n", lba, r);
		lr_log_flush();
	}
	else
	{
		sp.fetched += n * 512;
		if (cache_on)
		{
			c_lba = lba;
			c_n = n;
			c_ok = 1;
		}
	}
	sp.card += lr_tb() - t0;
	return r;
}

static void set_tune(u32 x)
{
	pf_finish();
	if (s_open || s_pend)
		s_close();
	tune = x;
	cache_on = (u8)(x & 1);
	synth = (u8)((x >> 7) & 1);
	fused = (u8)((x >> 8) & 1);
	st_on = (u8)(cache_on && ((x >> 10) & 1));
	s_span = (u8)(((x >> 11) & 15) != 0);
	pf_on = (u8)(cache_on && !st_on && ((x >> 9) & 1));	/* a stream replaces the prefetch */
	s_max = ((x >> 11) & 15) ? ((x >> 11) & 15) * 512 : LR_OPL_ST_MAX_DEF;
	s_len = LR_OPL_ST_MIN < s_max ? LR_OPL_ST_MIN : s_max;
	last_end = ~0ULL;
	lr_hc_rawin_off = fused ? LR_OPL_BUF_OFF : 0;
	ra = ((x >> 1) & 63) ? ((x >> 1) & 63) * 8 : LR_OPL_RA_DEF;
	if (ra > LR_OPL_BUF_SZ / 512)
		ra = LR_OPL_BUF_SZ / 512;
	c_ok = 0;
}

/* G12: the card reads now go to LUN l. The bus is freed first (the prefetch taken, an open stream drained), the cache
 * line dropped; the LUN left keeps its state (dead stays dead), the new one's comes from the table. */
static void __attribute__((noinline)) lun_set(int l)
{
	if (l == cur_lun || l < 0 || l >= (int)LR_OPL_LUNS)
		return;
	pf_finish();
	if (s_open || s_pend)
		s_close();
	if (cur_lun >= 0)
		lun_st[cur_lun] = card_ready ? 0 : (card_r ? card_r : LR_E_STATE);
	cur_lun = l;
	c_ok = 0;
	last_end = ~0ULL;
	lr_lun = l;
	lr_blk_count = lun_blk[l];
	saved_blocks = lun_blk[l];
	card_ready = (u8)(lun_blk[l] && !lun_st[l]);
	card_r = card_ready ? 0 : (lun_st[l] ? lun_st[l] : LR_E_NOMEDIUM);
}

/* n bytes of the card buffer from at to dst. With the fused copy on, the buffer holds the bytes as the
 * bridge put them (each 32-bit word reversed when lr_swap): undo that here, 8 bytes a load from the
 * uncached DMA memory when everything is 8-aligned, else a byte at a time. */
static void out_copy(u8 *dst, u32 at, u32 n)
{
	const u8 *src = lr_dma + LR_OPL_BUF_OFF;
	u64 t0 = lr_tb();

	if (!fused || !lr_swap)
		memcpy(dst, src + at, n);
	else if (!((at | n | (u32)(u64)dst) & 7))
	{
		const volatile u64 *s = (const volatile u64 *)(src + at);
		u64 *d = (u64 *)dst;
		u32 i;

		for (i = 0; i < n / 8; i++)
		{
			u64 x = s[i];

			d[i] = ((u64)__builtin_bswap32((u32)(x >> 32)) << 32) | __builtin_bswap32((u32)x);
		}
	}
	else
	{
		u32 i;

		for (i = 0; i < n; i++)
			dst[i] = src[(at + i) ^ 3];
	}
	sp.copy += lr_tb() - t0;
}

/* len bytes from card byte offset coff. Served from the cache where it holds them; otherwise one
 * card command of ra blocks (cache on) or of just the blocks asked, at most ra (cache off). Past
 * the card's end, and on a dead card, zeroes: never what the buffer held before. */
static int card_read(u64 coff, u8 *buf, u32 len)
{
	u64 total = (u64)saved_blocks * 512;	/* the card's size as first found: a reset that changes it marks it dead */
	int r = 0, seq = (coff == last_end), whole = !((coff | len) & 511), streamed = 0, nost = 0;	/* nost: a drop in this call */

	while (len)
	{
		u32 take;

		if (pf_pend)
			pf_finish();
		if (s_pend)
		{
			r = s_piece_end();
			if (r && s_dropped(r))
				nost = 1;
			else if (r)
				st_fail("piece", r);
			r = 0;
		}
		if (!card_ready || coff >= total)
		{
			memset(buf, 0, len);
			break;
		}
		if (c_ok && coff >= (u64)c_lba * 512 && coff < ((u64)c_lba + c_n) * 512)
		{
			u32 at = (u32)(coff - (u64)c_lba * 512);

			take = c_n * 512 - at;
			if (take > len)
				take = len;
			out_copy(buf, at, take);
			sp.hit += take;
			if (c_pf)
			{
				sp.pf_used++;
				c_pf = 0;
			}
		}
		else if (st_on && whole && s_open && (u32)(coff >> 9) == s_next)
		{
			/* G1W: the open stream's next piece */
			r = s_piece();
			if (r && s_dropped(r))
				nost = 1;
			else if (r)
				st_fail("read", r);
			r = 0;
			streamed = 1;
			continue;
		}
		else if (st_on && whole && s_span && (seq || streamed) && !s_open && !nost)
		{
			/* G1W: this call carries on where the last one ended: one READ for the run from here */
			r = s_open_at((u32)(coff >> 9), 0);
			if (r)
				st_fail("open", r);
			r = 0;
			continue;
		}
		else if (st_on && whole && !s_span && !s_open && !nost && len >= 2 * ST_PIECE * 512)
		{
			/* opl3e: ONE READ for the rest of this call, ended inside it */
			r = s_open_at((u32)(coff >> 9), len >> 9);
			if (r)
				st_fail("open", r);
			r = 0;
			continue;
		}
		else
		{
			u32 lba = (u32)(coff >> 9), skip = (u32)(coff & 511), n;

			if (st_on)
			{
				if (s_open || s_pend)
					s_close();	/* a read elsewhere: drain the stream first (card_fill would too) */
				s_len = LR_OPL_ST_MIN < s_max ? LR_OPL_ST_MIN : s_max;	/* and the next run starts short */
			}

			n = (cache_on && !pf_on) ? ra : (skip + len + 511) >> 9;
			if (n > ra)
				n = ra;
			if ((u64)lba + n > lr_blk_count)
				n = lr_blk_count - lba;
			r = card_fill(lba, n);
			if (r)
			{
				memset(buf, 0, len);
				break;
			}
			take = n * 512 - skip;	/* short of len only at the card's end: the next pass zeroes */
			if (take > len)
				take = len;
			out_copy(buf, skip, take);
		}
		buf += take;
		coff += take;
		len -= take;
	}
	if (!r && pf_on && card_ready && c_ok && coff == ((u64)c_lba + c_n) * 512 && coff < total)
		pf_begin((u32)(coff >> 9));
	last_end = coff;
	if (!r && st_on && card_ready && whole && coff < total && !s_pend)
	{
		/* G1W: while the emulator works, the card fills the next piece: of the open stream, or of a new one
		 * when this call's stream ended exactly here */
		if (s_span && !s_open && streamed && !nost)
		{
			r = s_open_at((u32)(coff >> 9), 0);
			if (r)
				st_fail("open", r);
			r = 0;
		}
		if (st_on && s_span && s_open && coff == (u64)s_next * 512 && !(c_ok && coff < ((u64)c_lba + c_n) * 512))
		{
			r = s_piece_begin();
			if (r)
				st_fail("piece start", r);
			r = 0;
		}
	}
	return r;
}

/* Replaces ufs_read(iso_fd, ...) in Cobra's common.c, as lr_card.c's does. */
/* the header a command sector answers with. Not on the stack: lr_iso_read runs on the emulator's thread, whose stack
 * size is not ours to know. One buffer for every command range (G10f: the 64 KB image is tight). Builds without
 * LR_GSM keep it inside the command branch, as before, so the A01 helper stays byte-identical. */
#if defined(LR_GSM)
static u8 one[2048];
#endif

int lr_iso_read(int fd, u64 off, void *buf, u64 len)
{
	u8 *b = (u8 *)buf;
	u64 left = len, sec0;
	u64 t0, t1;
	u32 us;

	if (!opl_on)
		return ufs_read(fd, off, buf, len);

	sec0 = off / 2048;	/* the sector the PS2 asked for: a read-ahead runs on from it */
#if defined(PS2HWEMU)
	if (card_wait)
		card_wait_step(sec0 >= LR_OPL_W);
#endif
	t0 = lr_tb();
	while (left)
	{
		u64 sec = off / 2048, end;
		u32 take;

		if (sec < LR_OPL_W)
		{
			/* the carrier, up to the window's start */
			int got;

			end = (u64)LR_OPL_W * 2048;
			take = (u32)((end - off < left) ? end - off : left);
			got = ufs_read(fd, off, b, take);
			if (got < 0)
				got = 0;
			if ((u32)got < take)
				memset(b + got, 0, take - (u32)got);	/* past the carrier's end: zeroes, never stale bytes */
		}
		else if (sec < (u64)LR_OPL_W + (v3 ? (u64)LR_OPL_LUNS * LR_OPL_N3 : LR_OPL_N))
		{
			/* the window: old layout, the default LUN's window cur_k; v3 (G12), LUN l's own window lun_k[l] */
			u32 l = v3 ? (u32)((sec - LR_OPL_W) / LR_OPL_N3) : 0;
			u64 wn = v3 ? LR_OPL_N3 : LR_OPL_N, base = (u64)LR_OPL_W + l * wn;

			end = (base + wn) * 2048;
			take = (u32)((end - off < left) ? end - off : left);
			st.reads++;
			st.bytes += take;
			if (v3)
				lun_set((int)l);
			if (synth)
				memset(b, 0, take);	/* G1T: the emulator's own floor, no card */
			else
				card_read((u64)(v3 ? lun_k[l] : cur_k) * wn * 2048 + (off - base * 2048), b, take);
		}
		else if ((sec >= LR_OPL_C && sec < (u64)LR_OPL_C + LR_OPL_K) || (sec >= LR_OPL_T && sec < (u64)LR_OPL_T + LR_OPL_TN) ||
			(sec >= LR_OPL_LC && sec < (u64)LR_OPL_LC + LR_OPL_LUNS * LR_OPL_K3))
		{
			/* one command sector: select window k (or set tuning x), answer the header. Not on
			 * the stack: this runs on the emulator's thread, whose stack size is not ours to know. */
#if !defined(LR_GSM)
			static u8 one[2048];
#endif
			u32 at = (u32)(off & 2047);

			take = 2048 - at;
			if (take > left)
				take = (u32)left;
			/* opl3f (11-29, the CECHA01 field log): the A01's ps2_emu reads 16 sectors FROM the one the PS2 asked
			 * for and keeps the block (hwemu fn 0x22ac4). Only the asked sector, the first of the read, is a
			 * command; the rest are answered with the header as it stands, changing nothing, so a sector the
			 * emulator later serves from its block never claims a window or tuning the helper is not on. */
			if (sec == sec0)
			{
				if (sec >= LR_OPL_LC)
				{
					/* G12: window k of LUN l, the v3 layout from now on */
					u32 l = (u32)((sec - LR_OPL_LC) / LR_OPL_K3);

					v3 = 1;
					lun_k[l] = (u32)((sec - LR_OPL_LC) % LR_OPL_K3);
					lun_set((int)l);
				}
				else if (sec >= LR_OPL_T)
					set_tune((u32)(sec - LR_OPL_T));
				else
				{
					/* the old layout: the default LUN's window k */
					v3 = 0;
					cur_k = (u32)(sec - LR_OPL_C);
					lun_set(dlun);
				}
				st.cmds++;
				if (st.cmds <= 8)
					lr_log("opl: command sector %u (read of %u): lun %d window %u tuning %u layout %u\n", (u32)sec,
						(u32)(len / 2048), cur_lun, v3 ? lun_k[cur_lun] : cur_k, tune, v3);
			}
			header(one);
			memcpy(b, one + at, take);
		}
#if defined(LR_GSM)
		else if (sec >= LR_OPL_G && sec < (u64)LR_OPL_G + 2u * LR_OPL_GN)
		{
			/* G10f: a game's GSM / Screen settings (G + code) or offsets (GO + code), sent by OPL for Prism at launch.
			 * Only the asked sector acts (opl3f); the answer is the header, as for a command sector. */
			u32 at = (u32)(off & 2047), code = (u32)(sec - LR_OPL_G);

			take = 2048 - at;
			if (take > left)
				take = (u32)left;
			if (sec == sec0)
			{
				if (code < LR_OPL_GN)
					lr_gsm_game(code);
				else
					lr_gsm_offsets((int)((code - LR_OPL_GN) & 0xff) - 128, (int)(((code - LR_OPL_GN) >> 8) & 0xff) - 128);
			}
			header(one);
			memcpy(b, one + at, take);
		}
#endif
		else
		{
			end = (sec + 1) * 2048;
			take = (u32)((end - off < left) ? end - off : left);
			memset(b, 0, take);
		}
#if defined(LR_OPL_TRACE)
		if (sec < LR_OPL_W)
			tr_carrier++;
		else
			trace(sec < (u64)LR_OPL_W + (v3 ? (u64)LR_OPL_LUNS * LR_OPL_N3 : LR_OPL_N) ? 1 :
				((sec >= LR_OPL_C && sec < (u64)LR_OPL_C + LR_OPL_K) || sec >= LR_OPL_LC) ? 2 :
				(sec >= LR_OPL_T && sec < (u64)LR_OPL_T + LR_OPL_TN) ? 3 : 4, sec, take, b);
#endif
		b += take;
		off += take;
		left -= take;
	}
	t1 = lr_tb();
	if (sp_clear)
	{
		/* this call carried a header: the next step starts after it */
		memset(&sp, 0, sizeof(sp));
		sp_clear = 0;
	}
	else
	{
		u32 n = (u32)(len / 2048);

		if (!sp.calls || n < sp.min_sec)
			sp.min_sec = n;
		if (n > sp.max_sec)
			sp.max_sec = n;
		if (!sp.calls)
			sp.first = t0;
		else if (t0 - sp.last < 2 * LR_TB_PER_MS)
		{
			sp.n_short++;
			sp.g_short += t0 - sp.last;
		}
		else
		{
			sp.n_long++;
			sp.g_long += t0 - sp.last;
		}
		sp.calls++;
		sp.sectors += n;
		sp.busy += t1 - t0;
		sp.last = t1;
	}
	t0 = t1 - t0;
	st.tb += t0;
	us = (u32)(t0 * 1000 / LR_TB_PER_MS);
	if (us > st.max_us)
		st.max_us = us;
	return (int)len;
}

void lr_card_stats(const char *tag)
{
	if (!opl_on)
		return;
	lr_log("opl: %s reads %u cmds %u bytes %lx errs %u recov %u max %u us total %u ms window %u ready %d\n", tag, st.reads,
		st.cmds, (unsigned long)st.bytes, st.errs, st.recov, st.max_us, (u32)(st.tb / LR_TB_PER_MS), cur_k, card_ready);
#if defined(LR_GSM_LOG)
	lr_gsm_dump(tag);
#endif
}

void lr_card_tick(void)
{
	static u64 next;
	u64 now;

	if (!opl_on)
		return;
	now = lr_tb();
#if defined(LR_GSM_LOG)
	{
		static u64 gnext;

		if (now >= gnext)
		{
			gnext = now + 5000 * LR_TB_PER_MS;
			lr_gsm_dump("t");
			lr_log_flush();
		}
	}
#endif
	if (now < next)
		return;
	next = now + LR_STAT_MS * LR_TB_PER_MS;
	lr_log_tail("opl: tail reads %u cmds %u bytes %lx errs %u recov %u max %u us total %u ms window %u ready %d\n", st.reads,
		st.cmds, (unsigned long)st.bytes, st.errs, st.recov, st.max_us, (u32)(st.tb / LR_TB_PER_MS), cur_k, card_ready);
}
