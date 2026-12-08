#include "elf64.h"
#include "memmap.h"
#include "mem.h"
#include "sim.h"

/* Der Loader schreibt an PHYSISCHE Adressen. Im Loader gilt Identity-Mapping,
 * im Host-Test wird das Makro auf einen simulierten Speicher umgebogen. */
#ifndef ELF64_PHYS_PTR
#define ELF64_PHYS_PTR(p) ((void *)(uintptr_t)(p))
#endif

static const struct elf64_phdr *phdr_at(const struct elf64_params *p,
                                        const struct elf64_ehdr *eh, unsigned i)
{
    return (const struct elf64_phdr *)((const uint8_t *)p->file + eh->e_phoff
                                       + (uint64_t)i * eh->e_phentsize);
}

static int overlaps(uint64_t a, uint64_t alen, uint64_t b, uint64_t blen)
{
    if (!alen || !blen) return 0;
    return a < b + blen && b < a + alen;
}

enum elf64_status elf64_check(const struct elf64_params *p, struct elf64_info *out)
{
    if (p->file_size < sizeof(struct elf64_ehdr)) return ELF_ERR_TOO_SMALL;
    const struct elf64_ehdr *eh = p->file;

    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' ||
        eh->e_ident[2] != 'L'  || eh->e_ident[3] != 'F')       return ELF_ERR_MAGIC;
    if (eh->e_ident[4] != ELFCLASS64 || eh->e_ident[5] != ELFDATA2LSB ||
        eh->e_ident[6] != 1 || eh->e_version != 1)             return ELF_ERR_FORMAT;
    if (eh->e_type != ET_EXEC)                                 return ELF_ERR_TYPE;
    if (eh->e_machine != EM_X86_64)                            return ELF_ERR_MACHINE;

    if (eh->e_phentsize != sizeof(struct elf64_phdr) || eh->e_phnum == 0 ||
        eh->e_phnum > 64 || eh->e_phoff > p->file_size ||
        (uint64_t)eh->e_phnum * eh->e_phentsize > p->file_size - eh->e_phoff)
        return ELF_ERR_PHDR;

    /* ---- Pass 1: alles validieren, Spanne bestimmen ---- */
    uint64_t lo = UINT64_MAX, hi = 0;
    int entry_ok = 0, nload = 0;

    for (unsigned i = 0; i < eh->e_phnum; i++) {
        const struct elf64_phdr *ph = phdr_at(p, eh, i);
        if (ph->p_type != PT_LOAD || ph->p_memsz == 0) continue;
        nload++;

        if (ph->p_filesz > ph->p_memsz)                        return ELF_ERR_SEG_SIZE;
        if (ph->p_filesz > p->file_size ||
            ph->p_offset > p->file_size - ph->p_filesz)        return ELF_ERR_SEG_FILE;

        uint64_t end = ph->p_paddr + ph->p_memsz;
        if (end < ph->p_paddr || ph->p_paddr < p->min_phys ||
            end > p->max_phys)                                 return ELF_ERR_SEG_PHYS;
        if (ph->p_vaddr != ph->p_paddr + p->virt_offset)       return ELF_ERR_SEG_VIRT;
        if (overlaps(ph->p_paddr, ph->p_memsz, p->avoid_base, p->avoid_len))
                                                               return ELF_ERR_SEG_AVOID;
        if (p->map && !memmap_range_is_free(p->map, p->map_count,
                                            ph->p_paddr, ph->p_memsz))
                                                               return ELF_ERR_SEG_MEM;

        if (ph->p_paddr < lo) lo = ph->p_paddr;
        if (end > hi)         hi = end;
        if (eh->e_entry >= ph->p_vaddr && eh->e_entry < ph->p_vaddr + ph->p_memsz)
            entry_ok = 1;
    }
    if (!nload)    return ELF_ERR_NO_LOAD;
    if (!entry_ok) return ELF_ERR_ENTRY;

    out->entry = eh->e_entry;
    out->phys_lo = lo;
    out->phys_hi = hi;
    return ELF_OK;
}

void elf64_copy(const struct elf64_params *p)
{
    const struct elf64_ehdr *eh = p->file;

    /* kopieren + .bss nullen */
    for (unsigned i = 0; i < eh->e_phnum; i++) {
        const struct elf64_phdr *ph = phdr_at(p, eh, i);
        if (ph->p_type != PT_LOAD || ph->p_memsz == 0) continue;
        uint8_t *dst = ELF64_PHYS_PTR(ph->p_paddr);
        memcpy(dst, (const uint8_t *)p->file + ph->p_offset, ph->p_filesz);
        memset(dst + ph->p_filesz, 0, ph->p_memsz - ph->p_filesz);
    }
}

enum elf64_status elf64_load(const struct elf64_params *p, struct elf64_info *out)
{
    enum elf64_status st = elf64_check(p, out);
    if (st == ELF_OK) elf64_copy(p);
    return st;
}

const char *elf64_strerror(enum elf64_status s)
{
    switch (s) {
    case ELF_OK:             return "ok";
    case ELF_ERR_TOO_SMALL:  return "ELF: Datei zu klein";
    case ELF_ERR_MAGIC:      return "ELF: falsche Magic";
    case ELF_ERR_FORMAT:     return "ELF: nicht ELF64/LSB/v1";
    case ELF_ERR_TYPE:       return "ELF: kein ET_EXEC";
    case ELF_ERR_MACHINE:    return "ELF: nicht x86-64";
    case ELF_ERR_PHDR:       return "ELF: Program Headers ungueltig";
    case ELF_ERR_NO_LOAD:    return "ELF: kein PT_LOAD";
    case ELF_ERR_SEG_FILE:   return "ELF: Segment ueber Dateiende";
    case ELF_ERR_SEG_SIZE:   return "ELF: filesz > memsz";
    case ELF_ERR_SEG_PHYS:   return "ELF: p_paddr ausserhalb erlaubtem Bereich";
    case ELF_ERR_SEG_VIRT:   return "ELF: vaddr != paddr + KERNEL_VIRT_BASE";
    case ELF_ERR_SEG_MEM:    return "ELF: Ziel ist kein freier RAM (E820)";
    case ELF_ERR_SEG_AVOID:  return "ELF: Ziel ueberlappt Staging-Kopie";
    case ELF_ERR_ENTRY:      return "ELF: Entry liegt in keinem Segment";
    }
    return "ELF: unbekannter Fehler";
}
