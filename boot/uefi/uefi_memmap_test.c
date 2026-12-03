/* Host-Test fuer boot/uefi/uefi_memmap.c */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "uefi_memmap.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define DESC 48                         /* DescriptorSize groesser als sizeof (40) -> Realfall */
static uint8_t raw[DESC * 16];
static unsigned nraw;

static void add(UINT32 type, UINT64 start, UINT64 pages)
{
    EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)(raw + nraw * DESC);
    memset(d, 0xEE, DESC);              /* Padding mit Muell fuellen */
    d->Type = type; d->PhysicalStart = start; d->NumberOfPages = pages;
    d->VirtualStart = 0; d->Attribute = 0xF;
    nraw++;
}

int main(void)
{
    struct mem_entry out[16];
    uint32_t n;

    /* absichtlich unsortiert; 2 Nachbarn gleichen Typs; Conventional+BootServices verschmelzen */
    add(EfiConventionalMemory,  0x100000, 0x100);      /* 1 MiB .. 1 MiB+1 MiB        */
    add(EfiReservedMemoryType,  0x000000, 0x01);
    add(EfiBootServicesData,    0x200000, 0x10);       /* grenzt an Conventional -> merge (beide FREE) */
    add(EfiLoaderData,          0x300000, 0x20);       /* Kernel -> RESERVED          */
    add(EfiACPIReclaimMemory,   0x7F000000, 0x8);
    add(EfiRuntimeServicesCode, 0x7F100000, 0x4);
    add(EfiRuntimeServicesData, 0x7F104000, 0x4);      /* grenzt an RuntimeCode -> merge (beide RESERVED) */
    add(EfiMemoryMappedIO,      0xFEE00000, 0x1);
    add(EfiUnusableMemory,      0x7F200000, 0x2);
    add(EfiConventionalMemory,  0x400000, 0);          /* 0 Seiten -> wird ignoriert  */
    add(99,                     0x500000, 0x4);        /* unbekannter Typ -> RESERVED */

    int rc = uefi_memmap_convert(raw, nraw * DESC, DESC, out, 16, &n);
    CHECK(rc == 0);
    for (uint32_t i = 0; i < n; i++)
        printf("  %#010lx +%#lx typ %u\n", (unsigned long)out[i].base, (unsigned long)out[i].length, out[i].type);

    CHECK(n == 8);
    for (uint32_t i = 1; i < n; i++) CHECK(out[i - 1].base < out[i].base);          /* sortiert */

    CHECK(out[0].base == 0 && out[0].type == MEM_RESERVED);
    CHECK(out[1].base == 0x100000 && out[1].length == 0x110000 && out[1].type == MEM_FREE);   /* merge */
    CHECK(out[2].base == 0x300000 && out[2].type == MEM_RESERVED);                  /* LoaderData */
    CHECK(out[3].base == 0x500000 && out[3].type == MEM_RESERVED);                  /* Typ 99    */
    CHECK(out[4].type == MEM_ACPI_RECLAIM);
    CHECK(out[5].base == 0x7F100000 && out[5].length == 0x8000 && out[5].type == MEM_RESERVED); /* merge */
    CHECK(out[6].type == MEM_BAD);
    CHECK(out[7].base == 0xFEE00000 && out[7].type == MEM_RESERVED);

    /* Fehlerfaelle */
    CHECK(uefi_memmap_convert(raw, nraw * DESC, DESC, out, 3, &n) == -1);           /* capacity zu klein */
    CHECK(uefi_memmap_convert(raw, nraw * DESC, 16, out, 16, &n) == -2);            /* desc_size < sizeof */
    CHECK(uefi_memmap_convert(0, 0, DESC, out, 16, &n) == -2);

    nraw = 0; add(EfiConventionalMemory, 0xFFFFFFFFFFFFF000ULL, 0x10);               /* Ueberlauf */
    CHECK(uefi_memmap_convert(raw, nraw * DESC, DESC, out, 16, &n) == -2);

    nraw = 0;                                                                         /* leere Map */
    CHECK(uefi_memmap_convert(raw, 0, DESC, out, 16, &n) == 0 && n == 0);

    printf(fails ? "uefi_memmap: FEHLER (%d)\n" : "uefi_memmap: OK\n", fails);
    return fails != 0;
}
