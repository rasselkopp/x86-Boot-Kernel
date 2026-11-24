/*
 * kernel.ld -- Higher-Half-Kernel
 *
 *   virtuell (VMA) = 0xFFFFFFFF80000000 + 0x100000
 *   physisch (LMA) = 0x100000                       (1 MiB)
 *
 * Der Bootloader liest NUR die Program Headers: p_paddr = wohin kopieren,
 * p_vaddr = wo der Kernel laeuft. Es gilt immer  vaddr = paddr + KERNEL_VMA.
 */
OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(_start)

KERNEL_VMA  = 0xFFFFFFFF80000000;     /* == KERNEL_VIRT_BASE in bootinfo.h */
KERNEL_LOAD = 0x100000;

PHDRS
{
    text   PT_LOAD FLAGS(5);          /* R X */
    rodata PT_LOAD FLAGS(4);          /* R   */
    data   PT_LOAD FLAGS(6);          /* R W */
}

SECTIONS
{
    . = KERNEL_VMA + KERNEL_LOAD;
    __kernel_virt_start = .;

    .text : AT(ADDR(.text) - KERNEL_VMA)
    {
        *(.text.entry)                /* _start muss vorn liegen */
        *(.text .text.*)
    } :text

    . = ALIGN(4096);
    .rodata : AT(ADDR(.rodata) - KERNEL_VMA)
    {
        *(.rodata .rodata.*)
    } :rodata

    . = ALIGN(4096);
    .data : AT(ADDR(.data) - KERNEL_VMA)
    {
        *(.data .data.*)
    } :data

    .bss : AT(ADDR(.bss) - KERNEL_VMA)
    {
        __bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        __bss_end = .;
    } :data

    . = ALIGN(4096);
    __kernel_virt_end = .;

    /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note.*) }
}
