#ifndef INTERRUPTS_H
#define INTERRUPTS_H

#include <stdint.h>
#include <stddef.h>

/*
 * Stack-Layout beim Aufruf von interrupt_dispatch(). Von niedrigen zu hohen
 * Adressen: erst die von isr.asm gesicherten Register (zuletzt gepusht = r15),
 * dann Vektor und Fehlercode, dann was die CPU selbst gepusht hat.
 * Die Reihenfolge ist durch isr.asm festgelegt -> die Offsets unten sind ABI.
 */
struct interrupt_frame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;   /*   0 ..  56 */
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;      /*  64 .. 112 */
    uint64_t vector;                                 /* 120  von isr.asm gepusht      */
    uint64_t error_code;                             /* 128  CPU oder 0 (isr.asm)     */
    uint64_t rip, cs, rflags, rsp, ss;               /* 136 .. 168  von der CPU gepusht */
};
_Static_assert(sizeof(struct interrupt_frame) == 176, "interrupt_frame: 22 Qwords");
_Static_assert(offsetof(struct interrupt_frame, rax)        == 112, "frame.rax");
_Static_assert(offsetof(struct interrupt_frame, vector)     == 120, "frame.vector");
_Static_assert(offsetof(struct interrupt_frame, error_code) == 128, "frame.error_code");
_Static_assert(offsetof(struct interrupt_frame, rip)        == 136, "frame.rip");
_Static_assert(offsetof(struct interrupt_frame, ss)         == 168, "frame.ss");

typedef void (*interrupt_handler_t)(struct interrupt_frame *f);

/* Vektoren mit IST-Stack (siehe gdt.c) */
#define IST_DOUBLE_FAULT   1
#define IST_NMI            2
#define IST_MACHINE_CHECK  3

void gdt_init(void);
void idt_init(void);

/* Eigenen Handler fuer einen Vektor eintragen (z.B. spaeter fuer IRQs). */
void idt_register_handler(uint8_t vector, interrupt_handler_t handler);

/* Nur fuer Tests: Gate eines Vektors als "nicht vorhanden" markieren. */
void idt_disable_vector(uint8_t vector);

/* Von isr.asm aufgerufen. */
void interrupt_dispatch(struct interrupt_frame *f);

/* exceptions.c */
void exception_fatal(const struct interrupt_frame *f) __attribute__((noreturn));
const char *exception_name(uint64_t vector);
struct fb_info;
void exceptions_set_framebuffer(const struct fb_info *fb);

#endif
