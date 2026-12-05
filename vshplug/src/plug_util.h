/* plug_util.h: the log file and small text helpers shared by the test modules from mod3 on.
 * (mod0 - mod2 keep their own copies: they are the builds proven on the console.) */
#ifndef PLUG_UTIL_H
#define PLUG_UTIL_H

#include "prx_rt.h"

extern u64 strlen(const char *s);
extern u64 cellFsOpen(const char *path, s32 flags, s32 *fd, const void *arg, u64 size);
extern u64 cellFsWrite(s32 fd, const void *buf, u64 nbytes, u64 *nwrite);
extern u64 cellFsClose(s32 fd);
extern u64 sys_ppu_thread_create(u64 *thread_id, u32 entry, u64 arg, s32 prio, u64 stacksize, u64 flags, const char *name);
extern u64 sys_ppu_thread_exit(u64 value);

#define O_WRONLY     000001
#define O_CREAT      000100
#define O_TRUNC      001000
#define O_APPEND     002000
#define LOG_PATH "/dev_hdd0/tmp/prism_vshplug.txt"
#define SC_FS_FSYNC  820                /* file descriptor (PSL1GHT sys/file.h) */

#define THREAD_JOINABLE   1
#define NO_THREAD         (~0ULL)

static char *put(char *p, const char *s) { while (*s) *p++ = *s++; return p; }

static char *put_hex(char *p, u32 v)
{
	static const char digits[] = "0123456789abcdef";
	int i;
	for (i = 28; i >= 0; i -= 4) *p++ = digits[(v >> i) & 15];
	return p;
}

/* Append one finished line (it must end in "\n" and a 0) to the log file. */
static void log_write(const char *line)
{
	s32 fd = -1;
	u64 wrote = 0;

	if ((s32)cellFsOpen(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, &fd, 0, 0) != 0)
		return;
	cellFsWrite(fd, line, (u32)strlen(line), &wrote);
#ifndef PLUG_NO_FSYNC
	/* mod6 only (a build that froze the XMB, 2026-11-25 17:40). The idea was to flush each line to the disk
	   at once. No working plugin makes system call 820, and it was one of three new things in that build,
	   so modules from mod7 on (plugin.h defines PLUG_NO_FSYNC) do not make it. */
	lv2sc(SC_FS_FSYNC, (u64)fd, 0, 0, 0, 0, 0);
#endif
	cellFsClose(fd);
}

/* "<module> <what>" then up to five " key=value" pairs (keys given with their leading space and '='). */
static void log_kv(const char *module, const char *what, int n, const char *const *keys, const u32 *values)
{
	char line[160], *p = line;
	int i;

	p = put(p, module);
	p = put(p, " ");
	p = put(p, what);
	for (i = 0; i < n && i < 5; i++) { p = put(p, keys[i]); p = put_hex(p, values[i]); }
	p = put(p, "\n");
	*p = 0;
	log_write(line);
}

#endif
