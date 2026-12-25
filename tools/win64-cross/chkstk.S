/* Stack probe for frames larger than a page (x86-64 Windows, MinGW ABI).
   In: RAX = bytes the caller will allocate. Touches every 4 KiB page from
   the caller's stack pointer down so Windows' guard page grows the stack.
   Preserves all registers; the caller subtracts RAX from RSP itself. */
	.text
	.globl	___chkstk_ms
	.def	___chkstk_ms; .scl 2; .type 32; .endef
___chkstk_ms:
	pushq	%rcx
	pushq	%rax
	cmpq	$0x1000, %rax
	leaq	24(%rsp), %rcx		/* caller's RSP (past return address and 2 pushes) */
	jb	2f
1:	subq	$0x1000, %rcx
	orq	$0x0, (%rcx)		/* probe one page */
	subq	$0x1000, %rax
	cmpq	$0x1000, %rax
	ja	1b
2:	subq	%rax, %rcx
	orq	$0x0, (%rcx)		/* probe the last partial page */
	popq	%rax
	popq	%rcx
	ret
