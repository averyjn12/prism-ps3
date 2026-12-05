/* prism_bd (OPL for Prism, gate OPL-G2, 2026-11-28): the SD card in Prism's USB reader as an OPL block
 * device. The OPL helper (lr/tree/ps2emu_stage2/prism/lr_opl.c, LR_OPL=1) serves the card on the emulated
 * disc: card window at disc sector W (N sectors = 4N card blocks), command sectors at C (reading C + k
 * selects window k and returns the header). Layout: lr/tree/ps2emu_stage2/prism/lr.h, LR_OPL; design:
 * lr/opl/DESIGN.md.
 *
 * MENU build: reads go through the BIOS cdvdman's sceCdRead (OPL's menu keeps the BIOS disc driver). The
 * in-game build (G3) cannot: there OPL's own cdvdman IS the disc driver, so it reads by raw drive
 * commands instead (see OPL-G0/G1).
 *
 * Read-only: the PS2 side has no way to write to the card (DESIGN.md). The block device is only connected
 * when the disc is Prism's OPL carrier (the mode=opl marker in sector 15) AND the helper answers with a
 * ready header: on any other disc nothing is read past sector 15 (a read past a disc's end can take ~5 s
 * on the PS3's emulator). Licence: Academic Free License 3.0, as OPL itself (../LICENSE_OPL_AFL-3.0.txt), so that
 * the patched OPL stays under one licence. */
#include "irx_imports.h"

#define MODNAME "prism_bd"
IRX_ID(MODNAME, 1, 1);

/* lr.h LR_OPL (a PC stand-in build moves them low through PRISM_BD_CFLAGS: PCSX2 refuses PS_SPEED 133
 * on a DVD, so they also pass -DPS_SPEED=131u: DESIGN.md, End-to-end PC stand-in) */
#ifndef W
#define W		1048576u
#define N		524288u
#define C		1835008u
#endif
#define K		1024u
/* G12 (11-30, every card at once; lr/opl/DESIGN.md "G12"): a header of version 3 lists the reader's LUNs; LUN l's
 * window is W + l x N3, and reading LC + l x K3 + k selects its window k. A stand-in build moves them low too. */
#ifndef N3
#define N3		262144u
#define LC		2031616u
#endif
#define K3		4096u
#define LUNS		3u
#define T		(C + 2u * K)	/* tuning sectors: reading T + x sets the helper's tuning x */
#define TUNE_STREAM	(1024u | 256u | 1u)	/* G1W: card READs across calls + fused copy + cache (opl3d helper) */
#define BLOCKS_PER_WIN	(N * 4u)
#define MARK_SECTOR	15u		/* LR_MARK_OFF 0x7800 */
#if defined(PRISM_BD_INGAME)
#define MAX_RUN		256u		/* disc sectors per raw command (G1T: >= 256 passes the emulator's pacing) */
#if !defined(PRISM_BD_TRACE)
#define printf(...)	do { } while (0)	/* in-game: quiet, as OPL's _mini drivers (a trace build prints) */
#endif
#else
#define MAX_RUN		64u		/* disc sectors per sceCdRead */
#undef PRISM_BD_HEARTBEAT		/* in-game build only (the menu reads often anyway) */
#endif

/* one block device per card: devNr = its LUN (v3), so in game OPL's cdvdman attaches the card the game is on */
static struct prs
{
	struct block_device bd;
	u32 lun;
	u64 blocks;
} devs[LUNS];
static u8 one[2048] __attribute__((aligned(64)));
static u32 cur_k = 0xffffffffu, cur_lun = 0xffffffffu, n_err;
static u8 v3;

static u32 le32(const u8 *p)
{
	return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24);
}

#if defined(PRISM_BD_INGAME)
/* IN-GAME build (OPL-G3): OPL's own cdvdman is the disc driver here and owns the drive's interrupt
 * (intrh_cdrom acks it), so the drive is driven directly, as OPL-G0/G1 proved on the E01: READ N-command
 * 0x06 with 11 parameter bytes, DMA channel 3 into IOP memory, polled. Register use from ps2sdk's open
 * cdvdman (cdvdman_send_ncmd, cdvdman_setdma3, sceCdRead0). OPL serializes calls (bdm_io_sema).
 * G1X (11-28): the reading is prism_stream.h, with STREAMS: a sequential run of requests is fed from ONE long
 * command, so only its first 128 sectors are paced by the emulator (~7.2 MB/s) instead of every request.
 * PRISM_BD_NO_STREAM builds the plain reader (every request its own command). */
#define SPIN_MAX	20000000u
#if defined(PRISM_BD_NO_STREAM)
#define ST_N		0u
#endif
#include "prism_stream.h"

static int cd_read(u32 lsn, u32 n, void *buf)
{
	int tries;

	if ((u32)buf & 3)
		return -1;	/* DMA: the callers only pass word-aligned buffers */
	for (tries = 0; tries < 3; tries++)
		if (!ps_read(lsn, n, buf))
			return 0;
	if (++n_err <= 8)
		printf(MODNAME ": raw read at %u (+%u) failed, error %02x\n", lsn, n, CDVD[0x06]);
	return -1;
}

#if defined(PRISM_BD_HEARTBEAT)
/* 12-04 (a session), the PADEMU freeze diagnostics (lr/opl/DESIGN.md "p5"): the PS3-side helper runs only when the
 * emulated drive is read, and a frozen game reads nothing, so on the console the helper's log stopped AT the freeze.
 * Here, once the driver has been idle for a second, a thread reads one plain sector (15, the carrier's marker: no window,
 * no command, the helper's state does not change) about every 1.5 s, so the helper keeps copying the IOP-side records
 * (PADEMU's "PRISMPD1", prism_hs's "PRISMHS2") into its log. OPL serializes its own calls (bdm_io_sema); hb_sema keeps
 * the heartbeat out of a running request and out of prs_stop. Heartbeats that stop mean the IOP itself is stuck (the
 * helper's records say when). */
#define HB_IDLE_CLK	36864000u	/* 1 s of the IOP's 36.864 MHz system clock */
static int hb_sema = -1;
static volatile u32 hb_last;
static volatile u8 hb_off;

static u32 hb_now(void)
{
	iop_sys_clock_t c;

	GetSystemTime(&c);
	return c.lo;	/* low word: differences stay right for ~116 s */
}

static void hb_thread(void *arg)
{
	(void)arg;
	for (;;)
	{
		DelayThread(500000);
		if (hb_off)
			continue;
		if (hb_now() - hb_last < HB_IDLE_CLK)
			continue;
		WaitSema(hb_sema);
		if (!hb_off && hb_now() - hb_last >= HB_IDLE_CLK)
		{
#if defined(PRISM_BD_TRACE)
			static u32 hb_n;

			if (hb_n++ < 20)
				printf(MODNAME ": heartbeat %u\n", hb_n);
#endif
			cd_read(MARK_SECTOR, 1, one);
			hb_last = hb_now();
		}
		SignalSema(hb_sema);
	}
}
#endif
#else
/* One read through the BIOS cdvdman. OPL's menu reads its own files from the same disc, so the drive may
 * be busy with someone else's command: sceCdRead then refuses at once (returns 0). Wait that out (2 ms
 * sleeps, ~2 s in all), and retry a read that completed with an error a few times. */
static int cd_read(u32 lsn, u32 n, void *buf)
{
	sceCdRMode m;
	int tries, errs = 0, err = 0;

	m.trycount = 0;
	m.spindlctrl = SCECdSpinNom;
	m.datapattern = SCECdSecS2048;
	m.pad = 0;
	for (tries = 0; tries < 1000 && errs < 3; tries++)
	{
		if (!sceCdRead(lsn, n, buf, &m))
		{
			DelayThread(2000);	/* busy with another command */
			continue;
		}
		sceCdSync(0);
		err = sceCdGetError();
		if (err == SCECdErNO)
			return 0;
		errs++;
	}
	if (++n_err <= 8)
		printf(MODNAME ": read at %u (+%u) failed: %d tries, error %d\n", lsn, n, tries, err);
	return -1;
}
#endif

/* the header, as the helper answers it (selects window k) */
static int header(u32 k)
{
	if (cd_read(C + k, 1, one))
		return -1;
	if (memcmp(one, "PRISMBD1", 8) != 0 || le32(one + 12) != 0 || le32(one + 28) != W || le32(one + 32) != N ||
		le32(one + 36) != C || le32(one + 44) != k)
		return -1;
	return 0;
}

/* G12: the version 3 header for window k of LUN lun (selects it) */
static int header3(u32 lun, u32 k)
{
	if (cd_read(LC + lun * K3 + k, 1, one))
		return -1;
	if (memcmp(one, "PRISMBD1", 8) != 0 || le32(one + 8) < 3 || le32(one + 12) != 0 || le32(one + 28) != W ||
		le32(one + 44) != k || le32(one + 216) != lun || le32(one + 220) != N3 || le32(one + 224) != LC)
		return -1;
	return 0;
}

static int select_window(u32 lun, u32 k)
{
	if (k == cur_k && lun == cur_lun)
		return 0;
	if (k >= (v3 ? K3 : K) || (v3 ? header3(lun, k) : header(k)))
	{
		cur_k = cur_lun = 0xffffffffu;
		return -1;
	}
	cur_k = k;
	cur_lun = lun;
#if defined(PRISM_BD_INGAME)
	ps_limit = v3 ? W + lun * N3 + N3 : W + N;	/* a stream never runs past this window's end */
#endif
	return 0;
}

static int prs_read2(struct block_device *b, u64 sector, void *buffer, u16 count);

#if defined(PRISM_BD_TRACE)
static u32 n_trace;
#endif

static int prs_read(struct block_device *b, u64 sector, void *buffer, u16 count)
{
	int r;

#if defined(PRISM_BD_HEARTBEAT)
	if (hb_sema >= 0)
		WaitSema(hb_sema);
	hb_last = hb_now();
#endif
	r = prs_read2(b, sector, buffer, count);
#if defined(PRISM_BD_HEARTBEAT)
	hb_last = hb_now();
	if (hb_sema >= 0)
		SignalSema(hb_sema);
#endif

#if defined(PRISM_BD_TRACE)
	if (n_trace++ < 200)
	{
		const u8 *p = (const u8 *)buffer;

		printf(MODNAME ": read %lu +%u -> %d buf %p [%02x %02x %02x %02x .. 1fe %02x %02x]\n", (unsigned long)sector, count, r, buffer,
			p[0], p[1], p[2], p[3], p[0x1fe], p[0x1ff]);
#if defined(PRISM_BD_INGAME)
		printf(MODNAME ":   streams: open %u next %u left %u len %u need %u | plain %u opened %u fed %u broken %u drained %u "
			"completed %u fails %u timeouts %u | reg05 %02x 06 %02x DMA3 %08x\n", (unsigned)ps_open, ps_next, ps_left, ps_len,
			ps_need, ps.plain, ps.opened, ps.fed, ps.broken, ps.drained, ps.completed, ps.fails, ps.timeouts, CDVD[0x05],
			CDVD[0x06], DMA3_CHCR);
#endif
	}
#endif
	return r;
}

static int prs_read2(struct block_device *b, u64 sector, void *buffer, u16 count)
{
	struct prs *d = (struct prs *)b->priv;
	u8 *out = (u8 *)buffer;
	u32 left = count, wn = v3 ? N3 : N, base = v3 ? W + d->lun * N3 : W, sh = 2;

	while ((4u << (sh - 2)) < wn * 4u)
		sh++;	/* blocks per window = 2^sh (N and N3 are powers of two: no 64-bit divide on the IOP) */
	if (sector >= d->blocks || count > d->blocks - sector)
		return -1;
	while (left)
	{
		u32 s = (u32)sector;	/* < 2^32: the helper counts a card's blocks in 32 bits (cards up to 2 TiB) */
		u32 k = s >> sh, in = s & ((1u << sh) - 1u), lsn = base + in / 4, sub = in % 4;

		if (select_window(d->lun, k))
			return -1;
		if (!sub && left >= 4 && !((u32)out & 3))
		{
			u32 ns = left / 4;

			if (ns > wn - in / 4)
				ns = wn - in / 4;	/* not past this window */
			if (ns > MAX_RUN)
				ns = MAX_RUN;
			if (cd_read(lsn, ns, out))
				return -1;
			out += ns * 2048;
			sector += ns * 4;
			left -= ns * 4;
		}
		else
		{
			u32 take = 4 - sub;

			if (take > left)
				take = left;
			if (cd_read(lsn, 1, one))
				return -1;
			memcpy(out, one + sub * 512, take * 512);
			out += take * 512;
			sector += take;
			left -= take;
		}
	}
	return count;
}

static int prs_write(struct block_device *b, u64 sector, const void *buffer, u16 count)
{
#if defined(PRISM_BD_TRACE)
	printf(MODNAME ": WRITE %lu +%u refused (read-only)\n", (unsigned long)sector, count);
#endif
	(void)b;
	(void)sector;
	(void)buffer;
	(void)count;
	return -1;	/* read-only: no channel back to the card */
}

static void prs_flush(struct block_device *b)
{
	(void)b;
}

static int prs_stop(struct block_device *b)
{
	(void)b;
#if defined(PRISM_BD_INGAME)
	/* 11-29: called by the fork's DeviceUnmount when OPL shuts down for its in-game reset (IGR): the EE resets the IOP
	 * straight after, often inside the idle timer's 4 ms, and the BIOS's modules that come next have no ps_init. End an
	 * open stream now. OPL holds the device (DeviceLock) first, so no request is running. */
	{
		u32 was = ps_open;

#if defined(PRISM_BD_HEARTBEAT)
		if (hb_sema >= 0)
			WaitSema(hb_sema);
		hb_off = 1;	/* the IOP resets next: no more heartbeats */
		if (hb_sema >= 0)
			SignalSema(hb_sema);
#endif
		ps_inside = 1;
		if (ps_alarm_set)
		{
			CancelAlarm(ps_idle, NULL);
			ps_alarm_set = 0;
		}
		ps_stop();
		ps_inside = 0;
		printf(MODNAME ": stop (OPL is shutting down): a stream was open %u; the drive reads %02x now\n", (unsigned)was,
			CDVD[0x05]);
	}
#endif
	return 0;
}

int _start(int argc, char *argv[])
{
	(void)argc;
	(void)argv;
#if defined(PRISM_BD_INGAME)
	printf(MODNAME ": in-game build starting\n");
	ps_limit = W + N;	/* a stream never runs past the window's end */
#endif

#if !defined(PRISM_BD_INGAME)
	/* Prism's OPL carrier only: the helper's trigger marker in sector 15. (The in-game build is only ever
	 * loaded for a game OPL launched from this device: BDM_PRS_MODE.) */
	if (cd_read(MARK_SECTOR, 1, one) || memcmp(one, "PRISMLR1\n", 9) != 0 || !strstr((const char *)one, "mode=opl"))
	{
		printf(MODNAME ": not Prism's OPL disc, not started\n");
		return MODULE_NO_RESIDENT_END;
	}
#endif
#if defined(PRISM_BD_INGAME)
	/* G3 (11-28 trace): every IOP reboot starts this driver again, and a game's IOP image is read by UDNL, which
	 * reboots the IOP the moment the read ends, so an old instance may have left a stream open in the drive. End it
	 * first; and if the header still does not come (a drive that reads ready while it holds an old command's data
	 * would hand that data to the first read), break once and ask again. */
#if !defined(PRISM_BD_NO_INIT)
	ps_init();
#else
	ps_dma_on();	/* PRISM_BD_NO_INIT: a stand-in test build of the BEFORE case (no drain) */
#endif
	if (header(0))
	{
		ps_break();
		ps.init_broke |= 2;
		if (header(0))
		{
			printf(MODNAME ": no ready header at sector %u (the OPL helper is not running, or the card is not ready)\n", C);
			return MODULE_NO_RESIDENT_END;
		}
	}
#else
	if (header(0))
	{
		printf(MODNAME ": no ready header at sector %u (the OPL helper is not running, or the card is not ready)\n", C);
		return MODULE_NO_RESIDENT_END;
	}
#endif
#if defined(PRISM_BD_INGAME)
	{
		/* G1X (11-28): on the E01 (gxemu) a break ends an open command cleanly (data right after it); on the PCSX2
		 * stand-in it left the drive busy for good, and the A01 (hwemu, helper version "...-a01") is untested:
		 * there a jump drains the open command instead */
		const u8 *v = one + 64;
		int i, a01 = 0;

		for (i = 0; i + 4 <= 31 && v[i]; i++)
			if (v[i] == '-' && v[i + 1] == 'a' && v[i + 2] == '0' && v[i + 3] == '1')
				a01 = 1;
		ps_breaks = (u8)!a01;
#if defined(PRISM_BD_NO_BREAK)
		ps_breaks = 0;	/* test build: drain on every console */
#endif
		/* G3 (11-28): an open command is ended by a timer when the game goes quiet, and the timer can only break it:
		 * no streams where a break is untested */
		if (a01)
			ps_on = 0;
#if defined(PRISM_BD_TUNE_ONLY)
		ps_on = 0;	/* test build: the helper streams, the in-game driver does not */
#endif
	}
#endif
	/* G12: a version 3 helper lists every LUN: one device per card that is ready. An older one serves one card. */
	if (le32(one + 24) != 512)
	{
		printf(MODNAME ": header says %u-byte blocks: not started\n", le32(one + 24));
		return MODULE_NO_RESIDENT_END;
	}
	v3 = (u8)(le32(one + 8) >= 3 && le32(one + 220) == N3 && le32(one + 224) == LC && le32(one + 228) == K3);
	{
		u32 l, n = 0;

		for (l = 0; l < LUNS; l++)
		{
			u64 bl = 0;

			if (v3 && le32(one + 256 + 16 * l) == 0)
				bl = (u64)le32(one + 260 + 16 * l) | ((u64)le32(one + 264 + 16 * l) << 32);
			else if (!v3 && l == 0)
				bl = (u64)le32(one + 16) | ((u64)le32(one + 20) << 32);
			devs[l].lun = l;
			devs[l].blocks = bl;
			if (bl)
			{
				n++;
				printf(MODNAME ": card %u of %lu blocks, helper %.31s\n", l, (unsigned long)bl, (const char *)one + 64);
			}
		}
		if (!n)
		{
			printf(MODNAME ": the helper lists no ready card: not started\n");
			return MODULE_NO_RESIDENT_END;
		}
	}
	/* the window the header read left selected: the old layout's window 0; v3 selects at the first read */
	cur_k = v3 ? 0xffffffffu : 0;
	cur_lun = v3 ? 0xffffffffu : 0;
#if defined(PRISM_BD_INGAME)
	printf(MODNAME ": at start the drive read %02x; %u sectors an old instance left drained, break %u\n", ps.init_status,
		ps.init_drained, ps.init_broke);
#endif
#if !defined(PRISM_BD_NO_STREAM)
	/* G1W: the helper streams the card for runs of sequential reads. An older helper has no such tuning sector
	 * (it reads as zeroes) and goes on as before; the window stays where it is either way. */
	cd_read(T + TUNE_STREAM, 1, one);
#endif

#if defined(PRISM_BD_INGAME) && defined(PRISM_BD_HEARTBEAT)
	{
		iop_sema_t s;

		s.attr = 0;
		s.option = 0;
		s.initial = 1;
		s.max = 1;
		hb_sema = CreateSema(&s);	/* before the devices connect: OPL may read at once */
		hb_last = hb_now();
	}
#endif
	{
		u32 l;

		for (l = 0; l < LUNS; l++)
		{
			struct block_device *bd = &devs[l].bd;

			if (!devs[l].blocks)
				continue;
			bd->priv = &devs[l];
			bd->name = "prs";
			bd->devNr = (int)l;
			bd->parNr = 0;
			bd->parId = 0;
			bd->sectorSize = 512;
			bd->sectorOffset = 0;
			bd->sectorCount = devs[l].blocks;
			bd->read = prs_read;
			bd->write = prs_write;
			bd->flush = prs_flush;
			bd->stop = prs_stop;
			bd->path = NULL;
			bdm_connect_bd(bd);
		}
	}
#if defined(PRISM_BD_INGAME) && defined(PRISM_BD_HEARTBEAT)
	if (hb_sema >= 0)
	{
		iop_thread_t t;
		int id;

		t.attr = TH_C;
		t.option = 0;
		t.thread = hb_thread;
		t.stacksize = 0x800;
		t.priority = 10;	/* above the game's threads: it still beats if one of them spins */
		id = CreateThread(&t);
		if (id > 0)
			StartThread(id, NULL);
	}
#endif
	return MODULE_RESIDENT_END;
}
