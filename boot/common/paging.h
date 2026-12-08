#ifndef BOOT_PAGING_H
#define BOOT_PAGING_H
#include <stdint.h>

#define PAGING_TABLE_PAGES  7
#define PAGING_TABLE_BYTES  (PAGING_TABLE_PAGES * 4096)

/*
 * Baut die Page Tables, die BEIDE Loader an den Kernel uebergeben:
 *
 *   - Identity-Map  0 .. 4 GiB          (PML4[0]   -> 4 x PD, 2-MiB-Seiten)
 *   - Higher-Half   0xFFFFFFFF80000000  (PML4[511] -> PDPT[510] -> PD0)
 *                   bildet phys 0 .. 1 GiB ab
 *
 * 'mem' muss 4-KiB-ausgerichtet sein, PAGING_TABLE_BYTES gross, und im
 * Loader identitaetsgemappt (virtuell == physisch). Rueckgabe: CR3-Wert.
 * Kein NX-Bit (EFER.NXE ist beim Handoff aus), alle Seiten write-back:
 * MMIO/Framebuffer ummappen (PAT/UC/WC) ist Aufgabe des Kernels.
 */
uint64_t paging_build_boot_tables(void *mem);

/*
 * Software-MMU: uebersetzt eine virtuelle Adresse ueber die Tabellen ab 'cr3'
 * (4 Ebenen; kennt 1-GiB-, 2-MiB- und 4-KiB-Seiten, prueft kanonische Adressen).
 * Rueckgabe 1 = gemappt (*pa gesetzt), 0 = nicht gemappt.
 * Die Tabellen muessen zum Aufrufzeitpunkt erreichbar sein (im Loader: Identity).
 * Nutzen: Selbsttest vor dem Sprung in den Kernel.
 */
int paging_translate(uint64_t cr3, uint64_t va, uint64_t *pa);
#endif
