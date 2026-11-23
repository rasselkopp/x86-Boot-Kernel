/*
 * stage2.ld -- C-Teil von Stage 2, flaches Binary an fester Adresse.
 * STAGE2C_ADDR kommt per --defsym aus bootlayout.h (Makefile).
 * .bss wird in .data einsortiert, damit objcopy -O binary es mit ausgibt
 * (sonst laege .bss hinter dem Image im Nichts).
 */
OUTPUT_FORMAT(elf64-x86-64)
ENTRY(stage2_main)

SECTIONS
{
    . = STAGE2C_ADDR;
    .text   : { *(.text.entry) *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data   : { *(.data .data.*) *(.bss .bss.*) *(COMMON) }
    /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note.*) }
}
