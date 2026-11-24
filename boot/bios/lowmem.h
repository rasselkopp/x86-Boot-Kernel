/*
 * lowmem.h -- Zugriff auf feste physische Adressen (BDA, boot_info, ...).
 *
 * GCC haelt Konstanten < 4 KiB fuer NULL-nahe Zeiger und optimiert/warnt
 * entsprechend. Der leere asm-Block macht die Adresse fuer den Optimierer
 * undurchsichtig, ohne Code zu erzeugen.
 */
#ifndef BIOS_LOWMEM_H
#define BIOS_LOWMEM_H
#include <stdint.h>

static inline void *phys_ptr(uint64_t addr)
{
    uintptr_t a = (uintptr_t)addr;
    __asm__("" : "+r"(a));
    return (void *)a;
}
#endif
