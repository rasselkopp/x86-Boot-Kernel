/*
 * bootinfo.h -- Schnittstelle zwischen Bootloader (BIOS/UEFI) und Kernel
 *
 * Wird von BEIDEN Loadern und vom Kernel eingebunden. Freestanding:
 * nur <stdint.h>. Alle Zeiger sind PHYSISCHE Adressen (uint64_t).
 */
#ifndef BOOTINFO_H
#define BOOTINFO_H

#include <stdint.h>

#define BOOTINFO_MAGIC     0x4F464E49544F4F42ULL   /* "BOOTINFO" (little endian) */
#define BOOTINFO_VERSION   1

#define BOOT_METHOD_BIOS   1
#define BOOT_METHOD_UEFI   2

/* Kernel-Mapping: virtuell = physisch + KERNEL_VIRT_BASE (erste 1 GiB). */
#define KERNEL_VIRT_BASE   0xFFFFFFFF80000000ULL

/* Physischer Bereich, in den die Loader den Kernel laden duerfen (muss zu
 * linker/kernel.ld passen: KERNEL_LOAD = 1 MiB; Ende = Grenze des Higher-Half-Fensters). */
#define KERNEL_PHYS_MIN    0x0000000000100000ULL
#define KERNEL_PHYS_MAX    0x0000000040000000ULL

/* Typ-Nummern entsprechen bewusst E820 (1..5), UEFI wird im Loader umgesetzt. */
enum mem_type {
    MEM_FREE         = 1,
    MEM_RESERVED     = 2,
    MEM_ACPI_RECLAIM = 3,
    MEM_ACPI_NVS     = 4,
    MEM_BAD          = 5,
};

struct mem_entry {              /* 24 Byte */
    uint64_t base;
    uint64_t length;
    uint32_t type;              /* enum mem_type */
    uint32_t attr;              /* reserviert, 0 */
};

struct fb_info {                /* 32 Byte; addr == 0 -> kein Framebuffer */
    uint64_t addr;              /* physisch */
    uint32_t width, height, pitch, bpp;
    uint8_t  red_pos,   red_size;
    uint8_t  green_pos, green_size;
    uint8_t  blue_pos,  blue_size;
    uint8_t  _pad[2];
};

struct boot_info {              /* 104 Byte */
    uint64_t magic;             /*  0 */
    uint32_t version;           /*  8 */
    uint32_t size;              /* 12  sizeof(struct boot_info) */
    uint32_t boot_method;       /* 16 */
    uint32_t _pad0;             /* 20 */
    uint64_t mem_map;           /* 24  phys. Zeiger auf struct mem_entry[] */
    uint32_t mem_map_count;     /* 32 */
    uint32_t _pad1;             /* 36 */
    struct fb_info fb;          /* 40 */
    uint64_t rsdp;              /* 72  ACPI RSDP (phys.), 0 = nicht gefunden */
    uint64_t kernel_phys;       /* 80  niedrigste belegte phys. Kernel-Adresse */
    uint64_t kernel_size;       /* 88  Spanne bis Ende (inkl. .bss) */
    uint64_t cmdline;           /* 96  phys. Zeiger auf C-String oder 0 */
};

_Static_assert(sizeof(struct mem_entry) == 24,  "mem_entry ABI");
_Static_assert(sizeof(struct fb_info)   == 32,  "fb_info ABI");
_Static_assert(sizeof(struct boot_info) == 104, "boot_info ABI");

#endif
