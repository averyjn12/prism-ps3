/* prx_rt.h: how a plugin that Cobra loads hands control back. Raw LV2 system calls, no library.
 *
 * LEARNED ON THE CONSOLE, 2026-11-25 15:18: the first module returned from module_start with "return 0".
 * It had done its work correctly (its log line was right), and the XMB froze at that return.
 * Cobra starts module_start and module_stop each on a thread of its own; there is nothing to return to.
 *
 * What the five plugins Cobra loads on this console do (webMAN, its VSH menu, sLaunch, VshFpsCounter,
 * video_rec; read from their code with tools/startscan.py, and from webMAN's source, include/init/process.h):
 *   module_start:  ... ; system call 41 (end this thread), value 0.
 *   module_stop:   ... ; system call 461 (id of the module this address is in),
 *                        system call 482 (id, 0, { size 0x28, 2, -, 0, - }): "I have stopped",
 *                        system call 41, value 0.
 * Sony's own plugins return instead, because the XMB starts those itself. That is not our case.
 *
 * Every module_start must end with PRX_START_DONE(); and every module_stop with PRX_STOP_DONE(); (then return 0;)
 * emu_run.py fails a module that returns from either.
 */
#ifndef PRX_RT_H
#define PRX_RT_H

typedef unsigned long long u64;
typedef unsigned int u32;
typedef int s32;

/* A function handed to VSH (a thread entry, a callback) is passed as the address of its 8-byte descriptor
 * { u32 code, u32 toc }. prxgen.py writes that form into the third quad of every 24-byte descriptor our
 * compiler makes, so it sits 16 bytes after the function's own address (PSL1GHT's __get_opd32). */
#define PRX_ENTRY(fn) ((u32)((u64)(fn) + 16))

#define SC_PPU_THREAD_JOIN           44    /* thread id, pointer to a u64 that gets its exit value */
#define SC_TIMER_USLEEP              141   /* microseconds */
#define SC_PPU_THREAD_EXIT           41
#define SC_GET_PRX_MODULE_BY_ADDRESS 461
#define SC_STOP_PRX_MODULE           482

static inline u64 lv2sc(u64 n, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6)
{
	register u64 r3 asm("3") = a1;
	register u64 r4 asm("4") = a2;
	register u64 r5 asm("5") = a3;
	register u64 r6 asm("6") = a4;
	register u64 r7 asm("7") = a5;
	register u64 r8 asm("8") = a6;
	register u64 r9 asm("9");
	register u64 r10 asm("10");
	register u64 r11 asm("11") = n;
	__asm__ __volatile__("sc"
		: "=r"(r3), "=r"(r4), "=r"(r5), "=r"(r6), "=r"(r7), "=r"(r8), "=r"(r9), "=r"(r10), "=r"(r11)
		: "r"(r3), "r"(r4), "r"(r5), "r"(r6), "r"(r7), "r"(r8), "r"(r11)
		: "r0", "r12", "lr", "ctr", "xer", "cr0", "cr1", "cr5", "cr6", "cr7", "memory");
	return r3;
}

/* Not inlined on purpose: its own address (that of its descriptor, as in webMAN's plugins, where a function
   pointer is a descriptor's address too) is what system call 461 is asked about. */
static __attribute__((noinline)) void prx_report_stopped(void)
{
	u64 info[5];
	u64 id;

	info[0] = 0x28;
	info[1] = 2;
	info[2] = 0;
	info[3] = 0;
	info[4] = 0;
	id = lv2sc(SC_GET_PRX_MODULE_BY_ADDRESS, (u64)(u32)(u64)prx_report_stopped, 0, 0, 0, 0, 0);
	lv2sc(SC_STOP_PRX_MODULE, (u64)(s32)id, 0, (u64)(u32)(u64)info, 0, 0, 0);
}

/* Real plugins write `return 0;` after these as well; it is never reached. */
#define PRX_START_DONE() lv2sc(SC_PPU_THREAD_EXIT, 0, 0, 0, 0, 0, 0)
#define PRX_STOP_DONE()  do { prx_report_stopped(); lv2sc(SC_PPU_THREAD_EXIT, 0, 0, 0, 0, 0, 0); } while (0)

#endif
