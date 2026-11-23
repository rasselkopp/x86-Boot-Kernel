/*
 * stage2_main.c -- Stage 2, 64-Bit-Teil
 *
 * Wird von stage2.asm im Long Mode aufgerufen (RDI = BOOTINFO_ADDR).
 * Zu diesem Zeitpunkt gilt: Identity-Map der ersten 1 GiB, Interrupts aus,
 * Kernel-ELF liegt komplett bei STAGING_ADDR, E820 ist normalisiert in
 * MEMMAP_ADDR. Aufgaben: ELF laden, boot_info fuellen, Final-Page-Tables
 * bauen, in den Kernel springen.
 */
#include <stdint.h>
#include <stddef.h>
#include "bootinfo.h"
#include "bootlayout.h"
#include "console.h"


/* .text.entry: das Linker-Script legt diese Funktion an STAGE2C_ADDR. */
__attribute__((section(".text.entry"), noreturn, used))
void stage2_main(uint64_t bootinfo_addr)
{
    con_puts("Hier stage2_main_C\n");

    while(1){}
}
