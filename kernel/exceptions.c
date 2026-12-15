/*
 * exceptions.c -- Meldung bei einer nicht behandelten CPU-Exception ("Kernel Panic")
 *
 * Ausgabe: serial (QEMU: -serial stdio) mit Klartext, und, falls ein Framebuffer
 * bekannt ist, ein rotes Bild mit den wichtigsten Werten als Hex-Zahlen.
 */
#include <stdint.h>
#include "interrupts.h"
#include "serial.h"
#include "io.h"
#include "fbcon.h"

static const struct fb_info *g_fb;

void exceptions_set_framebuffer(const struct fb_info *fb) { g_fb = fb; }

static const char *const names[32] = {
    "#DE Divide Error",            "#DB Debug",                  "NMI",
    "#BP Breakpoint",              "#OF Overflow",               "#BR BOUND Range Exceeded",
    "#UD Invalid Opcode",          "#NM Device Not Available",   "#DF Double Fault",
    "Coprocessor Segment Overrun", "#TS Invalid TSS",            "#NP Segment Not Present",
    "#SS Stack-Segment Fault",     "#GP General Protection",     "#PF Page Fault",
    "(reserviert 15)",             "#MF x87 Floating-Point",     "#AC Alignment Check",
    "#MC Machine Check",           "#XM SIMD Floating-Point",    "#VE Virtualization",
    "#CP Control Protection",      "(reserviert 22)",            "(reserviert 23)",
    "(reserviert 24)",             "(reserviert 25)",            "(reserviert 26)",
    "(reserviert 27)",             "#HV Hypervisor Injection",   "#VC VMM Communication",
    "#SX Security",                "(reserviert 31)",
};

const char *exception_name(uint64_t vector)
{
    return vector < 32 ? names[vector] : "unbekannter Vektor";
}

static void reg(const char *name, uint64_t v)
{
    serial_puts("  "); serial_puts(name); serial_puts(" = "); serial_puthex(v); serial_putc('\n');
}

/* Page-Fault-Fehlercode (SDM Vol. 3A, Kap. 4.7) */
static void decode_page_fault(uint64_t e, uint64_t cr2)
{
    serial_puts("  Zugriff auf "); serial_puthex(cr2); serial_puts(": ");
    serial_puts(e & 16 ? "Befehlsholen" : (e & 2) ? "Schreiben" : "Lesen");
    serial_puts(e & 4 ? " aus Ring 3" : " aus Ring 0");
    serial_puts(e & 1 ? ", Seite vorhanden (Rechteverletzung)" : ", Seite NICHT vorhanden");
    if (e & 8) serial_puts(", reservierte Bits in der Tabelle gesetzt");
    serial_putc('\n');
}

/* Fehlercode von #TS/#NP/#SS/#GP: Selektor (SDM Vol. 3A, Kap. 6.13) */
static void decode_selector_error(uint64_t e)
{
    if (e == 0) { serial_puts("  Fehlercode 0: kein Selektor beteiligt\n"); return; }
    serial_puts("  Selektor-Index "); serial_putdec((e >> 3) & 0x1FFF);
    serial_puts(e & 2 ? " in der IDT" : (e & 4) ? " in der LDT" : " in der GDT");
    if (e & 1) serial_puts(" (extern ausgeloest)");
    serial_putc('\n');
}

__attribute__((noreturn)) static void halt_forever(void)
{
    for (;;) __asm__ volatile("cli; hlt");
}

void exception_fatal(const struct interrupt_frame *f)
{
    static volatile int in_fatal;
    __asm__ volatile("cli");
    if (in_fatal) halt_forever();            /* Folgefehler beim Ausgeben: nicht in einer Schleife enden */
    in_fatal = 1;

    uint64_t cr2 = read_cr2(), cr3 = read_cr3();

    serial_puts("\n*** KERNEL-PANIC: Exception "); serial_putdec(f->vector);
    serial_puts(" - "); serial_puts(exception_name(f->vector)); serial_putc('\n');

    reg("Fehlercode", f->error_code);
    reg("RIP       ", f->rip);   reg("CS        ", f->cs);
    reg("RFLAGS    ", f->rflags);
    reg("RSP       ", f->rsp);   reg("SS        ", f->ss);
    reg("CR2       ", cr2);      reg("CR3       ", cr3);

    if (f->vector == 14) decode_page_fault(f->error_code, cr2);
    if (f->vector == 10 || f->vector == 11 || f->vector == 12 || f->vector == 13)
        decode_selector_error(f->error_code);

    reg("RAX", f->rax); reg("RBX", f->rbx); reg("RCX", f->rcx); reg("RDX", f->rdx);
    reg("RSI", f->rsi); reg("RDI", f->rdi); reg("RBP", f->rbp);
    reg("R8 ", f->r8);  reg("R9 ", f->r9);  reg("R10", f->r10); reg("R11", f->r11);
    reg("R12", f->r12); reg("R13", f->r13); reg("R14", f->r14); reg("R15", f->r15);

    if (g_fb) fbcon_panic_screen(g_fb, f->vector, f->error_code, f->rip, cr2, f->rsp);

    halt_forever();
}
