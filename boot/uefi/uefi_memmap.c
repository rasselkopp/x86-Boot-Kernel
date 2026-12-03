#include "uefi_memmap.h"

/*
 * Abbildung EFI_MEMORY_TYPE -> enum mem_type
 *
 * FREE:  Conventional + BootServices Code/Data. Letztere gehoeren uns erst
 *        NACH ExitBootServices() -- genau dann wird diese Funktion benutzt.
 * LoaderCode/Data bleiben RESERVED: dort liegen Kernel-Image, boot_info,
 *        Page Tables und Stack. Der Kernel darf sie freigeben, wenn er sie
 *        nicht mehr braucht (er kennt die Bereiche aus boot_info).
 * RuntimeServices, MMIO, PAL, Reserved: gehoeren der Firmware/Hardware.
 */
static uint32_t map_type(UINT32 t)
{
    switch (t) {
    case EfiConventionalMemory:
    case EfiBootServicesCode:
    case EfiBootServicesData:    return MEM_FREE;
    case EfiACPIReclaimMemory:   return MEM_ACPI_RECLAIM;
    case EfiACPIMemoryNVS:       return MEM_ACPI_NVS;
    case EfiUnusableMemory:      return MEM_BAD;
    default:                     return MEM_RESERVED;    /* inkl. unbekannter/neuer Typen */
    }
}

int uefi_memmap_convert(const void *raw, UINTN raw_size, UINTN desc_size,
                        struct mem_entry *out, uint32_t capacity, uint32_t *count)
{
    if (!raw || !out || !count || desc_size < sizeof(EFI_MEMORY_DESCRIPTOR))
        return -2;

    UINTN n_desc = raw_size / desc_size;
    uint32_t n = 0;

    /* 1. Descriptoren umrechnen (Schrittweite = desc_size!) */
    for (UINTN i = 0; i < n_desc; i++) {
        const EFI_MEMORY_DESCRIPTOR *d =
            (const EFI_MEMORY_DESCRIPTOR *)((const uint8_t *)raw + i * desc_size);
        if (d->NumberOfPages == 0) continue;
        if (n >= capacity) return -1;

        uint64_t len = d->NumberOfPages * 4096ULL;
        if (len / 4096ULL != d->NumberOfPages || d->PhysicalStart + len < d->PhysicalStart)
            return -2;                                     /* Ueberlauf */

        out[n].base   = d->PhysicalStart;
        out[n].length = len;
        out[n].type   = map_type(d->Type);
        out[n].attr   = 0;
        n++;
    }

    /* 2. Nach Basisadresse sortieren (die Spec garantiert keine Reihenfolge).
     *    Insertion Sort: wenige hundert Eintraege, keine Hilfsspeicher noetig. */
    for (uint32_t i = 1; i < n; i++) {
        struct mem_entry key = out[i];
        uint32_t j = i;
        while (j > 0 && out[j - 1].base > key.base) { out[j] = out[j - 1]; j--; }
        out[j] = key;
    }

    /* 3. Aneinandergrenzende Eintraege gleichen Typs verschmelzen. */
    uint32_t m = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (m > 0 && out[m - 1].type == out[i].type &&
            out[m - 1].base + out[m - 1].length == out[i].base) {
            out[m - 1].length += out[i].length;
        } else {
            out[m++] = out[i];
        }
    }

    *count = m;
    return 0;
}
