/* Prism on non-BC consoles: ne_direct.c itself (where it reads, what it makes, what it sends) on a fake disk, with
 * Cobra's hook and what a netemu run leaves (cobra_standin.h).
 *
 * 12-03, test3 on the slim: after an XMB start of MGS, Prism's direct start was refused ("the file is not Cobra's
 * netemu conversion"): test3 read Cobra's file AFTER the run, and netemu rewrites it during a run. The same test runs
 * test3's ne_direct.c (base_test3/src, -DOLD_BUILD) and the new one on the same disk: the old one must refuse the
 * direct start on the disk the slim had (calibration: the console's failure reproduced), the new one must start
 * directly from the NE module's copy (ne19) and never read Cobra's file.
 *   built by ne_test.sh: ne_direct.c compiled with ps2cap's console calls renamed to the t_ stand-ins below */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lv2/sysfs.h>
#include "ne_direct.h"
#include "ps2cap.h"
#include "ps2cap_core.h"
#include "cobra_standin.h"

static int fails, checks;

static void ok(const char *what, int c)
{
	checks++;
	if (!c)
	{
		fails++;
		printf("FAIL %s\n", what);
	}
}

/* ---------------------------------------------------------------- the fake disk */
typedef struct
{
	char path[128];
	unsigned char *d;
	u64 n;
	s32 mode;
	int used;
} mf_t;
static mf_t mf[8];
static struct
{
	mf_t *f;
	u64 pos;
	int wr;
} fds[8];
static int reads_of_cobra_file;

static mf_t *mf_find(const char *p)
{
	int i;

	for (i = 0; i < 8; i++)
		if (mf[i].used && !strcmp(mf[i].path, p))
			return &mf[i];
	return NULL;
}

static mf_t *mf_put(const char *p, const void *d, u64 n)
{
	mf_t *f = mf_find(p);
	int i;

	for (i = 0; !f && i < 8; i++)
		if (!mf[i].used)
			f = &mf[i];
	free(f->d);
	memset(f, 0, sizeof *f);
	snprintf(f->path, sizeof f->path, "%s", p);
	f->d = malloc(n ? n : 1);
	if (d)
		memcpy(f->d, d, n);
	else
		memset(f->d, 0, n);
	f->n = n;
	f->mode = 0666;
	f->used = 1;
	return f;
}

static void disk_clear(void)
{
	int i;

	for (i = 0; i < 8; i++)
	{
		free(mf[i].d);
		memset(&mf[i], 0, sizeof mf[i]);
		fds[i].f = NULL;
	}
	reads_of_cobra_file = 0;
}

s32 sysFsOpen(const char *path, s32 oflags, s32 *fd, const void *arg, u64 argsize)
{
	mf_t *f = mf_find(path);
	int i;

	(void)arg;
	(void)argsize;
	if (!f && !(oflags & SYS_O_CREAT))
		return -1;
	if (!f)
		f = mf_put(path, NULL, 0);
	if (oflags & SYS_O_TRUNC)
		f->n = 0;
	if (!strcmp(path, NE_BOOTPARAM))
		reads_of_cobra_file++;
	for (i = 3; i < 8 && fds[i].f; i++)
		;
	fds[i].f = f;
	fds[i].pos = 0;
	fds[i].wr = (oflags & 3) != SYS_O_RDONLY;
	*fd = i;
	return 0;
}

s32 sysFsRead(s32 fd, void *ptr, u64 len, u64 *nread)
{
	mf_t *f = fds[fd].f;
	u64 n = f->n > fds[fd].pos ? f->n - fds[fd].pos : 0;

	if (n > len)
		n = len;
	memcpy(ptr, f->d + fds[fd].pos, n);
	fds[fd].pos += n;
	*nread = n;
	return 0;
}

s32 sysFsWrite(s32 fd, const void *ptr, u64 size, u64 *written)
{
	mf_t *f = fds[fd].f;

	if (!fds[fd].wr)
		return -1;
	if (fds[fd].pos + size > f->n)
	{
		f->d = realloc(f->d, fds[fd].pos + size);
		f->n = fds[fd].pos + size;
	}
	memcpy(f->d + fds[fd].pos, ptr, size);
	fds[fd].pos += size;
	*written = size;
	return 0;
}

s32 sysFsClose(s32 fd)
{
	fds[fd].f = NULL;
	return 0;
}

s32 sysFsStat(const char *path, sysFSStat *st)
{
	mf_t *f = mf_find(path);

	if (!f)
		return -1;
	memset(st, 0, sizeof *st);
	st->st_size = f->n;
	st->st_mode = 0100000 | f->mode;
	return 0;
}

s32 sysFsChmod(const char *path, s32 mode)
{
	mf_t *f = mf_find(path);

	if (f)
		f->mode = mode;
	return f ? 0 : -1;
}

s32 sysFsUnlink(const char *path)
{
	mf_t *f = mf_find(path);

	if (!f)
		return -1;
	free(f->d);
	memset(f, 0, sizeof *f);
	return 0;
}

/* ---------------------------------------------------------------- ps2cap's console calls */
static int sent, sent_op;
static u64 sent_n;
static unsigned char sent_buf[NE_BOOTPARAM_SZ];
static const u64 NOW = 0x0000000068A1B2C3ULL;

void t_live_read(ps2cap_live_t *lv)
{
	memset(lv, 0, sizeof *lv);
}

int t_check(const u8 *blk, const ps2cap_live_t *lv, ps2cap_vmc_fn vmc, char *failed, int n)
{
	(void)blk;
	(void)lv;
	(void)vmc;
	if (n)
		failed[0] = 0;
	return 0;	/* ps2cap_check has its own tests (ps2cap_test.c); here only where the block comes from matters */
}

s32 t_sys_time(u64 *sec)
{
	*sec = NOW;
	return 0;
}

static s32 shutdown_rc;	/* what lv2 answers: 0 = it took the call */

s32 t_sys_shutdown(u16 op, const void *p, u64 n)
{
	sent++;
	sent_op = op;
	sent_n = n;
	memcpy(sent_buf, p, NE_BOOTPARAM_SZ);
	return shutdown_rc;
}

/* usleep: simulated time only. lv2 never goes down here, so a wait with no time limit ends as a FAIL at 60 s, not as a
 * hung test (on the console it would be the power button) */
static unsigned long long slept_us;

int t_usleep(unsigned int us)
{
	slept_us += us;
	if (slept_us > 60000000ULL)
	{
		printf("FAIL lv2 took the call and never went down: still waiting after 60 s (no time limit: the power button)\n");
		exit(1);
	}
	return 0;
}

static int log_has(const char *what)
{
	char line[512];
	int hit = 0;
	FILE *f = fopen(NE_DIRECT_LOG, "r");

	while (f && fgets(line, sizeof line, f))
		hit |= strstr(line, what) != NULL;
	if (f)
		fclose(f);
	return hit;
}

#ifdef OLD_BUILD
int ne_direct_prepare(void)	/* test3 had none */
{
	return 0;
}

int ne_direct_go(void)	/* test3 / test4 had none: main.c sent, then waited with no limit (transcribed from main.c) */
{
	int r = ne_direct_send();

	if (r == 0)
		for (;;)
			t_usleep(100000);	/* lv2 is going down into netemu */
	return r;
}
#endif

/* ---------------------------------------------------------------- the test */
int main(void)
{
	static unsigned char vsh[0x600 + NE_BOOTPARAM_SZ], xmb[PS2CAP_BLK_SZ], cobra[NE_BOOTPARAM_SZ], net[0x40],
		after[NE_BOOTPARAM_SZ], file2[NE_BOOTPARAM_SZ], net2[0x40];
	mf_t *c = NULL;
	int i, r;

	/* the XMB's block as ne_direct_test.c makes it; Cobra's file of an XMB start; the same file after the run */
	srand(1203);
	for (i = 0; i < (int)sizeof vsh; i++)
		vsh[i] = (unsigned char)(rand() & 0xFF);
	vsh[0x0B] = 0;
	memset(vsh + 0x0C, 0, 0x20);
	vsh[0x2C] = 0;
	memset(vsh + 0x4D0, 0, 8);
	memset(vsh + 0x98, 0, 8 * 11);
	vsh[0x98 + 7] = 1;
	for (i = 0; i < 8; i++)
		vsh[i] = (unsigned char)(NOW >> (56 - 8 * i));
	memcpy(xmb, vsh, sizeof xmb);
	cobra_0x8204(vsh, NE_DIRECT_ARGS, cobra, net);
	memcpy(after, cobra, sizeof after);
	netemu_run(after);

	/* 1. the slim on 12-03: Cobra's file as the MGS run left it, Prism's copy file never filled (ne18 copies nothing) */
	disk_clear();
	mf_put(NE_BOOTPARAM, after, NE_BOOTPARAM_SZ);
	ok("slim 12-03 disk: prepare runs", ne_direct_prepare() == 0);
	ok("slim 12-03 disk: no direct start (the XMB route), as on the console", ne_direct_ready() == 0);

	/* 2. after an ne19 start: the module copied Cobra's file at netemu's init; the run then rewrote Cobra's file */
	disk_clear();
	mf_put(NE_BOOTPARAM, after, NE_BOOTPARAM_SZ);
	mf_put(NE_BOOTCOPY, cobra, NE_BOOTPARAM_SZ);
	sent = 0;
	r = ne_direct_ready();
	/* test3 (-DOLD_BUILD) must FAIL here: it reads Cobra's file, which the run rewrote (the slim, 12-03) */
	ok("after an ne19 start: the direct start is ready (from the module's copy)", r == 1);
	ok("prepare keeps the module's copy (a copy of the right size is never wiped)",
		ne_direct_prepare() == 0 && (c = mf_find(NE_BOOTCOPY)) && c->n == NE_BOOTPARAM_SZ && !memcmp(c->d, cobra, NE_BOOTPARAM_SZ));
	mf_put("/dev_hdd0/tmp/turnoff", "\x01", 1);
	r = ne_direct_send();
	ok("send: syscall 379 once, op 0x8204, 0x40 bytes of arguments", r == 0 && sent == 1 && sent_op == 0x8204 && sent_n == 0x40);
	ok("send: turnoff deleted first, as the XMB does", !mf_find("/dev_hdd0/tmp/turnoff"));
	ok("send: the buffer is the XMB's block (per-launch fields reset, clock now), then zeros",
		!memcmp(sent_buf, xmb, PS2CAP_BLK_SZ));
	for (i = PS2CAP_BLK_SZ; i < NE_BOOTPARAM_SZ && !sent_buf[i]; i++)
		;
	ok("send: zeros after the block", i == NE_BOOTPARAM_SZ);
	cobra_0x8204(sent_buf, NE_DIRECT_ARGS, file2, net2);
	ok("through Cobra's hook: the same file and netemu arguments as the XMB's start",
		conv_ran && !memcmp(file2, cobra, NE_BOOTPARAM_SZ) && !memcmp(net2, net, 0x40));
	ok("Cobra's own file was never opened (it is rewritten during every run)", reads_of_cobra_file == 0);

	/* 3. a console's first start after Install: nothing on the disk */
	disk_clear();
	ok("first start: prepare makes the copy file", ne_direct_prepare() == 0 && (c = mf_find(NE_BOOTCOPY)) != NULL);
	ok("first start: 0x26F4 zero bytes, owner-only (it will hold the Wi-Fi key)", c && c->n == NE_BOOTPARAM_SZ
		&& c->d[0] == 0 && !memcmp(c->d, c->d + 1, NE_BOOTPARAM_SZ - 1) && c->mode == 0600);
	ok("first start: not ready (nothing copied yet: the XMB route)", ne_direct_ready() == 0);

	/* 4. a copy file of the wrong size (an interrupted write): made again */
	disk_clear();
	mf_put(NE_BOOTCOPY, cobra, 0x2184);
	ok("short copy: prepare makes it again at 0x26F4", ne_direct_prepare() == 0 && (c = mf_find(NE_BOOTCOPY)) && c->n == NE_BOOTPARAM_SZ);
	ok("short copy: not ready", ne_direct_ready() == 0);

	/* 5. the module copied a start that was not Cobra's conversion (a PS2 Classic, 'kind 2P'): not used */
	disk_clear();
	memcpy(file2, cobra, sizeof file2);
	memset(file2 + 0x0C, 0, 10);
	mf_put(NE_BOOTCOPY, file2, NE_BOOTPARAM_SZ);
	sent = 0;
	ok("a copy without Cobra's mark: not ready, nothing sent", ne_direct_ready() == 0 && ne_direct_send() != 0 && sent == 0);

	/* 6. a session's review 12-03: lv2 takes the call and never goes down. Every wait on a device gets a time limit:
	 * Prism must come back (main.c then takes the XMB route) with a log line, not hang until the power button.
	 * Cobra's own file is there too, so test3's ne_direct.c sends as well (its main.c loop then hangs: calibration). */
	disk_clear();
	remove(NE_DIRECT_LOG);
	mf_put(NE_BOOTPARAM, cobra, NE_BOOTPARAM_SZ);
	mf_put(NE_BOOTCOPY, cobra, NE_BOOTPARAM_SZ);
	sent = 0;
	slept_us = 0;
	shutdown_rc = 0;
	r = ne_direct_go();
	ok("lv2 took the call and did not go down: ne_direct_go comes back (NE_DIRECT_NO_EXIT)", sent == 1 && r == NE_DIRECT_NO_EXIT);
	ok("... after NE_DIRECT_WAIT_MS of waiting (+-0.5 s)", slept_us >= NE_DIRECT_WAIT_MS * 1000ULL
		&& slept_us <= NE_DIRECT_WAIT_MS * 1000ULL + 500000);
	ok("... and that limit is 10-30 s (a slow lv2 is not cut short, a stuck one does not hang Prism)",
		NE_DIRECT_WAIT_MS >= 10000 && NE_DIRECT_WAIT_MS <= 30000);
	ok("... with a log line naming it", log_has("did not go down"));

	/* 7. lv2 refuses the call: back at once with lv2's code, no wait */
	disk_clear();
	mf_put(NE_BOOTCOPY, cobra, NE_BOOTPARAM_SZ);
	sent = 0;
	slept_us = 0;
	shutdown_rc = (s32)0x80010003;
	r = ne_direct_go();
	ok("lv2 refuses: lv2's code at once, no wait", sent == 1 && r == (int)0x80010003 && slept_us == 0);
	shutdown_rc = 0;

	printf("ne_direct_fs: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
