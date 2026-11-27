#ifndef BIOS_RSDP_H
#define BIOS_RSDP_H
#include <stdint.h>
#include <stddef.h>
/* Sucht "RSD PTR " auf 16-Byte-Grenzen, prueft Checksummen. 0 = nicht gefunden. */
uint64_t rsdp_scan(const uint8_t *start, size_t len);
/* EBDA (erste 1 KiB) und 0xE0000..0xFFFFF durchsuchen. */
uint64_t rsdp_find_bios(void);
#endif
