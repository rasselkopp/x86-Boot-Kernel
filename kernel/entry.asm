; =============================================================================
; entry.asm -- Kernel-Einsprung (Long Mode, Higher Half)
;
; Vertrag mit den Bootloadern (BIOS und UEFI):
;   - 64-Bit-Modus, Paging an, Interrupts AUS
;   - RDI = PHYSISCHER Zeiger auf struct boot_info  (System-V-ABI, 1. Argument)
;   - Loader-GDT/Page-Tables/Stack sind nur geliehen: eigenen Stack sofort
;     setzen, eigene GDT/IDT/Page-Tables installieren, bevor Speicher
;     unter 1 MiB wiederverwendet wird.
; =============================================================================
bits 64
default rel

extern kernel_main
global _start

section .text.entry progbits alloc exec nowrite align=16
_start:
    cli
    cld
    lea  rsp, [boot_stack_top]      ; eigener Stack (RDI bleibt unberuehrt!)
    xor  ebp, ebp                   ; Ende der Frame-Kette fuer Backtraces
    call kernel_main
.halt:
    cli
    hlt
    jmp  .halt

section .bss nobits alloc noexec write align=16
boot_stack:      resb 16384
boot_stack_top:

section .note.GNU-stack noalloc noexec nowrite progbits
