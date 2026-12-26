/* SPDX-License-Identifier: GPL-3.0-only */

.section .text, "ax"

/* ------------------------------------------------------------------ */
/*  void outb(uint16_t port, uint8_t val)                              */
/*  Write one byte to an I/O port.                                     */
/* ------------------------------------------------------------------ */
.global outb
.type   outb, @function
outb:
	movl	4(%esp), %edx		/* port */
	movl	8(%esp), %eax		/* val */
	outb	%al, %dx
	ret

/* ------------------------------------------------------------------ */
/*  uint8_t inb(uint16_t port)                                         */
/*  Read one byte from an I/O port.                                    */
/* ------------------------------------------------------------------ */
.global inb
.type   inb, @function
inb:
	movl	4(%esp), %edx		/* port */
	xorl	%eax, %eax
	inb	%dx, %al
	ret

/* ------------------------------------------------------------------ */
/*  void outw(uint16_t port, uint16_t val)                             */
/*  Write one word to an I/O port.                                     */
/* ------------------------------------------------------------------ */
.global outw
.type   outw, @function
outw:
	movl	4(%esp), %edx		/* port */
	movl	8(%esp), %eax		/* val */
	outw	%ax, %dx
	ret

/* ------------------------------------------------------------------ */
/*  uint16_t inw(uint16_t port)                                        */
/*  Read one word from an I/O port.                                    */
/* ------------------------------------------------------------------ */
.global inw
.type   inw, @function
inw:
	movl	4(%esp), %edx		/* port */
	xorl	%eax, %eax
	inw	%dx, %ax
	ret

/* ------------------------------------------------------------------ */
/*  void outl(uint16_t port, uint32_t val)                             */
/*  Write one dword to an I/O port.                                    */
/* ------------------------------------------------------------------ */
.global outl
.type   outl, @function
outl:
	movl	4(%esp), %edx		/* port */
	movl	8(%esp), %eax		/* val */
	outl	%eax, %dx
	ret

/* ------------------------------------------------------------------ */
/*  uint32_t inl(uint16_t port)                                        */
/*  Read one dword from an I/O port.                                   */
/* ------------------------------------------------------------------ */
.global inl
.type   inl, @function
inl:
	movl	4(%esp), %edx		/* port */
	inl	%dx, %eax
	ret

/* ------------------------------------------------------------------ */
/*  void wait(uint32_t ms)                                             */
/*  Busy-wait for approximately the requested number of milliseconds.  */
/* ------------------------------------------------------------------ */
.global wait
.type   wait, @function
wait:
	pushl	%ebx
	pushl	%esi
	movl	12(%esp), %ebx		/* remaining milliseconds */
	testl	%ebx, %ebx
	jz	.Lwait_done

	movl	$0x61, %edx
	inb	%dx, %al
	movzbl	%al, %esi		/* save original port 0x61 */

.Lwait_loop:
	testl	%ebx, %ebx
	jz	.Lwait_restore

	movl	$50, %ecx
	cmpl	%ecx, %ebx
	jae	.Lwait_chunk
	movl	%ebx, %ecx
.Lwait_chunk:
	subl	%ecx, %ebx
	imull	$1193, %ecx, %ecx	/* PIT ticks for this chunk */

	/* Gate channel 2 low before loading a new count. */
	movl	%esi, %eax
	andl	$0xFC, %eax
	movl	$0x61, %edx
	outb	%al, %dx

	/* Channel 2, lobyte/hibyte, mode 0, binary. */
	movl	$0x43, %edx
	movl	$0xB0, %eax
	outb	%al, %dx

	movl	$0x42, %edx
	movl	%ecx, %eax
	outb	%al, %dx
	movl	%ecx, %eax
	shrl	$8, %eax
	outb	%al, %dx

	/* Enable channel 2 gate with the speaker disabled. */
	movl	%esi, %eax
	andl	$0xFD, %eax
	orl	$0x01, %eax
	movl	$0x61, %edx
	outb	%al, %dx

.Lwait_poll:
	movl	$0x61, %edx
	inb	%dx, %al
	testb	$0x20, %al
	jz	.Lwait_poll
	jmp	.Lwait_loop

.Lwait_restore:
	movl	%esi, %eax
	movl	$0x61, %edx
	outb	%al, %dx

.Lwait_done:
	popl	%esi
	popl	%ebx
	ret
