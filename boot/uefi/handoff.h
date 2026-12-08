/*
 * handoff.h -- Uebergabe an den Kernel (UEFI-Weg)
 *
 * Schritt 6 (hier):  alles vorbereiten, unter 1 GiB:
 *     boot_info, Page Tables, Stack, und eine Seite mit GDT + Sprung-Stub.
 * Schritt 7 (spaeter): ExitBootServices() und Aufruf von ctx.stub(ctx.h).
 *
 * Warum ein kopierter Stub? Nach dem Laden von CR3 gelten NUR noch unsere
 * Tabellen (Identity 0..4 GiB). Das geladene BOOTX64.EFI kann ueberall im RAM
 * liegen, auch darueber -- dann waere der naechste Befehl nicht mehr gemappt.
 * Der Stub wird deshalb in eine Seite unter 1 GiB kopiert und dort ausgefuehrt.
 */
#ifndef HANDOFF_H
#define HANDOFF_H

#include "efi.h"
#include "bootinfo.h"
#include "elf64.h"

/* Parameterblock fuer den Stub (handoff.asm liest ihn ueber diese Offsets). */
struct handoff {
    uint64_t cr3;          /*  0  Final-Page-Tables */
    uint64_t gdtr;         /*  8  phys. Zeiger auf 10-Byte-GDTR */
    uint64_t entry;        /* 16  virtueller Einsprung des Kernels */
    uint64_t bootinfo;     /* 24  phys. Adresse von struct boot_info -> RDI */
    uint64_t stack_top;    /* 32  Stack fuer den Stub (16-Byte-ausgerichtet) */
};
_Static_assert(offsetof(struct handoff, cr3)       ==  0, "handoff.cr3");
_Static_assert(offsetof(struct handoff, gdtr)      ==  8, "handoff.gdtr");
_Static_assert(offsetof(struct handoff, entry)     == 16, "handoff.entry");
_Static_assert(offsetof(struct handoff, bootinfo)  == 24, "handoff.bootinfo");
_Static_assert(offsetof(struct handoff, stack_top) == 32, "handoff.stack_top");

/* Selektoren der Stub-GDT (muessen zu handoff.asm passen). */
#define HANDOFF_SEL_CODE  0x08
#define HANDOFF_SEL_DATA  0x10

/* Aufbau der Stub-Seite (4 KiB, Typ EfiLoaderCode) */
#define HANDOFF_STUB_MAX  0x200      /* Code: Offset 0 .. 0x1FF */
#define HANDOFF_GDT_OFF   0x200      /* 3 Deskriptoren = 24 Byte */
#define HANDOFF_GDTR_OFF  0x220      /* 10 Byte */
#define HANDOFF_STRUCT_OFF 0x240     /* struct handoff */

struct handoff_params {
    EFI_SYSTEM_TABLE        *st;
    struct elf64_info        kernel;     /* aus load_kernel() */
    const struct fb_info    *fb;         /* fb->addr == 0: kein Framebuffer */
    uint64_t                 rsdp;
};

struct handoff_ctx {
    struct boot_info *bi;                /* unter 1 GiB, bereits gefuellt (ohne mem_map) */
    uint64_t          cr3;
    struct handoff   *h;                 /* in der Stub-Seite */
    void (EFIAPI *stub)(struct handoff *);  /* Adresse des kopierten Stubs (MS-ABI: RCX = Argument) */
};

/* Reserviert und fuellt alles, fuehrt den Mapping-Selbsttest aus. Fatal bei Fehlern. */
void handoff_prepare(const struct handoff_params *p, struct handoff_ctx *ctx);

/*
 * Schritt 7: Memory Map holen, ExitBootServices(), in den Kernel springen.
 * Kehrt nie zurueck. Muss der LETZTE Aufruf des Loaders sein: nach dem Verlassen
 * der Boot Services duerfen keine UEFI-Dienste (auch keine Ausgabe!) mehr benutzt werden.
 */
__attribute__((noreturn))
void uefi_exit_and_jump(EFI_HANDLE image, EFI_SYSTEM_TABLE *st, struct handoff_ctx *ctx);

/* Hilfsfunktion: Seiten UNTER 1 GiB reservieren und nullen. */
uint64_t handoff_alloc_low(EFI_SYSTEM_TABLE *st, UINT32 mem_type, UINTN pages, const CHAR16 *what);

#endif
