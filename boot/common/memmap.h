#ifndef BOOT_MEMMAP_H
#define BOOT_MEMMAP_H
#include <stdint.h>
#include "bootinfo.h"

/*
 * Liefert 1, wenn der Bereich [base, base+len) vollstaendig von Eintraegen
 * des Typs MEM_FREE ueberdeckt wird UND kein nicht-freier Eintrag ihn
 * schneidet (konservativ gegen ueberlappende/fehlerhafte E820-Tabellen).
 */
int memmap_range_is_free(const struct mem_entry *map, uint32_t count,
                         uint64_t base, uint64_t len);
#endif
