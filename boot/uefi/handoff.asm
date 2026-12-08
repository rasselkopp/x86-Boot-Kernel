; =============================================================================
; handoff.asm -- Sprung-Stub: letzter Code, den der Loader ausfuehrt
;
; handoff.c KOPIERT die Bytes zwischen handoff_start und handoff_end in eine
; Seite unter 1 GiB und ruft sie dort auf (Windows-x64-Konvention):
;
;     RCX = Zeiger auf struct handoff   (siehe handoff.h, Offsets muessen passen)
;
; Der Stub muss POSITIONSUNABHAENGIG sein, weil er an einer anderen Adresse
; laeuft, als der Linker ihn platziert hat: keine absoluten Adressen, keine
; Zugriffe auf Labels ausserhalb, nur RIP-relative Spruenge und Register.
;
; Zustand beim Einsprung (von der Firmware): Long Mode, Interrupts egal,
; Paging mit den Tabellen der Firmware.
; Zustand beim Sprung in den Kernel (der Kernel-Vertrag):
;   Long Mode, Paging mit unseren Tabellen, Interrupts AUS, eigene GDT,
;   RDI = phys. Zeiger auf struct boot_info, RSP = unser Stub-Stack.
; =============================================================================
[BITS 64]
default rel

%define SEL_CODE 0x08
%define SEL_DATA 0x10

struc handoff
    .cr3        resq 1
    .gdtr       resq 1
    .entry      resq 1
    .bootinfo   resq 1
    .stack_top  resq 1
endstruc

section .text

global handoff_start
global handoff_end

handoff_start:
    cli

    ; Alles aus der Struktur in Register holen, BEVOR CR3 gewechselt wird.
    mov  rax, [rcx + handoff.cr3]
    mov  rdx, [rcx + handoff.gdtr]
    mov  r8,  [rcx + handoff.entry]
    mov  r9,  [rcx + handoff.bootinfo]
    mov  rsp, [rcx + handoff.stack_top]

    ; CR4.PGE (Bit 7) ausschalten: das leert den GESAMTEN TLB inkl. "globaler" Seiten,
    ; die ein reiner CR3-Wechsel stehen laesst. Der Kernel schaltet PGE bei Bedarf selbst wieder an.
    mov  r10, cr4
    btr  r10, 7
    mov  cr4, r10

    mov  cr3, rax                   ; ab hier gelten nur noch UNSERE Tabellen
    lgdt [rdx]                      ; eigene GDT (Zeiger liegt unter 1 GiB -> gemappt)

    ; CS neu laden: Far Return mit 64-Bit-Operanden (REX.W + CB = retfq)
    push SEL_CODE
    lea  rax, [rel .reload]
    push rax
    db   0x48, 0xCB                 ; retfq

.reload:
    mov  ax, SEL_DATA
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax
    mov  ss, ax

    mov  rdi, r9                    ; 1. Argument (System V): boot_info
    jmp  r8                         ; Entry des Kernels (virtuell, Higher Half)
handoff_end:
