#include "memmap.h"

static uint64_t entry_end(const struct mem_entry *e)
{
    uint64_t end = e->base + e->length;
    return end < e->base ? UINT64_MAX : end;      /* Ueberlauf abfangen */
}

int memmap_range_is_free(const struct mem_entry *map, uint32_t count,
                         uint64_t base, uint64_t len)
{
    if (len == 0) return 1;
    uint64_t end = base + len;
    if (end < base) return 0;

    /* 1. Abdeckung: von 'cur' aus FREE-Eintraege aneinanderreihen. */
    uint64_t cur = base;
    while (cur < end) {
        uint64_t best = cur;
        for (uint32_t i = 0; i < count; i++) {
            if (map[i].type != MEM_FREE || map[i].length == 0) continue;
            if (map[i].base <= cur && cur < entry_end(&map[i]) &&
                entry_end(&map[i]) > best)
                best = entry_end(&map[i]);
        }
        if (best == cur) return 0;                 /* Luecke */
        cur = best;
    }

    /* 2. Kein reservierter/ACPI/defekter Eintrag darf hineinragen. */
    for (uint32_t i = 0; i < count; i++) {
        if (map[i].type == MEM_FREE || map[i].length == 0) continue;
        if (map[i].base < end && entry_end(&map[i]) > base) return 0;
    }
    return 1;
}
