/*
 * idt_gate.h -- Aufbau eines 64-Bit-IDT-Gates (16 Byte). Intel SDM Vol. 3A, Kap. 6.14.1.
 */
#ifndef IDT_GATE_H
#define IDT_GATE_H

#include <stdint.h>

#define IDT_GATE_INTERRUPT  0x8E     /* P=1, DPL=0, Typ 0xE: Interrupt Gate (IF wird geloescht) */
#define IDT_GATE_TRAP       0x8F     /* P=1, DPL=0, Typ 0xF: Trap Gate      (IF bleibt)        */

struct __attribute__((packed)) idt_entry {
    uint16_t offset_low;             /* Handler-Adresse Bits 15..0   */
    uint16_t selector;               /* Code-Segment                  */
    uint8_t  ist;                    /* Bits 2..0: IST-Nummer (0 = keine), Rest 0 */
    uint8_t  type_attr;              /* P | DPL | Typ                 */
    uint16_t offset_mid;             /* Bits 31..16                   */
    uint32_t offset_high;            /* Bits 63..32                   */
    uint32_t reserved;
};
_Static_assert(sizeof(struct idt_entry) == 16, "IDT-Gate muss 16 Byte gross sein");

static inline void idt_make_gate(struct idt_entry *e, uint64_t handler, uint16_t selector,
                                 uint8_t ist, uint8_t type_attr)
{
    e->offset_low  = (uint16_t)(handler & 0xFFFF);
    e->selector    = selector;
    e->ist         = ist & 7;
    e->type_attr   = type_attr;
    e->offset_mid  = (uint16_t)((handler >> 16) & 0xFFFF);
    e->offset_high = (uint32_t)(handler >> 32);
    e->reserved    = 0;
}

static inline uint64_t idt_gate_handler(const struct idt_entry *e)
{
    return (uint64_t)e->offset_low | (uint64_t)e->offset_mid << 16 | (uint64_t)e->offset_high << 32;
}

#endif
