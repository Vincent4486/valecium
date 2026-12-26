/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * disk.S — BIOS real-mode INT 13h thunk for x86_64 corefs drivers.
 */

.equ THUNK_BASE, 0x500
.equ THUNK_PARAMS, 0x600
.equ THUNK_STACK, 0x7c00
.equ DAP_ADDR, 0x7000

.equ TP_IN_AX, 0x00
.equ TP_IN_BX, 0x02
.equ TP_IN_CX, 0x04
.equ TP_IN_DX, 0x06
.equ TP_IN_ES, 0x08
.equ TP_OUT_AX, 0x0A
.equ TP_OUT_BX, 0x0C
.equ TP_OUT_CX, 0x0E
.equ TP_OUT_DX, 0x10
.equ TP_STATUS, 0x12
.equ TP_IN_SI, 0x14

.section .text
.code64

.type x86_Int13_Thunk, @function
x86_Int13_Thunk:
    pushq %rbp
    movq %rsp, %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, disk_saved_rsp(%rip)

    movq %cr3, %rax
    movq %rax, disk_saved_cr3(%rip)

    cld
    leaq thunk_start(%rip), %rsi
    movl $THUNK_BASE, %edi
    movl $(thunk_end - thunk_start), %ecx
    rep movsb

    pushq $0x08
    leaq compat_enter(%rip), %rax
    pushq %rax
    lretq

.code32
compat_enter:
    cli
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    movw %ax, %ss

    movl %cr0, %eax
    andl $0x7FFFFFFF, %eax
    movl %eax, %cr0

    movl %cr4, %eax
    andl $~0x20, %eax
    movl %eax, %cr4

    movl $0xC0000080, %ecx
    rdmsr
    andl $~0x100, %eax
    wrmsr

    .byte 0xEA
    .long THUNK_BASE + (thunk_pm16 - thunk_start)
    .word 0x28

.code16
thunk_start:
thunk_pm16:
    movw $0x30, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss

    movl %cr0, %eax
    andb $0xFE, %al
    movl %eax, %cr0

    .byte 0xEA
    .word (THUNK_BASE + (thunk_rm - thunk_start))
    .word 0x0000

thunk_rm:
    xorw %ax, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw $THUNK_STACK, %sp

    movw $THUNK_PARAMS, %si
    movw TP_IN_AX(%si), %ax
    movw TP_IN_BX(%si), %bx
    movw TP_IN_CX(%si), %cx
    movw TP_IN_DX(%si), %dx
    movw TP_IN_ES(%si), %es
    movw %si, %di
    movw TP_IN_SI(%si), %si

    int $0x13

    movw %ax, TP_OUT_AX(%di)
    movw %bx, TP_OUT_BX(%di)
    movw %cx, TP_OUT_CX(%di)
    movw %dx, TP_OUT_DX(%di)
    movb $0, TP_STATUS(%di)
    jnc 1f
    movb $1, TP_STATUS(%di)
1:
    cli
    movl %cr0, %eax
    orb $1, %al
    movl %eax, %cr0
    .byte 0x66, 0xEA
    .long compat_restore
    .word 0x08

thunk_end:

.code32
compat_restore:
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    movw %ax, %ss

    movl disk_saved_rsp, %esp

    movl disk_saved_cr3, %eax
    movl %eax, %cr3

    movl %cr4, %eax
    orl $0x20, %eax
    movl %eax, %cr4

    movl $0xC0000080, %ecx
    rdmsr
    orl $0x100, %eax
    wrmsr

    movl %cr0, %eax
    orl $0x80000000, %eax
    movl %eax, %cr0

    ljmp $0x18, $long_return

.code64
long_return:
    movw $0x20, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    movw %ax, %ss

    movq disk_saved_rsp(%rip), %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    ret

/* int DISK_GetDriveParams(uint8_t drive, uint8_t *type,
 *                         uint16_t *cylinders, uint16_t *sectors,
 *                         uint16_t *heads) */
.globl DISK_GetDriveParams
.type DISK_GetDriveParams, @function
DISK_GetDriveParams:
    pushq %rsi
    pushq %rdx
    pushq %rcx
    pushq %r8

    movl $THUNK_PARAMS, %r10d
    movq $0, 0(%r10)
    movq $0, 8(%r10)
    movq $0, 16(%r10)

    movw $0x0800, 0(%r10)
    movb %dil, 6(%r10)
    movb $0, 7(%r10)

    call x86_Int13_Thunk

    popq %r8
    popq %rcx
    popq %rdx
    popq %rsi

    movl $THUNK_PARAMS, %r10d

    movzwl TP_OUT_BX(%r10), %eax
    movb %al, (%rsi)

    movzwl TP_OUT_CX(%r10), %eax
    movl %eax, %r9d
    shrl $8, %r9d
    andl $0xFF, %r9d
    movl %eax, %r11d
    andl $0xFF, %r11d
    shrl $6, %r11d
    shll $8, %r11d
    orl %r9d, %r11d
    incl %r11d
    movw %r11w, (%rdx)

    movl %eax, %r11d
    andl $0xFF, %r11d
    andl $0x3F, %r11d
    movw %r11w, (%rcx)

    movzwl TP_OUT_DX(%r10), %eax
    shrl $8, %eax
    incl %eax
    movw %ax, (%r8)

    movzbl TP_STATUS(%r10), %eax
    ret

/* int DISK_Reset(uint8_t drive) */
.globl DISK_Reset
.type DISK_Reset, @function
DISK_Reset:
    movl $THUNK_PARAMS, %r10d
    movq $0, 0(%r10)
    movq $0, 8(%r10)
    movq $0, 16(%r10)

    movb %dil, 6(%r10)
    movb $0, 7(%r10)

    call x86_Int13_Thunk

    movl $THUNK_PARAMS, %r10d
    movzbl TP_STATUS(%r10), %eax
    ret

/* int DISK_CheckExtendedRead(uint8_t drive) */
.globl DISK_CheckExtendedRead
.type DISK_CheckExtendedRead, @function
DISK_CheckExtendedRead:
    movl $THUNK_PARAMS, %r10d
    movq $0, 0(%r10)
    movq $0, 8(%r10)
    movq $0, 16(%r10)

    movw $0x4100, 0(%r10)
    movw $0x55AA, 2(%r10)
    movb %dil, 6(%r10)
    movb $0, 7(%r10)

    call x86_Int13_Thunk

    movl $THUNK_PARAMS, %r10d
    cmpb $0, TP_STATUS(%r10)
    jne check_extended_no
    movw TP_OUT_BX(%r10), %ax
    cmpw $0xAA55, %ax
    jne check_extended_no
    movl $1, %eax
    ret
check_extended_no:
    xorl %eax, %eax
    ret

/* int DISK_ReadLBA(uint8_t drive, uint64_t lba, uint16_t count, void *buf) */
.globl DISK_ReadLBA
.type DISK_ReadLBA, @function
DISK_ReadLBA:
    movl $THUNK_PARAMS, %r10d
    movq $0, 0(%r10)
    movq $0, 8(%r10)
    movq $0, 16(%r10)

    movl $DAP_ADDR, %r11d
    movq $0, 0(%r11)
    movq $0, 8(%r11)
    movw $0x0010, 0(%r11)
    movw %dx, 2(%r11)

    movl %ecx, %eax
    movl %eax, %r8d
    andl $0xF, %r8d
    shrl $4, %eax
    movw %r8w, 4(%r11)
    movw %ax, 6(%r11)

    movl %esi, 8(%r11)
    shrq $32, %rsi
    movl %esi, 12(%r11)

    movw $0x4200, 0(%r10)
    movb %dil, 6(%r10)
    movb $0, 7(%r10)
    movw $DAP_ADDR, 20(%r10)

    call x86_Int13_Thunk

    movl $THUNK_PARAMS, %r10d
    movzbl TP_STATUS(%r10), %eax
    ret

/* int DISK_Read(uint8_t drive, uint16_t cylinder, uint8_t sector,
 *               uint8_t head, uint8_t count, void *buffer) */
.globl DISK_Read
.type DISK_Read, @function
DISK_Read:
    movl $THUNK_PARAMS, %r10d
    movq $0, 0(%r10)
    movq $0, 8(%r10)
    movq $0, 16(%r10)

    movl %ecx, %r11d
    shll $8, %r11d
    movb %dil, %r11b
    movw %r11w, 6(%r10)

    movl %edx, %ecx
    andl $0x3F, %ecx
    movl %esi, %eax
    movl %eax, %r11d
    shrl $8, %r11d
    andl $3, %r11d
    shll $6, %r11d
    orl %r11d, %ecx
    movb %al, %ch
    movw %cx, 4(%r10)

    movl %r8d, %eax
    andl $0xFF, %eax
    orl $0x0200, %eax
    movw %ax, 0(%r10)

    movl %r9d, %eax
    movl %eax, %ecx
    andl $0xF, %ecx
    shrl $4, %eax
    movw %cx, 2(%r10)
    movw %ax, 8(%r10)

    call x86_Int13_Thunk

    movl $THUNK_PARAMS, %r10d
    movzbl TP_STATUS(%r10), %eax
    ret

.section .bss
.balign 8
disk_saved_rsp:
    .quad 0
disk_saved_cr3:
    .quad 0
