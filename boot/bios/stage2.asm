; =============================================================================
; stage2.asm -- BIOS Stage 2   (org 0x7E00, flaches Binary)
;
; Ablauf (Real Mode, 16 Bit):
;   1. CPU pruefen (CPUID, Long Mode)
;   2. A20 aktivieren
;   3. E820-Memory-Map holen und nach struct mem_entry normalisieren
;   4. FAT32 auf der ersten FAT-Partition lesen, KERNEL.ELF suchen
;   5. KERNEL.ELF cluster-weise ueber den Bounce-Buffer (0x10000) per
;      Unreal Mode nach STAGING_ADDR (4 MiB) kopieren
; geplant:
;   6. Protected Mode (flache GDT) -> Boot-Page-Tables -> Long Mode
;   7. C-Teil (stage2_main, bei STAGE2C_ADDR) uebernimmt: ELF laden, Final-
;      Page-Tables, boot_info, Sprung in den Higher-Half-Kernel.
;
; Das Image besteht aus: [dieser asm-Teil] [Padding bis STAGE2C_ADDR]
;                        [stage2c.bin] [Padding auf STAGE2_SECTORS * 512]
; =============================================================================
%include "bootlayout.inc"

[bits 16]
[org STAGE2_ADDR]

; =============================================================================
; Einstieg
; =============================================================================
entry:
    jmp  short start
    db   'BS2!'                     ; Magic fuer Stage 1 (Offset 2)

start:
    cli
    xor  ax, ax
    mov  ds, ax
    mov  es, ax
    mov  ss, ax
    mov  sp, BOOT_STACK_TOP
    sti
    cld
    mov  [boot_drive], dl

    mov  si, msg_banner
    call puts

    call check_cpu
    jc   .no_lm

    mov si, msg_cpuid
    call puts

    call a20_enable
    jc   .no_a20
    mov  si, msg_a20
    call puts

    call e820_collect
    jc   .no_e820
    mov  si, msg_e820
    call puts 

    jmp schleife

.no_lm:     mov  si, msg_no_lm
            jmp  fatal
.no_a20:    mov  si, msg_no_a20
            jmp  fatal
.no_e820    mov si, msg_no_e820
            jmp fatal

schleife:
	nop
	nop
	jmp schleife

fatal:                              ; SI = Meldung
    call puts
.hang:
    cli
    hlt
    jmp  .hang

; SI = nullterminierter String (INT 10h Teletype)
puts:
    push ax
    push bx
.next:
    lodsb
    test al, al
    jz   .done
    mov  ah, 0x0E
    mov  bx, 0x0007
    int  0x10
    jmp  .next
.done:
    pop  bx
    pop  ax
    ret

; =============================================================================
; CPU-Check: CPUID vorhanden? Long Mode (CPUID 0x80000001, EDX bit 29)?
; Rueckgabe: CF=1 Fehler
; =============================================================================
check_cpu:
    pushfd
    pop  eax
    mov  ecx, eax
    xor  eax, 1 << 21               ; EFLAGS.ID umschalten
    push eax
    popfd
    pushfd
    pop  eax
    push ecx
    popfd                           ; Original wiederherstellen
    xor  eax, ecx
    jz   .fail                      ; ID liess sich nicht aendern -> kein CPUID

    mov  eax, 0x80000000
    cpuid
    cmp  eax, 0x80000001
    jb   .fail
    mov  eax, 0x80000001
    cpuid
    test edx, 1 << 29               ; LM
    jz   .fail
    clc				    ; clear carry
    ret
.fail:
    stc				    ; set carry
    ret

; =============================================================================
; A20
; =============================================================================
; a20_check: ZF=1 -> A20 AUS (Adresse wrappt), ZF=0 -> A20 AN
; Vergleicht 0000:0500 mit FFFF:0510 (beide = 0x500, wenn A20 aus ist).
a20_check:
    push ds
    push es
    push si
    push di
    push ax
    xor  ax, ax
    mov  ds, ax
    not  ax                         ; 0xFFFF
    mov  es, ax
    mov  si, 0x0500
    mov  di, 0x0510
    mov  al, [ds:si]
    mov  ah, [es:di]
    push ax                         ; Originalbytes sichern
    mov  byte [ds:si], 0x00
    mov  byte [es:di], 0xFF
    cmp  byte [ds:si], 0xFF         ; ZF=1: Schreiben auf 1 MiB+0x500 landete auf 0x500
    pop  ax                         ; (pop/mov aendern keine Flags)
    mov  [ds:si], al
    mov  [es:di], ah
    pop  ax
    pop  di
    pop  si
    pop  es
    pop  ds
    ret

; a20_wait: wartet kurz, bis A20 wirksam wird. ZF=0 an, ZF=1 aus.
a20_wait:
    push cx
    mov  cx, 0x2000
.l: call a20_check
    jnz  .d
    loop .l                         ; loop aendert keine Flags -> ZF=1 beim Ablaufen
.d: pop  cx
    ret

kbc_wait_in:                        ; warten bis Eingabepuffer des KBC leer
    push cx
    xor  cx, cx
.l: in   al, 0x64
    test al, 2
    jz   .d
    loop .l
.d: pop  cx
    ret

kbc_wait_out:                       ; warten bis Ausgabepuffer voll
    push cx
    xor  cx, cx
.l: in   al, 0x64
    test al, 1
    jnz  .d
    loop .l
.d: pop  cx
    ret

; Rueckgabe: CF=1 Fehler
a20_enable:
    call a20_check
    jnz  .ok

    mov  ax, 0x2401                 ; 1. BIOS
    int  0x15
    call a20_wait
    jnz  .ok

    in   al, 0x92                   ; 2. Fast A20 (System Control Port A)
    test al, 2
    jnz  .kbc                       ;    Bit schon gesetzt, wirkt aber nicht -> weiter
    or   al, 2
    and  al, 0xFE                   ;    Bit 0 = System-Reset! nie setzen
    out  0x92, al
    call a20_wait
    jnz  .ok

.kbc:                               ; 3. Tastaturcontroller
    call kbc_wait_in
    mov  al, 0xAD                   ;    Tastatur sperren
    out  0x64, al
    call kbc_wait_in
    mov  al, 0xD0                   ;    Output-Port lesen
    out  0x64, al
    call kbc_wait_out
    in   al, 0x60
    push ax
    call kbc_wait_in
    mov  al, 0xD1                   ;    Output-Port schreiben
    out  0x64, al
    call kbc_wait_in
    pop  ax
    or   al, 2                      ;    Bit 1 = A20
    out  0x60, al
    call kbc_wait_in
    mov  al, 0xAE                   ;    Tastatur wieder freigeben
    out  0x64, al
    call kbc_wait_in
    call a20_wait
    jnz  .ok
    stc
    ret
.ok:
    clc
    ret

; =============================================================================
; E820: BIOS-Memory-Map -> MEMMAP_ADDR, Format struct mem_entry (24 Byte):
;   u64 base, u64 length, u32 type (1..5, sonst 2), u32 attr (0)
; Eintraege mit Laenge 0 oder gelöschtem ACPI-"enabled"-Bit werden verworfen.
; Rueckgabe: CF=1 Fehler; e820_count = Anzahl
; =============================================================================
e820_collect:
    mov  word [e820_count], 0
    xor  ebx, ebx
.next:
    mov  di, e820_buf
    mov  dword [e820_buf + 20], 1   ; ACPI-3.0-Attribut vorbelegen: "gueltig"
    mov  eax, 0xE820
    mov  edx, 0x534D4150            ; 'SMAP'
    mov  ecx, 24
    int  0x15
    jc   .end
    cmp  eax, 0x534D4150
    jne  .fail
    cmp  ecx, 20
    jb   .more
    mov  eax, [e820_buf + 8]        ; Laenge == 0 ?
    or   eax, [e820_buf + 12]
    jz   .more
    cmp  ecx, 24
    jb   .store
    test byte [e820_buf + 20], 1    ; ACPI 3.0: Bit 0 = Eintrag gueltig
    jz   .more
.store:
    movzx eax, word [e820_count]
    cmp  ax, MEMMAP_MAX
    jae  .more                      ; Tabelle voll -> Rest verwerfen
    mov  cx, 24
    mul  cx                         ; DX:AX = Index * 24
    add  ax, MEMMAP_ADDR
    mov  di, ax
    mov  eax, [e820_buf + 0]
    mov  [di + 0], eax
    mov  eax, [e820_buf + 4]
    mov  [di + 4], eax
    mov  eax, [e820_buf + 8]
    mov  [di + 8], eax
    mov  eax, [e820_buf + 12]
    mov  [di + 12], eax
    mov  eax, [e820_buf + 16]
    cmp  eax, 1
    jb   .badtype
    cmp  eax, 5
    jbe  .typeok
.badtype:
    mov  eax, 2                     ; unbekannt -> reserviert
.typeok:
    mov  [di + 16], eax
    mov  dword [di + 20], 0
    inc  word [e820_count]
.more:
    test ebx, ebx
    jnz  .next
.end:
    cmp  word [e820_count], 0
    je   .fail
    clc
    ret
.fail:
    stc
    ret


boot_drive:   db 0
e820_count:   dw 0

msg_banner:   db "Stage2 ", 0
msg_cpuid:    db "CPUID ok ", 0
msg_a20:      db "A20 ", 0
msg_e820:     db "E820 ", 0
msg_no_lm:    db "FEHLER: CPU ohne Long Mode", 13, 10, 0
msg_no_a20:   db "FEHLER: A20", 13, 10, 0
msg_no_e820:  db "FEHLER: E820", 13, 10, 0

e820_buf:     times 24 db 0

asm_end:

; --- Platz fuer den asm-Teil: bis STAGE2C_ADDR ("TIMES value negative" = zu gross) ---
times (STAGE2C_ADDR - STAGE2_ADDR) - ($ - $$) db 0

; --- auf STAGE2_SECTORS * 512 auffuellen ("negative" = Stage 2 passt nicht) ---
times (STAGE2_SECTORS * 512) - ($ - $$) db 0
