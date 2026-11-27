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
#include "lowmem.h"
#include "memmap.h"
#include "elf64.h"
#include "mem.h"
#include "rsdp.h"
#include "paging.h"

struct stage2_args{                 /* von stage2.asm geschrieben (STAGE2_ARGS_ADDR) */
    uint32_t boot_drive;
    uint32_t memmap_count;
    uint32_t staging_base;
    uint32_t kernel_file_size;
};

__attribute__((noreturn)) static void fatal(const char *msg)
{
    con_puts("\nFATAL: ");
    con_puts(msg);
    con_putc('\n');
    for (;;) __asm__ volatile("cli; hlt");
}

/* .text.entry: das Linker-Script legt diese Funktion an STAGE2C_ADDR. */
__attribute__((section(".text.entry"), noreturn, used))
void stage2_main(uint64_t bootinfo_addr)
{
    struct boot_info * bi = phys_ptr(bootinfo_addr);
    const struct stage2_args * args = phys_ptr(STAGE2_ARGS_ADDR);
    const struct mem_entry * map = phys_ptr(MEMMAP_ADDR);
    uint64_t cr3 = 0;
    volatile int64_t delay = 0x4fffff;

    con_puts("Hier stage2_main_C\n");

    if( bootinfo_addr != BOOTINFO_ADDR){
	fatal("BOOTINFO_ADDR FAILED\n");
    }
    con_puts("BOOTINFO_ADDR SUCCESSFUL: ");
    con_puthex((uint64_t)bi);
    con_puts("\n");

    if( (*args).memmap_count == 0 || (*args).memmap_count > MEMMAP_MAX ){
    	uint64_t hilf = (*args).memmap_count;
	con_puthex(hilf);
	fatal("MEMMAP COUNT NOT VALID\n");
    }

    if( !memmap_range_is_free( map, (*args).memmap_count, (*args).staging_base, (*args).kernel_file_size) ){
    	fatal("MEMMAP TEST FAILED\n");
    }
    con_puts("MEMMAP TEST SUCCESSFUL\n");

    struct elf64_params ep = {
        .file        = (const void *)(uintptr_t)args->staging_base,
        .file_size   = args->kernel_file_size,
        .min_phys    = KERNEL_PHYS_MIN,
        .max_phys    = KERNEL_PHYS_MAX,
        .virt_offset = KERNEL_VIRT_BASE,
        .avoid_base  = args->staging_base,
        .avoid_len   = args->kernel_file_size,
        .map         = map,
        .map_count   = args->memmap_count,
    };

    struct elf64_info info;
    enum elf64_status st = elf64_load(&ep, &info);
    if (st != ELF_OK) fatal(elf64_strerror(st));

    con_puts("Kernel geladen: phys "); con_puthex(info.phys_lo);
    con_puts(" .. ");                  con_puthex(info.phys_hi);
    con_puts("\nEntry (virt)  : ");    con_puthex(info.entry);
    con_putc('\n');

    memset(bi, 0, sizeof *bi);

    bi->magic         = BOOTINFO_MAGIC;
    bi->version       = BOOTINFO_VERSION;
    bi->size          = sizeof *bi;
    bi->boot_method   = BOOT_METHOD_BIOS;
    bi->mem_map       = MEMMAP_ADDR;
    bi->mem_map_count = args->memmap_count;
    bi->rsdp          = rsdp_find_bios();
    bi->kernel_phys   = info.phys_lo;
    bi->kernel_size   = info.phys_hi - info.phys_lo;
    /* bi->fb bleibt 0: VBE/GOP folgt spaeter. */

    cr3 = paging_build_boot_tables((void *)FINAL_PT_ADDR);

    con_puts("Sprung in den Kernel...\n");

    while(delay > 0){delay--;} 

    /* Identity-Map bleibt in den neuen Tabellen erhalten -> der CR3-Wechsel
     * ist hier gefahrlos (Code, Stack und Daten liegen unter 1 GiB). */
    __asm__ volatile(
        "cli\n\t"
        "mov %[cr3], %%cr3\n\t"
        "jmp *%[entry]\n\t"
        :
        : [cr3] "r"(cr3), [entry] "r"(info.entry), "D"((uint64_t)BOOTINFO_ADDR)
        : "memory");
    __builtin_unreachable();

}
