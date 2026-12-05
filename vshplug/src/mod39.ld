/* mod39: mod38's link script, the same. */
/* mod38: mod37's link script, the same. */
/* mod37: mod36's link script, the same. */
/* mod36: mod35's link script, the same. */
/* mod35: mod34's link script, the same (screens.c's statics stay in screens.o's .bss, inside the group). */
/* mod34: mod33's link script, the same (screens.c's new statics are in screens.o's .bss, inside the group). */
/* mod33: mod32's link script, the same (face_bar.c's new tables are in face_bar.o's .bss, inside the group). */
/* mod32: mod31's link script, the same (mod32 = mod31 + the lag probe; ui.c's new switches and counters are in ui.o's
 * .bss, inside the group: 0 again at every close). */
/* mod31: mod30's link script, the same (mod31 = mod30 but for the face's PSP route, face/face_shim.c). */
/* mod30 (a copy of mod28's link script): mod27's (below), with face/face_bar.c's writable data in the group too (11-28: the bar keeps
 * pointers into the borrowed block, its pack and icons; they go back to load time with the app's at every close).
 *
 * mod27's link script: src/prx.ld with the app files' .data and .bss grouped between symbols (face/face_reset.c).
 * Otherwise the same as src/prx.ld, which every other module still uses.
 *
 * Link script for a VSH plugin built with ppu-gcc (64-bit) and ppu-ld -q.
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
	/* mod27: the app's files' writable data first, between symbols: face/face_reset.c copies it at module start and
	   puts it back when a face closes, so nothing of theirs points into the borrowed block after it is given back */
	.data : ALIGN(8)
	{
		__face_app_data_start = .;
		*/ui.o(.data .data.*)
		*/screens.o(.data .data.*)
		*/icons.o(.data .data.*)
		*/titles.o(.data .data.*)
		*/art.o(.data .data.*)
		*/played.o(.data .data.*)
		*/face_shim.o(.data .data.*)
		*/minilibc.o(.data .data.*)
		*/minilibc2.o(.data .data.*)
		*/face_bar.o(.data .data.*)
		. = ALIGN(8);
		__face_app_data_end = .;
		*(.data .data.*)
	}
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
	.bss : ALIGN(8)
	{
		__face_app_bss_start = .;
		*/ui.o(.bss .bss.* COMMON)
		*/screens.o(.bss .bss.* COMMON)
		*/icons.o(.bss .bss.* COMMON)
		*/titles.o(.bss .bss.* COMMON)
		*/art.o(.bss .bss.* COMMON)
		*/played.o(.bss .bss.* COMMON)
		*/face_shim.o(.bss .bss.* COMMON)
		*/minilibc.o(.bss .bss.* COMMON)
		*/minilibc2.o(.bss .bss.* COMMON)
		*/face_bar.o(.bss .bss.* COMMON)
		. = ALIGN(8);
		__face_app_bss_end = .;
		*(.bss .bss.* COMMON)
	}

	/* Nothing below may reach the module: a section that is not listed here is a link error. */
	/DISCARD/ : { *(.comment) *(.note*) *(.gnu.attributes) *(.eh_frame*) }
}
