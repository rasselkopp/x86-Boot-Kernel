/*
 * gdt_desc.h -- Aufbau von GDT-Eintraegen und TSS (reine Datenstrukturen,
 * ohne Hardwarezugriff -> auf dem Host testbar).
 *
 * Intel SDM Vol. 3A, Kap. 3.4.5 (Segmentdeskriptoren), 7.2.3 (TSS in 64 Bit),
 * 3.5 (System-Deskriptoren: 64-Bit-TSS hat 16 Byte!).
 */
#ifndef GDT_DESC_H
#define GDT_DESC_H

#include <stdint.h>

/* Selektoren (Index * 8). Reihenfolge so, dass syscall/sysret spaeter passt:
 * kernel code, kernel data, [user data, user code folgen vor dem TSS]. */
#define SEL_KERNEL_CODE  0x08
#define SEL_KERNEL_DATA  0x10
#define SEL_TSS          0x18        /* belegt zwei GDT-Slots (3 und 4) */

/* Flache 64-Bit-Segmente: Basis/Limit zaehlen im Long Mode nicht, nur Typ/DPL/L-Bit. */
#define GDT_KERNEL_CODE64  0x00AF9A000000FFFFULL   /* P=1 DPL=0 Code, L=1 (64 Bit), G=1 */
#define GDT_KERNEL_DATA    0x00CF92000000FFFFULL   /* P=1 DPL=0 Daten, schreibbar        */

struct __attribute__((packed)) dt_ptr {            /* Operand fuer lgdt / lidt */
    uint16_t limit;                                /* Groesse der Tabelle - 1 */
    uint64_t base;
};

struct __attribute__((packed)) tss64 {             /* 104 Byte */
    uint32_t reserved0;
    uint64_t rsp[3];                               /* RSP0..2: Stack bei Wechsel in Ring 0..2 */
    uint64_t reserved1;
    uint64_t ist[7];                               /* IST1..IST7: eigene Stacks fuer ausgewaehlte Vektoren */
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iopb_offset;                          /* >= sizeof(tss64) heisst: keine I/O-Bitmap */
};
_Static_assert(sizeof(struct tss64) == 104, "TSS64 muss 104 Byte gross sein");

/* 64-Bit-TSS-Deskriptor (16 Byte) -> out[0] = untere, out[1] = obere Haelfte. */
static inline void gdt_make_tss_desc(uint64_t base, uint32_t limit, uint64_t out[2])
{
    out[0] = (uint64_t)(limit & 0xFFFF)
           | (base & 0xFFFFFFULL) << 16
           | 0x89ULL << 40                          /* P=1, DPL=0, Typ 9 = 64-Bit-TSS (available) */
           | (uint64_t)((limit >> 16) & 0xF) << 48
           | ((base >> 24) & 0xFFULL) << 56;
    out[1] = base >> 32;                            /* Basis Bits 63..32, Rest reserviert = 0 */
}

#endif
