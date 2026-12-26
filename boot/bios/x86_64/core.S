/* SPDX-License-Identifier: GPL-3.0-only */

.code16
.section .entry, "ax"
.global _start

_start:
   jmp _start_code
   .ascii "VLSC"
_start_code:
   movb %dl, boot_drive

   xorw %ax, %ax
   movw %ax, %ds
   movw %ax, %es
   movw %ax, %ss
   movw $0x7C00, %sp

   movb boot_drive, %dl
   call detect_hardware
   movb %al, available_outputs

   movw $stage2_message, %si

print_loop:
   lodsb
   testb %al, %al
   jz done
   movb $0x0e, %ah
   movb $0x00, %bh
   movb $0x0a, %bl
   int $0x10
   jmp print_loop

done:
   cli

   inb $0x92, %al
   orb $0x02, %al
   andb $0xfe, %al
   outb %al, $0x92

   lgdtl gdt_descriptor

   movl %cr0, %eax
   orl $0x1, %eax
   movl %eax, %cr0

   ljmp $0x08, $protected_mode_entry

.code32
protected_mode_entry:
   movw $0x10, %ax
   movw %ax, %ds
   movw %ax, %es
   movw %ax, %fs
   movw %ax, %gs
   movw %ax, %ss
   movl $0x9fc00, %esp

   cld
   movl $__bss_start, %edi
   movl $__bss_end, %ecx
   subl %edi, %ecx
   xorl %eax, %eax
   rep stosb

   movl $pdpt, %eax
   orl $0x03, %eax
   movl %eax, pml4
   movl $0, pml4 + 4

   movl $pd0, %eax
   orl $0x03, %eax
   movl %eax, pdpt
   movl $0, pdpt + 4

   movl $pd1, %eax
   orl $0x03, %eax
   movl %eax, pdpt + 8
   movl $0, pdpt + 12

   movl $pd2, %eax
   orl $0x03, %eax
   movl %eax, pdpt + 16
   movl $0, pdpt + 20

   movl $pd3, %eax
   orl $0x03, %eax
   movl %eax, pdpt + 24
   movl $0, pdpt + 28

   movl $pd0, %edi
   movl $2048, %ecx
   xorl %eax, %eax

fill_pd:
   movl %eax, %edx
   orl $0x83, %edx
   movl %edx, (%edi)
   movl $0, 4(%edi)
   addl $0x200000, %eax
   addl $8, %edi
   decl %ecx
   jnz fill_pd

   movl $pml4, %eax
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

   ljmp $0x18, $long_mode_entry

.code64
long_mode_entry:
   movw $0x20, %ax
   movw %ax, %ds
   movw %ax, %es
   movw %ax, %fs
   movw %ax, %gs
   movw %ax, %ss
   movq $0x9fc00, %rsp
   cld

   movq %cr0, %rax
   andq $~0x4, %rax
   orq $0x2, %rax
   movq %rax, %cr0
   movq %cr4, %rax
   orq $0x600, %rax
   movq %rax, %cr4

   leaq boot_params(%rip), %rbx

   movl $0x6008, %eax
   movq %rax, 0(%rbx)

   movl corefs_start_address(%rip), %eax
   movq %rax, 8(%rbx)

   movb available_outputs(%rip), %al
   movb %al, 16(%rbx)
   movb boot_drive(%rip), %al
   movb %al, 17(%rbx)

   movl $0x5004, %esi
   movl (%rsi), %eax
   movq %rax, 18(%rbx)

   movl $0x5008, %esi
   movb (%rsi), %al
   movb %al, 26(%rbx)

   leaq corefs_partition_uuid(%rip), %rax
   movq %rax, 27(%rbx)
   leaq corefs_partition_label(%rip), %rax
   movq %rax, 35(%rbx)

   movq %rbx, %rdi
   call main

hang:
   hlt
   jmp hang

.section .early_data, "aw"
.align 8
gdt_start:
   .quad 0x0000000000000000
   .quad 0x00cf9a000000ffff
   .quad 0x00cf92000000ffff
   .quad 0x00af9a000000ffff
   .quad 0x00cf92000000ffff
   .quad 0x00009a000000ffff
   .quad 0x000092000000ffff
gdt_end:

gdt_descriptor:
   .word gdt_end - gdt_start - 1
   .quad gdt_start

.balign 4
boot_drive:
   .byte 0

available_outputs:
   .byte 0

.balign 4
corefs_patch_signature:
   .ascii "VLSF"
corefs_start_address:
   .long 0
corefs_partition_label:
   .space 32
corefs_partition_uuid:
   .space 16

.balign 4
boot_params:
   .space 43

stage2_message:
   .asciz "Valecium stage2 bootloader loaded"

.section .bss
.balign 4096
pml4:
   .space 4096
pdpt:
   .space 4096
pd0:
   .space 4096
pd1:
   .space 4096
pd2:
   .space 4096
pd3:
   .space 4096
