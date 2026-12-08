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

int paging_translate(uint64_t cr3, uint64_t va, uint64_t *pa)
{
    const uint64_t ADDR = 0x000FFFFFFFFFF000ULL;

    int64_t top = (int64_t)va >> 47;                    /* Bits 63..47 muessen alle gleich sein */
    if (top != 0 && top != -1) return 0;

    const uint64_t *t = (const uint64_t *)(uintptr_t)(cr3 & ADDR);
    uint64_t e = t[(va >> 39) & 0x1FF];                 /* PML4 */
    if (!(e & PTE_P)) return 0;

    t = (const uint64_t *)(uintptr_t)(e & ADDR);
    e = t[(va >> 30) & 0x1FF];                          /* PDPT */
    if (!(e & PTE_P)) return 0;
    if (e & PTE_PS) { *pa = (e & 0x000FFFFFC0000000ULL) | (va & 0x3FFFFFFFULL); return 1; }

    t = (const uint64_t *)(uintptr_t)(e & ADDR);
    e = t[(va >> 21) & 0x1FF];                          /* PD */
    if (!(e & PTE_P)) return 0;
    if (e & PTE_PS) { *pa = (e & 0x000FFFFFFFE00000ULL) | (va & 0x1FFFFFULL); return 1; }

    t = (const uint64_t *)(uintptr_t)(e & ADDR);
    e = t[(va >> 12) & 0x1FF];                          /* PT */
    if (!(e & PTE_P)) return 0;
    *pa = (e & ADDR) | (va & 0xFFFULL);
    return 1;
}
