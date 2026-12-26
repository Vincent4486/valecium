/* SPDX-License-Identifier: GPL-3.0-only */

.section .text, "ax"
.code64

.global outb
.type outb, @function
outb:
    movl %edi, %edx
    movl %esi, %eax
    outb %al, %dx
    ret

.global inb
.type inb, @function
inb:
    movl %edi, %edx
    xorl %eax, %eax
    inb %dx, %al
    ret

.global outw
.type outw, @function
outw:
    movl %edi, %edx
    movl %esi, %eax
    outw %ax, %dx
    ret

.global inw
.type inw, @function
inw:
    movl %edi, %edx
    xorl %eax, %eax
    inw %dx, %ax
    ret

.global outl
.type outl, @function
outl:
    movl %edi, %edx
    movl %esi, %eax
    outl %eax, %dx
    ret

.global inl
.type inl, @function
inl:
    movl %edi, %edx
    inl %dx, %eax
    ret

.global wait
.type wait, @function
wait:
    movl %edi, %r8d
    testl %r8d, %r8d
    jz .Lwait_done

    movl $0x61, %edx
    inb %dx, %al
    movzbl %al, %esi

.Lwait_loop:
    testl %r8d, %r8d
    jz .Lwait_restore

    movl $50, %ecx
    cmpl %ecx, %r8d
    jae .Lwait_chunk
    movl %r8d, %ecx
.Lwait_chunk:
    subl %ecx, %r8d
    imull $1193, %ecx, %ecx

    movl %esi, %eax
    andl $0xFC, %eax
    movl $0x61, %edx
    outb %al, %dx

    movl $0x43, %edx
    movl $0xB0, %eax
    outb %al, %dx

    movl $0x42, %edx
    movl %ecx, %eax
    outb %al, %dx
    movl %ecx, %eax
    shrl $8, %eax
    outb %al, %dx

    movl %esi, %eax
    andl $0xFD, %eax
    orl $0x01, %eax
    movl $0x61, %edx
    outb %al, %dx

.Lwait_poll:
    movl $0x61, %edx
    inb %dx, %al
    testb $0x20, %al
    jz .Lwait_poll
    jmp .Lwait_loop

.Lwait_restore:
    movl %esi, %eax
    movl $0x61, %edx
    outb %al, %dx

.Lwait_done:
    ret
