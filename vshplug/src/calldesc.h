/* calldesc.h: call_desc3(desc, a, b, c): call a function that VSH handed us as a POINTER.
 *
 * Inside VSH a function pointer is the address of an 8-byte descriptor { u32 code, u32 toc }: that is what
 * a plugin's interface table holds (explore_plugin's ExecXMBcommand, for one). Our compiler's own function
 * pointers are a different thing (24-byte descriptors, 64-bit), so C cannot make this call. This does:
 * load code and toc from the descriptor, keep our toc at 40(r1), call, take our toc back.
 *
 * webMAN's own binary does exactly this at each of its five calls of ExecXMBcommand
 * (ref_private/dec/webftp_server.elf, e.g. 0x1a998: lwz r9,0x18(r9); lwz r0,0(r9); std r2,0x28(r1);
 * mtctr r0; lwz r2,4(r9); bctrl; ld r2,0x28(r1)).
 *
 * The callee is Sony-compiled: it saves its return address at 16(r1) of OUR frame and may use the
 * parameter area above 48(r1), so the frame here is a full 128 bytes.
 * Include this file in ONE source file of a module.
 */
#ifndef CALLDESC_H
#define CALLDESC_H

#include "prx_rt.h"

extern u64 call_desc3(u32 desc, u64 a, u64 b, u64 c);

__asm__(
	"\t.section \".text.call_desc3\",\"ax\",@progbits\n"
	"\t.align 2\n"
	"\t.globl .call_desc3\n"
	".call_desc3:\n"
	"\tmflr 0\n"
	"\tstd 0, 16(1)\n"
	"\tstdu 1, -128(1)\n"
	"\tstd 2, 40(1)\n"
	"\tmr 12, 3\n"
	"\tmr 3, 4\n"
	"\tmr 4, 5\n"
	"\tmr 5, 6\n"
	"\tlwz 0, 0(12)\n"
	"\tlwz 2, 4(12)\n"
	"\tmtctr 0\n"
	"\tbctrl\n"
	"\tld 2, 40(1)\n"
	"\taddi 1, 1, 128\n"
	"\tld 0, 16(1)\n"
	"\tmtlr 0\n"
	"\tblr\n"
	"\t.previous\n"
	"\t.section \".opd\",\"aw\",@progbits\n"
	"\t.align 3\n"
	"\t.globl call_desc3\n"
	"call_desc3:\n"
	"\t.quad .call_desc3, .TOC.@tocbase, 0\n"
	"\t.previous\n"
);

#endif
