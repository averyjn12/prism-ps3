/* Link script for a VSH plugin built with ppu-gcc (64-bit) and ppu-ld -q.
 *
 * Two segments, text at PRX_TEXT_BASE (0 for the real build), data on the next multiple of 16,
 * in the section order real plugins have. prxgen.py turns the result into the PRX.
 *
 * PRX_TEXT_BASE and PRX_DATA_GAP are only set by relink_check.py: it links the same objects at
 * other addresses to get an image that ld itself relocated. Both must be multiples of 0x100 (the
 * largest alignment used below) so that nothing moves inside a segment.
 */
OUTPUT_FORMAT("elf64-powerpc")
OUTPUT_ARCH(powerpc:common64)
ENTRY(module_start)

PHDRS
{
	text PT_LOAD FLAGS(5);
	data PT_LOAD FLAGS(6);
}

SECTIONS
{
	. = DEFINED(PRX_TEXT_BASE) ? PRX_TEXT_BASE : 0;

	.text : { *(.text .text.*) } :text
	.sceStub.text : { *(.sceStub.text) *(SORT(.sceStub.text.*)) }

	/* Sections ld's PowerPC64 back end always creates ("linker stubs"). They must stay EMPTY:
	   prxgen.py refuses a module in which any of them has contents. */
	.sfpr : { *(.sfpr) }
	.glink : { *(.glink) }
	.rela.iplt : { *(.rela.iplt) }

	.prx.tables : ALIGN(4)
	{
		KEEP (*(.lib.ent.top))
		__prx_ent_start = .;
		KEEP (*(.lib.ent))
		__prx_ent_end = .;
		KEEP (*(.lib.ent.btm))
		KEEP (*(.lib.stub.top))
		__prx_stub_start = .;
		KEEP (*(.lib.stub))
		__prx_stub_end = .;
		KEEP (*(.lib.stub.btm))
		KEEP (*(.rodata.sceModuleInfo))
		KEEP (*(.rodata.sceResident))
		KEEP (*(.rodata.prxEntTables))
		KEEP (*(.rodata.sceFNID))
	}

	.rodata : ALIGN(8) { *(.rodata .rodata.*) }

	. = ALIGN(16) + (DEFINED(PRX_DATA_GAP) ? PRX_DATA_GAP : 0);

	.data.sceFStub : { KEEP (*(.data.sceFStub)) KEEP (*(SORT(.data.sceFStub.*))) } :data
	.opd : ALIGN(8) { KEEP (*(.opd)) }
	.data : ALIGN(8) { *(.data .data.*) }
	/* ALIGN(256): ld takes the toc base as the start of .got rounded DOWN to a multiple of 256, plus 0x8000.
	   Starting .got on such a multiple makes __prx_toc (which the module info carries) that same value.
	   prxgen.py does not trust this: it reads ld's value from the descriptors and refuses on a mismatch. */
	.got : ALIGN(256)
	{
		__prx_toc = . + 0x8000;
		*(.got) *(.toc)
	}
	.branch_lt : ALIGN(8) { *(.branch_lt) }
	.iplt : { *(.iplt) }
	.bss : ALIGN(8) { *(.bss .bss.* COMMON) }

	/* Nothing below may reach the module: a section that is not listed here is a link error. */
	/DISCARD/ : { *(.comment) *(.note*) *(.gnu.attributes) *(.eh_frame*) }
}
