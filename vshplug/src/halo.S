/* addr_by_halves(): returns the address of `cursor` built from two 16-bit halves (lis / addi).
 *
 * The compiler itself reaches data through the table of contents and never emits this form, but the
 * import stubs of step 2 do, and so do real plugins (relocation kinds 6 and 4). This function exists so
 * that the first test module already carries both kinds and proves them: module_start compares the
 * result with &cursor taken the compiler's way and logs whether they agree.
 */
	.section ".text.addr_by_halves","ax",@progbits
	.align 2
	.globl .addr_by_halves
.addr_by_halves:
	lis	3, cursor@ha
	addi	3, 3, cursor@l
	clrldi	3, 3, 32		/* a 32-bit address: clear what lis sign-extended into the top half */
	blr

	.section ".opd","aw",@progbits
	.align 3
	.globl addr_by_halves
addr_by_halves:
	.quad	.addr_by_halves, .TOC.@tocbase, 0
