; =============================================================================
; cpu.asm -- kleine Privilegierte-Befehle-Wrapper (System-V-ABI: 1. Argument in RDI)
; =============================================================================
bits 64
default rel

global gdt_load
global idt_load
global tss_load

section .text

; void gdt_load(const struct dt_ptr *p)
; Laedt die GDT und aktualisiert danach ALLE Segmentregister: lgdt allein aendert
; nur die Tabelle, CS und die Datensegmente behalten die alten, "gecachten" Werte.
gdt_load:
    lgdt [rdi]

    push 0x08                       ; SEL_KERNEL_CODE
    lea  rax, [rel .reload]
    push rax
    db   0x48, 0xCB                 ; retfq: springt nach .reload und laedt dabei CS

.reload:
    mov  ax, 0x10                   ; SEL_KERNEL_DATA
    mov  ds, ax
    mov  es, ax
    mov  ss, ax
    xor  eax, eax                   ; FS/GS: Null-Selektor (spaeter: Per-CPU-Daten ueber MSRs)
    mov  fs, ax
    mov  gs, ax
    ret

; void idt_load(const struct dt_ptr *p)
idt_load:
    lidt [rdi]
    ret

; void tss_load(uint16_t selector)
tss_load:
    mov  ax, di
    ltr  ax
    ret

section .note.GNU-stack noalloc noexec nowrite progbits
