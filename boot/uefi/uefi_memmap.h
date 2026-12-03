/*
 * uefi_memmap.h -- UEFI-Memory-Map  ->  struct mem_entry[] (bootinfo.h)
 *
 * Reine Rechenfunktion: ruft keine UEFI-Dienste auf, darf also auch NACH
 * ExitBootServices() laufen (dort ist jeder Firmware-Aufruf verboten).
 */
#ifndef UEFI_MEMMAP_H
#define UEFI_MEMMAP_H

#include "efi.h"
#include "bootinfo.h"

/*
 * raw / raw_size / desc_size : Ergebnis von GetMemoryMap()
 * out / capacity             : Zielfeld; capacity muss >= Anzahl Descriptoren sein
 * *count                     : Anzahl der Eintraege nach Sortieren + Zusammenfassen
 *
 * Rueckgabe: 0 = ok, -1 = capacity zu klein, -2 = ungueltige Argumente.
 */
int uefi_memmap_convert(const void *raw, UINTN raw_size, UINTN desc_size,
                        struct mem_entry *out, uint32_t capacity, uint32_t *count);

#endif
