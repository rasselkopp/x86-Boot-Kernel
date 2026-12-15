/*
 * gdt.c -- GDT + TSS des Kernels
 *
 * Der Loader hat eine eigene (geliehene) GDT hinterlassen; hier ersetzen wir sie.
 * Das TSS braucht der Long Mode fuer zwei Dinge:
 *   - IST-Stacks: bestimmte Exceptions laufen auf einem EIGENEN Stack, damit sie
 *     auch dann noch behandelt werden koennen, wenn der normale Stack kaputt ist
 *     (typisch: Double Fault nach Stack-Ueberlauf).
 *   - RSP0: Stack beim Wechsel von Ring 3 nach Ring 0 (spaeter, fuer User-Mode).
 */
#include <stdint.h>
#include "interrupts.h"
#include "gdt_desc.h"

#define IST_STACK_SIZE 16384

static uint8_t ist_stack_df [IST_STACK_SIZE] __attribute__((aligned(16)));
static uint8_t ist_stack_nmi[IST_STACK_SIZE] __attribute__((aligned(16)));
static uint8_t ist_stack_mc [IST_STACK_SIZE] __attribute__((aligned(16)));

static uint64_t       gdt[5] __attribute__((aligned(16)));   /* Null, Code, Daten, TSS (2 Slots) */
static struct tss64   tss    __attribute__((aligned(16)));

/* cpu.asm */
extern void gdt_load(const struct dt_ptr *p);
extern void tss_load(uint16_t selector);

static uint64_t stack_top(uint8_t *stack, uint64_t size)
{
    return (uint64_t)(uintptr_t)stack + size;               /* Stacks wachsen nach unten */
}

void gdt_init(void)
{
    gdt[0] = 0;
    gdt[1] = GDT_KERNEL_CODE64;
    gdt[2] = GDT_KERNEL_DATA;
    gdt_make_tss_desc((uint64_t)(uintptr_t)&tss, sizeof tss - 1, &gdt[3]);

    tss.ist[IST_DOUBLE_FAULT  - 1] = stack_top(ist_stack_df,  IST_STACK_SIZE);
    tss.ist[IST_NMI           - 1] = stack_top(ist_stack_nmi, IST_STACK_SIZE);
    tss.ist[IST_MACHINE_CHECK - 1] = stack_top(ist_stack_mc,  IST_STACK_SIZE);
    tss.iopb_offset = sizeof tss;                            /* keine I/O-Permission-Bitmap */

    struct dt_ptr p = { sizeof gdt - 1, (uint64_t)(uintptr_t)gdt };
    gdt_load(&p);          /* lgdt + CS und Datensegmente neu laden */
    tss_load(SEL_TSS);     /* ltr */
}
