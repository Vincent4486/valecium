/* SPDX-License-Identifier: GPL-3.0-only */

ENTRY(_start)

SECTIONS
{
    . = 0x7E00;

    .entry : AT(0)
    {
        KEEP(*(.entry*))
    }

    .early_data :
    {
        *(.early_data*)
    }

    .text :
    {
        *(.text*)
        *(.rodata*)
        *(.data*)
    }

    .bss (NOLOAD) :
    {
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        __bss_end = .;
    }
    /DISCARD/ :
    {
        *(.eh_frame*)
        *(.note.gnu.property*)
    }
    ASSERT(__bss_end <= 0x90000, "stage2 overlaps corefs")
}
