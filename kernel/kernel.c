/*
 * kernel.c -- minimaler Kernel zum Testen des Boot-Vertrags.
 */

#include <stdint.h>
#include <stddef.h>
#include "bootinfo.h"
#include "fbcon.h"

/* Die Loader mappen phys 0..1 GiB auch bei KERNEL_VIRT_BASE. */
#define PHYS_TO_VIRT(p)  ((void *)((uint64_t)(p) + KERNEL_VIRT_BASE))

static volatile uint16_t *const vga = (volatile uint16_t *)(KERNEL_VIRT_BASE + 0xB8000);
static unsigned vga_pos;

static void putc(char c)
{
    if (c == '\n') {
        vga_pos = (vga_pos / 80 + 1) * 80;
    } else {
        vga[vga_pos++] = (uint16_t)(0x0700 | (uint8_t)c);
    }
    if (vga_pos >= 80 * 25) {                       /* scrollen */
        for (unsigned i = 0; i < 80 * 24; i++) vga[i] = vga[i + 80];
        for (unsigned i = 80 * 24; i < 80 * 25; i++) vga[i] = 0x0720;
        vga_pos = 80 * 24;
    }
}

static void puts(const char *s) { while (*s) putc(*s++); }

static void puthex(uint64_t v)
{
    static const char hex[] = "0123456789ABCDEF";
    puts("0x");
    for (int i = 60; i >= 0; i -= 4) putc(hex[(v >> i) & 0xF]);
}

static const char *mem_type_name(uint32_t t)
{
    switch (t) {
    case MEM_FREE:         return "frei";
    case MEM_RESERVED:     return "reserviert";
    case MEM_ACPI_RECLAIM: return "ACPI reclaim";
    case MEM_ACPI_NVS:     return "ACPI NVS";
    case MEM_BAD:          return "defekt";
    default:               return "?";
    }
}

__attribute__((noreturn)) static void halt(void)
{
    for (;;) __asm__ volatile("cli; hlt");
}

__attribute__((noreturn)) void kernel_main(uint64_t boot_info_phys)
{
    for (unsigned i = 0; i < 80 * 25; i++) vga[i] = 0x0720;
    vga_pos = 0;

    puts("MyKernel: reached Higher Half\n");

const struct boot_info *bi = PHYS_TO_VIRT(boot_info_phys);
    if (bi->magic != BOOTINFO_MAGIC || bi->size != sizeof *bi) {
        puts("FEHLER: boot_info ungueltig\n");
        halt();
    }

    /* Zuerst das Statusbild: auf echter Hardware oft die einzige sichtbare Ausgabe. */
    int fb_ok = fbcon_status_screen(bi);

    puts("boot_method : "); puts(bi->boot_method == BOOT_METHOD_BIOS ? "BIOS" : "UEFI");
    puts("\nkernel      : "); puthex(bi->kernel_phys);
    puts(" + ");            puthex(bi->kernel_size);
    puts("\nframebuffer : "); puts(fb_ok ? "Statusbild gezeichnet" : "keiner / nicht erreichbar");
    puts("\nrsdp        : "); puthex(bi->rsdp);
    puts("\nmemory map  :\n");

    const struct mem_entry *m = PHYS_TO_VIRT(bi->mem_map);
    for (uint32_t i = 0; i < bi->mem_map_count; i++) {
        puts("  "); puthex(m[i].base);
        puts(" len "); puthex(m[i].length);
        puts(" "); puts(mem_type_name(m[i].type)); putc('\n');
    }

    halt();
}
