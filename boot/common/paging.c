#include "paging.h"
#include "mem.h"

#define PTE_P   0x01ULL
#define PTE_RW  0x02ULL
#define PTE_PS  0x80ULL

uint64_t paging_build_boot_tables(void *mem)
{
    uint64_t *pml4    = (uint64_t *)mem;
    uint64_t *pdpt_lo = pml4 + 512;
    uint64_t *pdpt_hi = pml4 + 1024;
    uint64_t *pd      = pml4 + 1536;                 /* 4 Seiten = 2048 Eintraege */
    uint64_t  base    = (uint64_t)(uintptr_t)mem;

    memset(mem, 0, PAGING_TABLE_BYTES);

    pml4[0]   = (base + 0x1000) | PTE_P | PTE_RW;
    pml4[511] = (base + 0x2000) | PTE_P | PTE_RW;

    for (int g = 0; g < 4; g++)
        pdpt_lo[g] = (base + 0x3000 + (uint64_t)g * 0x1000) | PTE_P | PTE_RW;

    pdpt_hi[510] = (base + 0x3000) | PTE_P | PTE_RW;   /* 0xFFFFFFFF80000000 */

    for (uint64_t i = 0; i < 2048; i++)
        pd[i] = (i << 21) | PTE_P | PTE_RW | PTE_PS;

    return base;
}
