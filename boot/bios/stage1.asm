; =============================================================================
; stage1.asm -- MBR (512 Byte), laeuft bei 0000:7C00
;
; Aufgabe: Stage 2 per INT 13h Extensions (LBA) von Sektor 1.. nach 0000:7E00
; laden und anspringen. Mehr nicht. FAT, A20, E820, Paging usw. macht Stage 2.
;
; Kein "07C0:0000"-Segmenttrick mehr: CS=DS=ES=SS=0, org 0x7C00. Damit ist
; jede Adresse im Code gleichzeitig die physische Adresse.
;
; Aufruf-Konvention an Stage 2:  DL = Boot-Laufwerk, CS:IP = 0000:STAGE2_ADDR
;
; Bauen:  nasm -f bin -I build/ -DDISK_SECTORS=<n> stage1.asm -o stage1.bin
; =============================================================================
%include "bootlayout.inc"

%ifndef DISK_SECTORS
%error "DISK_SECTORS muss per -DDISK_SECTORS=... gesetzt werden"
%endif

[bits 16]
[org STAGE1_ADDR]

start:
    jmp  0x0000:.init               ; CS normalisieren (BIOS darf auch 07C0:0000 nutzen)
.init:
    cli
    xor  ax, ax
    mov  ds, ax
    mov  es, ax
    mov  ss, ax
    mov  sp, BOOT_STACK_TOP         ; Stack liegt UNTER dem MBR, waechst nach unten
    sti
    cld
    mov  [boot_drive], dl           ; BIOS uebergibt das Laufwerk in DL

    ; --- INT 13h Extensions vorhanden? (AH=41h) ---
    mov  ah, 0x41
    mov  bx, 0x55AA		    ; check bad bios
    mov  dl, [boot_drive]
    int  0x13
    jc   .no_edd
    cmp  bx, 0xAA55		    ; changed value bios ok
    jne  .no_edd
    test cl, 1                      ; Bit 0: Funktionen 42h/43h/44h/47h/48h
    jz   .no_edd

    ; --- Stage 2 lesen (AH=42h, Disk Address Packet) ---
    mov  si, dap
    mov  ah, 0x42
    mov  dl, [boot_drive]
    int  0x13
    jc   .disk_err

    cmp  dword [STAGE2_ADDR + 2], 'BS2!'    ; Magic hinter dem "jmp short" von Stage 2
    jne  .bad_s2

    mov  dl, [boot_drive]
    jmp  0x0000:STAGE2_ADDR

.no_edd:
    mov  si, msg_edd
    jmp  .fail
.disk_err:
    mov  si, msg_disk
    jmp  .fail
.bad_s2:
    mov  si, msg_magic
.fail:
    call puts
.hang:
    cli
    hlt
    jmp  .hang

; SI = nullterminierter String, ueber INT 10h/AH=0Eh
puts:
    lodsb
    test al, al
    jz   .done
    mov  ah, 0x0E
    mov  bx, 0x0007
    int  0x10
    jmp  puts
.done:
    ret

boot_drive: db 0
msg_edd:    db "S1: no EDD", 13, 10, 0
msg_disk:   db "S1: disk error", 13, 10, 0
msg_magic:  db "S1: bad stage2", 13, 10, 0

align 4
dap:                                ; Disk Address Packet
    db 0x10, 0                      ; Groesse, reserviert
    dw STAGE2_SECTORS               ; Anzahl Sektoren
    dw STAGE2_ADDR, 0x0000          ; Ziel: Offset, Segment
    dq STAGE2_LBA                   ; Start-LBA (Sektor 1 = direkt hinter dem MBR)

; --- Code muss in die ersten 446 Byte passen (sonst "TIMES value negative") ---
times 446 - ($ - $$) db 0

; --- Partitionstabelle: 1 Partition, FAT32 ab LBA 2048 (1 MiB ausgerichtet) ---
%define PART_SECTORS (DISK_SECTORS - PART_START_LBA)

partition_table:
    db 0x80                         ; bootfaehig (aktiv)
    db 0xFE, 0xFF, 0xFF             ; CHS Start: "ausserhalb CHS", LBA gilt
    db 0xEF                         ; Typ: EFI System Partition (FAT32); BIOS ignoriert den Typ
    db 0xFE, 0xFF, 0xFF             ; CHS Ende
    dd PART_START_LBA
    dd PART_SECTORS
    times 3 * 16 db 0               ; Eintraege 2..4 leer

    dw 0xAA55                       ; Boot-Signatur
