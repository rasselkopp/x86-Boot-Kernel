; =============================================================================
; isr.asm -- Einsprungstubs fuer die 32 CPU-Exceptions
;
; Was die CPU beim Interrupt auf den Stack legt (von oben nach unten):
;     SS, RSP, RFLAGS, CS, RIP, [Fehlercode - nur bei manchen Vektoren]
; Damit der Handler immer dasselbe Layout sieht, bringt jeder Stub den Frame in
; EINE Form:
;     Vektoren MIT Fehlercode (8, 10-14, 17, 21, 29, 30):  push <Vektor>
;     alle anderen:                                         push 0 (Platzhalter), push <Vektor>
; isr_common sichert danach alle 15 Allzweckregister. Ergebnis = struct interrupt_frame
; (interrupts.h): 15 Register + Vektor + Fehlercode + 5 Qwords der CPU = 176 Byte.
;
; Stack-Ausrichtung: Die CPU richtet RSP vor dem Pushen auf 16 Byte aus. Insgesamt
; kommen 56 + 120 = 176 Byte dazu (durch 16 teilbar) -> RSP ist beim CALL ausgerichtet,
; wie die System-V-ABI es verlangt.
; =============================================================================
bits 64
default rel

extern interrupt_dispatch
global isr_stub_table

section .text

%macro ISR_NOERR 1
isr_stub_%+%1:
    push qword 0                    ; Platzhalter fuer den Fehlercode
    push qword %1                   ; Vektor
    jmp  isr_common
%endmacro

%macro ISR_ERR 1
isr_stub_%+%1:
    push qword %1                   ; Fehlercode hat die CPU schon gepusht
    jmp  isr_common
%endmacro

ISR_NOERR 0                           ; #DE
ISR_NOERR 1                           ; #DB
ISR_NOERR 2                           ; NMI
ISR_NOERR 3                           ; #BP
ISR_NOERR 4                           ; #OF
ISR_NOERR 5                           ; #BR
ISR_NOERR 6                           ; #UD
ISR_NOERR 7                           ; #NM
ISR_ERR   8                           ; #DF
ISR_NOERR 9                           ; (Coproc.)
ISR_ERR   10                          ; #TS
ISR_ERR   11                          ; #NP
ISR_ERR   12                          ; #SS
ISR_ERR   13                          ; #GP
ISR_ERR   14                          ; #PF
ISR_NOERR 15                          ; -
ISR_NOERR 16                          ; #MF
ISR_ERR   17                          ; #AC
ISR_NOERR 18                          ; #MC
ISR_NOERR 19                          ; #XM
ISR_NOERR 20                          ; #VE
ISR_ERR   21                          ; #CP
ISR_NOERR 22                          ; reserviert
ISR_NOERR 23                          ; reserviert
ISR_NOERR 24                          ; reserviert
ISR_NOERR 25                          ; reserviert
ISR_NOERR 26                          ; reserviert
ISR_NOERR 27                          ; reserviert
ISR_NOERR 28                          ; #HV
ISR_ERR   29                          ; #VC
ISR_ERR   30                          ; #SX
ISR_NOERR 31                          ; reserviert

isr_common:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    cld                             ; System-V-ABI: Richtungsflag muss geloescht sein
    mov  rdi, rsp                   ; 1. Argument: struct interrupt_frame *
    call interrupt_dispatch

    pop  r15
    pop  r14
    pop  r13
    pop  r12
    pop  r11
    pop  r10
    pop  r9
    pop  r8
    pop  rbp
    pop  rdi
    pop  rsi
    pop  rdx
    pop  rcx
    pop  rbx
    pop  rax
    add  rsp, 16                    ; Vektor + Fehlercode entfernen
    iretq

section .rodata
align 8
isr_stub_table:
    dq isr_stub_0
    dq isr_stub_1
    dq isr_stub_2
    dq isr_stub_3
    dq isr_stub_4
    dq isr_stub_5
    dq isr_stub_6
    dq isr_stub_7
    dq isr_stub_8
    dq isr_stub_9
    dq isr_stub_10
    dq isr_stub_11
    dq isr_stub_12
    dq isr_stub_13
    dq isr_stub_14
    dq isr_stub_15
    dq isr_stub_16
    dq isr_stub_17
    dq isr_stub_18
    dq isr_stub_19
    dq isr_stub_20
    dq isr_stub_21
    dq isr_stub_22
    dq isr_stub_23
    dq isr_stub_24
    dq isr_stub_25
    dq isr_stub_26
    dq isr_stub_27
    dq isr_stub_28
    dq isr_stub_29
    dq isr_stub_30
    dq isr_stub_31

section .note.GNU-stack noalloc noexec nowrite progbits
