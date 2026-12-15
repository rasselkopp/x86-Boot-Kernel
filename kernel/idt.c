/*
 * idt.c -- Interrupt Descriptor Table
 *
 * Vorerst sind nur die 32 CPU-Exceptions (Vektor 0..31) eingetragen. Alle anderen
 * Gates bleiben 0 = "nicht vorhanden" (kommt so ein Interrupt, loest die CPU #NP aus).
 */
#include <stdint.h>
#include "interrupts.h"
#include "gdt_desc.h"
#include "idt_gate.h"

/* isr.asm: Adressen der 32 Einsprungstubs */
extern const uint64_t isr_stub_table[32];
/* cpu.asm */
extern void idt_load(const struct dt_ptr *p);

static struct idt_entry     idt[256] __attribute__((aligned(16)));
static interrupt_handler_t  handlers[256];

void idt_init(void)
{
    for (unsigned v = 0; v < 32; v++) {
        uint8_t ist = 0;
        if      (v == 8)  ist = IST_DOUBLE_FAULT;
        else if (v == 2)  ist = IST_NMI;
        else if (v == 18) ist = IST_MACHINE_CHECK;
        idt_make_gate(&idt[v], isr_stub_table[v], SEL_KERNEL_CODE, ist, IDT_GATE_INTERRUPT);
    }

    struct dt_ptr p = { sizeof idt - 1, (uint64_t)(uintptr_t)idt };
    idt_load(&p);
}

void idt_register_handler(uint8_t vector, interrupt_handler_t handler)
{
    handlers[vector] = handler;
}

void idt_disable_vector(uint8_t vector)
{
    idt[vector].type_attr &= 0x7F;                      /* P-Bit loeschen */
}

/* Wird von isr_common (isr.asm) mit RDI = Zeiger auf den gesicherten Frame aufgerufen. */
void interrupt_dispatch(struct interrupt_frame *f)
{
    if (f->vector < 256 && handlers[f->vector]) {
        handlers[f->vector](f);
        return;
    }
    if (f->vector < 32)
        exception_fatal(f);                             /* kein Handler -> Kernel-Panic */
    /* andere Vektoren: ignorieren (spaeter: Spurious Interrupts) */
}
