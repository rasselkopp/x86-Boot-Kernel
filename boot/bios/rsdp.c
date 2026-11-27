#include "rsdp.h"
#include "mem.h"
#include "lowmem.h"

static int checksum_ok(const uint8_t *p, size_t len)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < len; i++) sum = (uint8_t)(sum + p[i]);
    return sum == 0;
}

uint64_t rsdp_scan(const uint8_t *start, size_t len)
{
    for (size_t off = 0; off + 20 <= len; off += 16) {
        const uint8_t *p = start + off;
        if (memcmp(p, "RSD PTR ", 8) != 0) continue;
        if (!checksum_ok(p, 20)) continue;
        if (p[15] >= 2) {                                   /* ACPI 2.0+: XSDT-Struktur */
            uint32_t l = (uint32_t)p[20] | (uint32_t)p[21] << 8 |
                         (uint32_t)p[22] << 16 | (uint32_t)p[23] << 24;
            if (l < 36 || off + l > len || !checksum_ok(p, l)) continue;
        }
        return (uint64_t)(uintptr_t)p;
    }
    return 0;
}

uint64_t rsdp_find_bios(void)
{
    uint64_t r;
    uint32_t ebda = (uint32_t)(*(volatile uint16_t *)phys_ptr(0x40E)) << 4;   /* BDA: EBDA-Segment */
    if (ebda >= 0x80000 && ebda < 0xA0000) {
        r = rsdp_scan(phys_ptr(ebda), 1024);
        if (r) return r;
    }
    return rsdp_scan(phys_ptr(0xE0000), 0x20000);
}
