/* Module header tables for a VSH plugin built with the open toolchain (ppu-gcc, 64-bit).
 *
 * Layout and field values are the ones nine real plugins on the console have in common
 * (see ../README.md, "What a real plugin looks like"). Written from those binaries and
 * psdevwiki's PRX page; nothing here comes from Sony's SDK.
 *
 * Build with -DPRX_NAME='"name"' (1-27 characters), -DPRX_VER_MAJOR=n -DPRX_VER_MINOR=n.
 * The module must define module_start and module_stop as ordinary C functions.
 *
 * "module_start + 16": every function descriptor the compiler emits is 24 bytes
 * { u64 code, u64 toc, u64 0 }. prxgen.py fills the third quad with { u32 code, u32 toc },
 * the 8-byte form Sony code expects (the same thing PSL1GHT's sprxlinker does for programs).
 */

	.section ".lib.ent.top","a",@progbits
	.align 2
	.long 0

	.section ".lib.ent","a",@progbits
	.align 2
	.byte 0x1c, 0			/* entry size, pad */
	.short 0			/* version */
	.short 0x8000			/* attribute: the module's own (unnamed) export set */
	.short 2, 1, 0			/* functions, variables, tls */
	.byte 0, 0, 0, 0
	.long 0				/* no library name */
	.long __prx_ent_nids
	.long __prx_ent_addrs

	.section ".lib.ent.btm","a",@progbits
	.align 2
	.long 0

	.section ".lib.stub.top","a",@progbits
	.align 2
	.long 0

	.section ".lib.stub.btm","a",@progbits
	.align 2
	.long 0

	.section ".rodata.sceModuleInfo","a",@progbits
	.align 2
	.globl __prx_module_info
__prx_module_info:
	.short 0			/* attribute */
	.byte PRX_VER_MAJOR, PRX_VER_MINOR
1:	.ascii PRX_NAME
	.space 28 - (. - 1b), 0		/* name field: 28 bytes, zero padded */
	.long __prx_toc
	.long __prx_ent_start
	.long __prx_ent_end
	.long __prx_stub_start
	.long __prx_stub_end

	.section ".rodata.sceResident","a",@progbits
	.align 2
	.long 0

	.section ".rodata.prxEntTables","a",@progbits
	.align 2
__prx_ent_nids:
	.long 0xbc9a0086		/* module_start */
	.long 0xab779874		/* module_stop */
	.long 0xd7f43016		/* module_info (variable) */
__prx_ent_addrs:
	.long module_start + 16
	.long module_stop + 16
	.long __prx_module_info
