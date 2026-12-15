/*
 * host_test.c -- testet die gemeinsamen Loader-Bausteine auf dem Entwicklungsrechner:
 *   elf64.c, memmap.c, paging.c, rsdp.c
 * Aufruf:  host_test <kernel.elf>
 */
#ifndef ELF64_PHYS_PTR
#error "ELF64_PHYS_PTR muss gesetzt sein: gcc ... -Itests -include sim.h '-DELF64_PHYS_PTR(p)=sim_ptr(p)' (siehe Makefile-Regel)"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "bootinfo.h"
#include "bootlayout.h"
#include "elf64.h"
#include "memmap.h"
#include "paging.h"
#include "rsdp.h"

/* Simulierter physischer Speicher: 8 MiB ab Adresse 0. */
#define SIM_SIZE (8u << 20)
static uint8_t *sim;
void *sim_ptr(uint64_t phys)
{
    if (phys >= SIM_SIZE) { fprintf(stderr, "sim: Zugriff ausserhalb %#lx\n", (unsigned long)phys); abort(); }
    return sim + phys;
}

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("  FAIL  %s:%d  %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

/* Die gemeinsame Software-MMU (boot/common/paging.c) */
static int translate(uint64_t cr3, uint64_t va, uint64_t *pa) { return paging_translate(cr3, va, pa); }

static void test_paging(void)
{
    printf("[paging]\n");
    void *mem = aligned_alloc(4096, PAGING_TABLE_BYTES);
    uint64_t cr3 = paging_build_boot_tables(mem);
    uint64_t pa;

    CHECK(cr3 == (uint64_t)(uintptr_t)mem);
    CHECK(translate(cr3, 0x1000, &pa) && pa == 0x1000);                         /* Identity */
    CHECK(translate(cr3, 0xB8000, &pa) && pa == 0xB8000);                       /* VGA      */
    CHECK(translate(cr3, 0xFEE00000ULL, &pa) && pa == 0xFEE00000ULL);           /* LAPIC    */
    CHECK(translate(cr3, 0xFFFFFFFFULL, &pa) && pa == 0xFFFFFFFFULL);           /* Ende 4G  */
    CHECK(!translate(cr3, 0x100000000ULL, &pa));                                /* ab 4G aus*/

    CHECK(translate(cr3, KERNEL_VIRT_BASE + 0x100000, &pa) && pa == 0x100000); /* Kernel   */
    CHECK(translate(cr3, KERNEL_VIRT_BASE + 0xB8000, &pa) && pa == 0xB8000);
    CHECK(translate(cr3, KERNEL_VIRT_BASE + 0x3FFFFFFF, &pa) && pa == 0x3FFFFFFF);
    CHECK(!translate(cr3, KERNEL_VIRT_BASE + 0x40000000, &pa));                 /* Fenster 1G*/
    CHECK(!translate(cr3, 0xFFFF800000000000ULL, &pa));                         /* sonst leer*/
    CHECK(!translate(cr3, 0x0000800000000000ULL, &pa));                         /* nicht kanonisch */
    free(mem);

    /* translate() selbst: 1-GiB- und 4-KiB-Seiten (der Builder erzeugt nur 2 MiB) */
    uint64_t *t = aligned_alloc(4096, 5 * 4096);
    memset(t, 0, 5 * 4096);
    uint64_t b = (uint64_t)(uintptr_t)t;
    t[0]        = (b + 0x1000) | 3;                    /* PML4[0] -> PDPT              */
    t[512 + 1]  = 0x40000000ULL | 3 | 0x80;            /* PDPT[1] = 1-GiB-Seite @ 1 GiB */
    t[512 + 2]  = (b + 0x2000) | 3;                    /* PDPT[2] -> PD                */
    t[1024 + 0] = (b + 0x3000) | 3;                    /* PD[0]   -> PT                */
    t[1536 + 5] = 0x123000ULL | 3;                     /* PT[5]   = 4-KiB-Seite        */
    CHECK(translate(b, 0x40000000ULL + 0x12345678, &pa) && pa == 0x40000000ULL + 0x12345678);
    CHECK(translate(b, 0x80000000ULL + 5 * 4096 + 0xABC, &pa) && pa == 0x123ABC);
    CHECK(!translate(b, 0x80000000ULL + 6 * 4096, &pa));
    free(t);
}

static void test_memmap(void)
{
    printf("[memmap]\n");
    struct mem_entry m[] = {
        { 0x000000, 0x09FC00, MEM_FREE,     0 },
        { 0x09FC00, 0x000400, MEM_RESERVED, 0 },
        { 0x0F0000, 0x010000, MEM_RESERVED, 0 },
        { 0x100000, 0x300000, MEM_FREE,     0 },    /* 1..4 MiB          */
        { 0x400000, 0x400000, MEM_FREE,     0 },    /* 4..8 MiB, aneinandergrenzend */
        { 0x800000, 0x100000, MEM_ACPI_RECLAIM, 0 },
    };
    uint32_t n = sizeof m / sizeof m[0];

    CHECK( memmap_range_is_free(m, n, 0x100000, 0x1000));
    CHECK( memmap_range_is_free(m, n, 0x100000, 0x700000));     /* ueber Eintragsgrenze */
    CHECK(!memmap_range_is_free(m, n, 0x100000, 0x700001));     /* 1 Byte in ACPI       */
    CHECK(!memmap_range_is_free(m, n, 0x0F0000, 0x20000));      /* ueberlappt Reserved  */
    CHECK(!memmap_range_is_free(m, n, 0x9F000, 0x2000));
    CHECK( memmap_range_is_free(m, n, 0x1234, 0));              /* leer = ok            */
    CHECK(!memmap_range_is_free(m, n, UINT64_MAX - 4, 100));    /* Ueberlauf            */

    /* Fehlerhafte BIOS-Tabelle: Reserved liegt mitten in einem FREE-Eintrag */
    struct mem_entry bad[] = {
        { 0x100000, 0x400000, MEM_FREE, 0 },
        { 0x200000, 0x001000, MEM_RESERVED, 0 },
    };
    CHECK(!memmap_range_is_free(bad, 2, 0x180000, 0x100000));
    CHECK( memmap_range_is_free(bad, 2, 0x300000, 0x100000));
}

static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(2); }
    fseek(f, 0, SEEK_END); *size = (size_t)ftell(f); rewind(f);
    uint8_t *b = malloc(*size);
    if (fread(b, 1, *size, f) != *size) exit(2);
    fclose(f);
    return b;
}

static void test_elf(const char *path)
{
    printf("[elf64]\n");
    size_t size;
    uint8_t *elf = read_file(path, &size);

    struct mem_entry map[] = {
        { 0x000000, 0x09FC00, MEM_FREE, 0 },
        { 0x09FC00, 0x000400, MEM_RESERVED, 0 },
        { 0x100000, 0x700000, MEM_FREE, 0 },
    };
    struct elf64_params p = {
        .file = elf, .file_size = size,
        .min_phys = KERNEL_PHYS_MIN, .max_phys = KERNEL_PHYS_MAX,
        .virt_offset = KERNEL_VIRT_BASE,
        .avoid_base = STAGING_ADDR, .avoid_len = size,
        .map = map, .map_count = 3,
    };
    struct elf64_info info;

    /* --- Erfolgsfall --- */
    memset(sim, 0xAA, SIM_SIZE);                              /* Muell vorbelegen -> .bss muss genullt werden */
    enum elf64_status st = elf64_load(&p, &info);
    printf("  load -> %s, entry=%#lx phys=[%#lx,%#lx)\n", elf64_strerror(st),
           (unsigned long)info.entry, (unsigned long)info.phys_lo, (unsigned long)info.phys_hi);
    CHECK(st == ELF_OK);
    CHECK(info.entry == KERNEL_VIRT_BASE + 0x100000);
    CHECK(info.phys_lo == 0x100000);
    CHECK(info.phys_hi > info.phys_lo);

    /* Inhalt: erste Bytes von .text identisch mit Datei (Offset 0x1000) */
    CHECK(memcmp(sim + 0x100000, elf + 0x1000, 64) == 0);
    /* .bss (alle Teile mit memsz > filesz, aus den Program Headers) wirklich genullt */
    {
        const struct elf64_ehdr *eh = (const struct elf64_ehdr *)elf;
        const struct elf64_phdr *ph = (const struct elf64_phdr *)(elf + eh->e_phoff);
        int zero = 1, nbss = 0;
        for (unsigned i = 0; i < eh->e_phnum; i++) {
            if (ph[i].p_type != PT_LOAD || ph[i].p_memsz <= ph[i].p_filesz) continue;
            nbss++;
            for (uint64_t a = ph[i].p_paddr + ph[i].p_filesz; a < ph[i].p_paddr + ph[i].p_memsz; a++)
                if (sim[a]) { zero = 0; break; }
        }
        CHECK(nbss >= 1);
        CHECK(zero);
    }
    /* nichts ausserhalb des Kernels angefasst */
    CHECK(sim[0xFFFFF] == 0xAA && sim[info.phys_hi] == 0xAA);

    /* --- check/copy getrennt (UEFI-Weg): check schreibt nichts, copy schon --- */
    memset(sim, 0xAA, SIM_SIZE);
    {
        struct elf64_info i2;
        CHECK(elf64_check(&p, &i2) == ELF_OK);
        CHECK(i2.phys_lo == 0x100000 && i2.phys_hi == info.phys_hi);
        CHECK(sim[0x100000] == 0xAA);                       /* noch nichts kopiert */
        elf64_copy(&p);
        CHECK(memcmp(sim + 0x100000, elf + 0x1000, 64) == 0);
    }

    /* --- Fehlerfaelle: es darf NICHTS geschrieben werden --- */
    uint8_t *bad = malloc(size);
    struct elf64_params q = p;
    q.file = bad;

    memcpy(bad, elf, size); bad[1] = 'X';
    memset(sim, 0xAA, SIM_SIZE);
    CHECK(elf64_load(&q, &info) == ELF_ERR_MAGIC);

    memcpy(bad, elf, size); ((struct elf64_ehdr *)bad)->e_machine = 3;      /* i386 */
    CHECK(elf64_load(&q, &info) == ELF_ERR_MACHINE);

    memcpy(bad, elf, size); ((struct elf64_ehdr *)bad)->e_type = 3;         /* ET_DYN */
    CHECK(elf64_load(&q, &info) == ELF_ERR_TYPE);

    memcpy(bad, elf, size); bad[4] = 1;                                     /* ELF32 */
    CHECK(elf64_load(&q, &info) == ELF_ERR_FORMAT);

    q.file_size = 40;
    CHECK(elf64_load(&q, &info) == ELF_ERR_TOO_SMALL);

    memcpy(bad, elf, size); q.file_size = 0x1100;                           /* Datei abgeschnitten */
    CHECK(elf64_load(&q, &info) == ELF_ERR_SEG_FILE);
    q.file_size = size;

    {   /* vaddr passt nicht zu paddr */
        memcpy(bad, elf, size);
        struct elf64_phdr *ph = (struct elf64_phdr *)(bad + ((struct elf64_ehdr *)bad)->e_phoff);
        ph[0].p_vaddr += 0x1000;
        CHECK(elf64_load(&q, &info) == ELF_ERR_SEG_VIRT);
    }
    {   /* Ziel unter 1 MiB */
        memcpy(bad, elf, size);
        struct elf64_phdr *ph = (struct elf64_phdr *)(bad + ((struct elf64_ehdr *)bad)->e_phoff);
        ph[0].p_paddr = 0x8000; ph[0].p_vaddr = KERNEL_VIRT_BASE + 0x8000;
        CHECK(elf64_load(&q, &info) == ELF_ERR_SEG_PHYS);
    }
    {   /* filesz > memsz */
        memcpy(bad, elf, size);
        struct elf64_phdr *ph = (struct elf64_phdr *)(bad + ((struct elf64_ehdr *)bad)->e_phoff);
        ph[0].p_filesz = ph[0].p_memsz + 1;
        CHECK(elf64_load(&q, &info) == ELF_ERR_SEG_SIZE);
    }
    {   /* Entry ausserhalb aller Segmente */
        memcpy(bad, elf, size);
        ((struct elf64_ehdr *)bad)->e_entry = KERNEL_VIRT_BASE + 0x900000;
        CHECK(elf64_load(&q, &info) == ELF_ERR_ENTRY);
    }
    {   /* Ziel ist laut E820 kein RAM */
        struct mem_entry small[] = { { 0x100000, 0x1000, MEM_FREE, 0 } };
        struct elf64_params r = p; r.map = small; r.map_count = 1;
        CHECK(elf64_load(&r, &info) == ELF_ERR_SEG_MEM);
    }
    {   /* Ziel ueberlappt die Staging-Kopie */
        struct elf64_params r = p; r.avoid_base = 0x100800; r.avoid_len = 0x1000;
        CHECK(elf64_load(&r, &info) == ELF_ERR_SEG_AVOID);
    }
    {   /* ohne Memory-Map (UEFI-Weg) funktioniert es trotzdem */
        struct elf64_params r = p; r.map = NULL; r.map_count = 0;
        CHECK(elf64_load(&r, &info) == ELF_OK);
    }
    {   /* Program-Header-Tabelle zeigt ins Nirgendwo */
        memcpy(bad, elf, size);
        ((struct elf64_ehdr *)bad)->e_phoff = size - 8;
        CHECK(elf64_load(&q, &info) == ELF_ERR_PHDR);
    }
    free(bad); free(elf);
}

static void test_rsdp(void)
{
    printf("[rsdp]\n");
    uint8_t area[256] = {0};
    CHECK(rsdp_scan(area, sizeof area) == 0);

    /* Rev-0-RSDP bei Offset 0x40 mit gueltiger Checksumme */
    uint8_t *r = area + 0x40;
    memcpy(r, "RSD PTR ", 8);
    r[9] = 'B'; r[15] = 0;
    uint8_t sum = 0; for (int i = 0; i < 20; i++) sum = (uint8_t)(sum + r[i]);
    r[8] = (uint8_t)(0x100 - sum);
    CHECK(rsdp_scan(area, sizeof area) == (uint64_t)(uintptr_t)r);

    r[10] ^= 1;                                               /* Checksumme kaputt */
    CHECK(rsdp_scan(area, sizeof area) == 0);
    r[10] ^= 1;

    /* nicht auf 16-Byte-Grenze -> darf nicht gefunden werden */
    memset(area, 0, sizeof area);
    r = area + 0x48;
    memcpy(r, "RSD PTR ", 8); r[15] = 0;
    sum = 0; for (int i = 0; i < 20; i++) sum = (uint8_t)(sum + r[i]);
    r[8] = (uint8_t)(0x100 - sum);
    CHECK(rsdp_scan(area, sizeof area) == 0);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s kernel.elf\n", argv[0]); return 2; }
    sim = calloc(1, SIM_SIZE);
    test_paging();
    test_memmap();
    test_elf(argv[1]);
    test_rsdp();
    printf("\n%s (%d Fehler)\n", failures ? "FEHLGESCHLAGEN" : "ALLE TESTS OK", failures);
    return failures ? 1 : 0;
}
