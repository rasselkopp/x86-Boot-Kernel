/*
 * elf64.h -- minimaler ELF64-Lader (nur Program Headers, keine Sektionen!)
 *
 * Ein Loader braucht vom ELF-Format nur:
 *   - den ELF-Header      (Magic, Maschine, Entry, Lage der Program Headers)
 *   - die Program Headers (PT_LOAD: was liegt wo in der Datei, wohin damit)
 * Section Headers (.text/.data/...) sind fuer Linker/Debugger, nicht fuer uns.
 */
#ifndef BOOT_ELF64_H
#define BOOT_ELF64_H

#include <stdint.h>
#include "bootinfo.h"

#define ELFCLASS64   2
#define ELFDATA2LSB  1
#define ET_EXEC      2
#define EM_X86_64    62
#define PT_LOAD      1

struct elf64_ehdr {
    uint8_t  e_ident[16];
    uint16_t e_type, e_machine;
    uint32_t e_version;
    uint64_t e_entry, e_phoff, e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
};

struct elf64_phdr {
    uint32_t p_type, p_flags;
    uint64_t p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align;
};

_Static_assert(sizeof(struct elf64_ehdr) == 64, "ELF64 ehdr");
_Static_assert(sizeof(struct elf64_phdr) == 56, "ELF64 phdr");

enum elf64_status {
    ELF_OK = 0,
    ELF_ERR_TOO_SMALL,    /* Datei kleiner als ELF-Header            */
    ELF_ERR_MAGIC,        /* kein "\x7f""ELF"                         */
    ELF_ERR_FORMAT,       /* nicht ELF64 / little endian / Version    */
    ELF_ERR_TYPE,         /* kein ET_EXEC                             */
    ELF_ERR_MACHINE,      /* nicht x86-64                             */
    ELF_ERR_PHDR,         /* Program-Header-Tabelle kaputt            */
    ELF_ERR_NO_LOAD,      /* kein PT_LOAD-Segment                     */
    ELF_ERR_SEG_FILE,     /* Segment ragt ueber Dateiende             */
    ELF_ERR_SEG_SIZE,     /* filesz > memsz                           */
    ELF_ERR_SEG_PHYS,     /* p_paddr ausserhalb [min_phys, max_phys)  */
    ELF_ERR_SEG_VIRT,     /* p_vaddr != p_paddr + virt_offset         */
    ELF_ERR_SEG_MEM,      /* Ziel nicht (vollstaendig) freier RAM     */
    ELF_ERR_SEG_AVOID,    /* Ziel ueberlappt geschuetzten Bereich     */
    ELF_ERR_ENTRY,        /* Entry liegt in keinem PT_LOAD            */
};

struct elf64_params {
    const void *file;               /* ELF-Datei im Speicher (Staging)       */
    uint64_t    file_size;
    uint64_t    min_phys;           /* Kernel darf erst ab hier landen       */
    uint64_t    max_phys;           /* ... und muss unter dieser Grenze enden*/
    uint64_t    virt_offset;        /* erwartet: vaddr == paddr + virt_offset*/
    uint64_t    avoid_base;         /* Bereich, den Ziele nicht beruehren    */
    uint64_t    avoid_len;          /* (z.B. die Staging-Kopie selbst)       */
    const struct mem_entry *map;    /* optional (NULL = nicht pruefen)       */
    uint32_t    map_count;
};

struct elf64_info {
    uint64_t entry;                 /* virtueller Einsprung                  */
    uint64_t phys_lo, phys_hi;      /* belegter phys. Bereich [lo, hi)       */
};

/* Schritt 1: ELF und alle PT_LOAD-Segmente pruefen, Zielbereich bestimmen.
 * Schreibt NICHTS. Der UEFI-Loader reserviert danach [phys_lo, phys_hi)
 * per AllocatePages(AllocateAddress). */
enum elf64_status elf64_check(const struct elf64_params *p, struct elf64_info *out);

/* Schritt 2: Segmente an p_paddr kopieren, .bss nullen.
 * Nur nach erfolgreichem elf64_check() mit denselben Parametern aufrufen. */
void elf64_copy(const struct elf64_params *p);

/* Prueft ALLES zuerst check + copy, schreibt erst danach (kein halb geladener Kernel). */
enum elf64_status elf64_load(const struct elf64_params *p, struct elf64_info *out);
const char *elf64_strerror(enum elf64_status s);

#endif
