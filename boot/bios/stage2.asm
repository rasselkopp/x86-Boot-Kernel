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

%define SEL_CODE32  0x08
%define SEL_DATA32  0x10
%define SEL_CODE64  0x18

; --- struct stage2_args (siehe stage2_main.c) ---
%define ARGS_BOOT_DRIVE   (STAGE2_ARGS_ADDR + 0)
%define ARGS_MEMMAP_COUNT (STAGE2_ARGS_ADDR + 4)
%define ARGS_STAGING      (STAGE2_ARGS_ADDR + 8)
%define ARGS_FILE_SIZE    (STAGE2_ARGS_ADDR + 12)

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

    call fat32_init
    jc   .no_fat
    mov si, msg_fat
    call puts

    call fat32_find_kernel
    jc   .no_kernel
    mov si, msg_kernel
    call puts

    call load_kernel
    jc   .no_load
    mov si, msg_load
    call puts

    ; --- Argumente fuer den C-Teil ---
    movzx eax, byte [boot_drive]
    mov  [ARGS_BOOT_DRIVE], eax
    movzx eax, word [e820_count]
    mov  [ARGS_MEMMAP_COUNT], eax
    mov  dword [ARGS_STAGING], STAGING_ADDR
    mov  eax, [file_size]
    mov  [ARGS_FILE_SIZE], eax


.Delay:
    mov ah, 00h
    int 1Ah             ; BIOS-Ticks lesen
    mov bx, dx          ; Start-Tick merken

.wait:
    mov ah, 00h
    int 1Ah             ; aktuelle BIOS-Ticks lesen

    sub dx, bx
    cmp dx, 36          ; ca. 2 Sekunden
    jb .wait

;---------------------------------------------------------------
    jmp enter_long_mode 
;---------------------------------------------------------------

.no_lm:     mov  si, msg_no_lm
            jmp  fatal
.no_a20:    mov  si, msg_no_a20
            jmp  fatal
.no_e820:   mov si, msg_no_e820
            jmp fatal
.no_fat:    mov  si, msg_no_fat
            jmp  fatal
.no_kernel: mov  si, msg_no_kernel
            jmp  fatal
.no_load:   mov  si, msg_no_load
            jmp  fatal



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

; =============================================================================
; Disk: EAX = LBA, CX = Sektoren, ES:BX = Ziel.  CF=1 bei Fehler.
; Liest in Bloecken zu 32 Sektoren (manche BIOSe verkraften nicht mehr),
; 3 Versuche mit Reset. Alle Register bleiben erhalten (ausser Flags).
; =============================================================================
read_sectors:
    push es
    pushad
    mov  [dap + 8], eax
    mov  dword [dap + 12], 0
.chunk:
    test cx, cx
    jz   .ok
    mov  dx, cx
    cmp  dx, 32
    jbe  .have
    mov  dx, 32
.have:
    mov  [dap + 2], dx              ; BIOS darf den Zaehler veraendern -> jedes Mal neu
    mov  [dap + 4], bx
    mov  [dap + 6], es
    push cx                         ; Rest
    push dx                         ; Blockgroesse
    mov  cx, 3
.try:
    push cx
    mov  si, dap
    mov  dl, [boot_drive]
    mov  ah, 0x42
    int  0x13
    pop  cx
    jnc  .good
    xor  ax, ax                     ; Reset
    mov  dl, [boot_drive]
    int  0x13
    loop .try
    add  sp, 4                      ; Rest + Blockgroesse verwerfen
    stc
    jmp  .out
.good:
    pop  dx                         ; Blockgroesse
    pop  cx                         ; Rest
    movzx eax, dx
    add  [dap + 8], eax             ; LBA weiter
    sub  cx, dx
    shl  dx, 5                      ; Sektoren * 32 = Paragraphen
    mov  ax, es
    add  ax, dx
    mov  es, ax
    jmp  .chunk
.ok:
    clc
.out:
    popad
    pop  es
    ret

; =============================================================================
; Unreal Mode: FS/GS bekommen ein 4-GiB-Limit, danach geht [fs:esi] bis 4 GiB.
; Aufrufer hat Interrupts gesperrt. Alle Register bleiben erhalten.
; (Wird bei jedem Kopiervorgang neu gesetzt: BIOS/SMM duerfen das Limit
;  zwischendurch zuruecksetzen.)
; =============================================================================
enter_unreal:
    push eax
    lgdt [gdt_desc]
    mov  eax, cr0
    or   al, 1
    mov  cr0, eax
    jmp  short $ + 2                ; Prefetch-Queue leeren
    mov  ax, SEL_DATA32
    mov  fs, ax
    mov  gs, ax
    mov  eax, cr0
    and  al, 0xFE
    mov  cr0, eax
    jmp  short $ + 2
    pop  eax
    ret

; ESI = Quelle (linear), EDI = Ziel (linear), ECX = Bytes.  Register bleiben erhalten.
; Kopiert auf 4 Byte aufgerundet.
copy_to_high:
    pushfd
    pushad
    cli
    call enter_unreal
    add  ecx, 3
    shr  ecx, 2
    jz   .done
.l: mov  eax, [fs:esi]
    mov  [fs:edi], eax
    add  esi, 4
    add  edi, 4
    dec  ecx
    jnz  .l
.done:
    popad
    popfd
    ret

; =============================================================================
; FAT32
; =============================================================================
; Sucht in der MBR-Partitionstabelle (Stage 1 liegt noch bei 0x7C00) die erste
; Partition vom Typ 0x0B/0x0C/0xEF und liest ihr BPB.
; Rueckgabe: CF=1 Fehler.
fat32_init:
    mov  si, STAGE1_ADDR + 446
    mov  cx, 4
.find:
    mov  al, [si + 4]
    cmp  al, 0x0B
    je   .found
    cmp  al, 0x0C
    je   .found
    cmp  al, 0xEF
    je   .found
    add  si, 16
    loop .find
    jmp  .err
.found:
    mov  eax, [si + 8]              ; start Sektor
    mov  [part_lba], eax
    mov  bx, secbuf
    mov  cx, 1
    call read_sectors               ; ES = 0
    jc   .err

    cmp  word [secbuf + 510], 0xAA55
    jne  .err
    cmp  word [secbuf + 0x0B], 512  ; nur 512-Byte-Sektoren
    jne  .err
    cmp  word [secbuf + 0x11], 0    ; RootEntCnt muss 0 sein (FAT32)
    jne  .err
    cmp  word [secbuf + 0x16], 0    ; FATSz16 muss 0 sein (FAT32)
    jne  .err
    mov  al, [secbuf + 0x0D]        ; Sektoren pro Cluster
    test al, al
    jz   .err
    cmp  al, 128                    ; Cluster <= 64 KiB (= Bounce-Buffer)
    ja   .err
    mov  [spc], al

    movzx eax, word [secbuf + 0x0E] ; reservierte Sektoren
    add  eax, [part_lba]
    mov  [fat_lba], eax
    movzx ecx, byte [secbuf + 0x10] ; Anzahl FATs
    mov  edx, [secbuf + 0x24]       ; FATSz32
    imul ecx, edx
    add  eax, ecx
    mov  [data_lba], eax
    mov  eax, [secbuf + 0x2C]       ; Root-Cluster
    mov  [root_cluster], eax
    mov  dword [fat_cached], 0xFFFFFFFF
    clc
    ret
.err:
    stc
    ret

; EAX = Cluster -> ganzer Cluster nach BOUNCE_ADDR. CF=1 Fehler. Register bleiben.
read_cluster:
    push es
    pushad
    sub  eax, 2
    movzx ecx, byte [spc]
    mul  ecx
    add  eax, [data_lba]
    mov  bx, BOUNCE_SEG
    mov  es, bx
    xor  bx, bx
    call read_sectors               ; CX = spc
    popad
    pop  es
    ret

; EAX = Cluster -> EAX = naechster Cluster (28 Bit). CF=1 Fehler.
fat_next:
    push ebx
    push ecx
    push edx
    mov  ebx, eax
    shr  eax, 7                     ; 128 Eintraege je 512-Byte-Sektor
    add  eax, [fat_lba]
    cmp  eax, [fat_cached]
    je   .have
    mov  [fat_cached], eax
    push ebx
    mov  bx, fatbuf
    mov  cx, 1
    call read_sectors
    pop  ebx
    jc   .err
.have:
    and  ebx, 127
    mov  eax, [fatbuf + ebx * 4]
    and  eax, 0x0FFFFFFF
    pop  edx
    pop  ecx
    pop  ebx
    clc
    ret
.err:
    mov  dword [fat_cached], 0xFFFFFFFF
    pop  edx
    pop  ecx
    pop  ebx
    stc
    ret

; Sucht "KERNEL  ELF" im Wurzelverzeichnis (nur 8.3-Eintraege).
; Rueckgabe: file_cluster, file_size.  CF=1 nicht gefunden/Fehler.
fat32_find_kernel:
    mov  eax, [root_cluster]
.cluster:
    mov  [cur_cluster], eax
    call read_cluster
    jc   .err
    push es
    mov  ax, BOUNCE_SEG
    mov  es, ax
    xor  di, di
    movzx cx, byte [spc]
    shl  cx, 4                      ; Eintraege je Cluster = spc * 512 / 32
.entry:
    mov  al, [es:di]
    test al, al
    jz   .notfound                  ; 0x00 = Ende des Verzeichnisses
    cmp  al, 0xE5
    je   .skip                      ; geloescht
    mov  al, [es:di + 11]
    and  al, 0x3F
    cmp  al, 0x0F
    je   .skip                      ; Long-File-Name-Eintrag
    test al, 0x18                   ; Verzeichnis / Volume-Label
    jnz  .skip
    push cx
    push di
    mov  si, kernel_name
    mov  cx, 11
    repe cmpsb                      ; [ds:si] <-> [es:di]
    pop  di
    pop  cx
    je   .found
.skip:
    add  di, 32
    loop .entry
    pop  es
    mov  eax, [cur_cluster]         ; naechster Cluster des Verzeichnisses
    call fat_next
    jc   .err
    cmp  eax, 0x0FFFFFF8
    jae  .err                       ; Kettenende ohne Treffer
    cmp  eax, 2
    jb   .err
    jmp  .cluster
.found:
    movzx eax, word [es:di + 0x14]  ; Cluster high
    shl  eax, 16
    mov  ax, [es:di + 0x1A]         ; Cluster low
    mov  [file_cluster], eax
    mov  eax, [es:di + 0x1C]
    mov  [file_size], eax
    pop  es
    clc
    ret
.notfound:
    pop  es
.err:
    stc
    ret

; Liest die Datei (file_cluster/file_size) cluster-weise nach STAGING_ADDR.
; CF=1 Fehler.
load_kernel:
    mov  eax, [file_size]
    test eax, eax
    jz   .err
    cmp  eax, STAGING_MAX
    ja   .err
    mov  [remain], eax
    mov  dword [dest], STAGING_ADDR
    mov  eax, [file_cluster]
    cmp  eax, 2
    jb   .err
.loop:
    mov  [cur_cluster], eax
    call read_cluster
    jc   .err
    movzx ecx, byte [spc]
    shl  ecx, 9                     ; Bytes je Cluster
    mov  eax, [remain]
    cmp  eax, ecx
    jae  .full
    mov  ecx, eax                   ; letzter, teilweise gefuellter Cluster
.full:
    mov  esi, BOUNCE_ADDR
    mov  edi, [dest]
    call copy_to_high               ; erhaelt ESI/EDI/ECX
    add  [dest], ecx
    sub  [remain], ecx
    jz   .done
    mov  eax, [cur_cluster]
    call fat_next
    jc   .err
    cmp  eax, 0x0FFFFFF8
    jae  .err                       ; Kette endet, Daten fehlen noch
    cmp  eax, 2
    jb   .err
    jmp  .loop
.done:
    clc
    ret
.err:
    stc
    ret

; =============================================================================
; Real Mode -> Protected Mode -> Long Mode
; =============================================================================
enter_long_mode:
    cli
    lgdt [gdt_desc]
    mov  eax, cr0
    or   eax, 1                     ; PE
    mov  cr0, eax
    jmp  dword SEL_CODE32:pm32

[bits 32]

pm32:
    mov  ax, SEL_DATA32
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax
    mov  ss, ax
    mov  esp, BOOT_STACK_TOP

    ; --- Boot-Page-Tables: PML4 -> PDPT -> PD (512 x 2 MiB = erste 1 GiB, Identity) ---
    mov  edi, BOOT_PT_ADDR
    xor  eax, eax
    mov  ecx, (3 * 4096) / 4
    rep  stosd
    mov  dword [BOOT_PT_ADDR + 0x0000], (BOOT_PT_ADDR + 0x1000) | 3
    mov  dword [BOOT_PT_ADDR + 0x1000], (BOOT_PT_ADDR + 0x2000) | 3
    mov  edi, BOOT_PT_ADDR + 0x2000
    mov  eax, 0x83                  ; P | RW | PS (2-MiB-Seite)
    mov  ecx, 512

.pd:
    mov  [edi], eax
    add  eax, 0x200000
    add  edi, 8                     ; obere 32 Bit bleiben 0 (Tabelle ist genullt)
    loop .pd

    cld
    xor eax,eax
    mov ecx,40 * 25         ;clean view
    mov edi,0xB8000
    rep stosd    

    mov  eax, cr4
    or   eax, 1 << 5                ; PAE
    mov  cr4, eax
    mov  eax, BOOT_PT_ADDR
    mov  cr3, eax
    mov  ecx, 0xC0000080            ; IA32_EFER
    rdmsr
    or   eax, 1 << 8                ; LME
    wrmsr
    mov  eax, cr0
    or   eax, 1 << 31               ; PG  -> Long Mode (kompatibel) aktiv
    mov  cr0, eax
    jmp  SEL_CODE64:lm64

[bits 64]
lm64:
    mov  ax, SEL_DATA32             ; in 64 Bit zaehlen Basis/Limit nicht mehr
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax
    mov  ss, ax
    mov  rsp, BOOT_STACK_TOP        ; 16-Byte-ausgerichtet

    cli
    cld
    lea rsi, [message_64] 
    mov eax, 0xb8000
    mov rdi, rax
    mov ah,0x02
.next:
    lodsb
    test al,al
    jz .ende
    stosw
    jmp .next
.ende:
   
    mov rcx, 0xfffffff
.delay:
    mov rax, 0x02
.delay2:
    dec rax
    jnz .delay2
    dec rcx
    jnz .delay

    mov  edi, BOOTINFO_ADDR         ; 1. Argument (System-V-ABI)
    mov  eax, STAGE2C_ADDR
    call rax                        ; stage2_main(): kehrt nie zurueck

.hang:
    cli
    hlt
    jmp  .hang
 
message_64: db "Hier ist 64 bit ",0 

; =============================================================================
; Daten (in 16-Bit-Code referenziert -> hinter dem Code, aber noch im ASM-Teil)
; =============================================================================
[bits 16]

align 8
gdt:
    dq 0x0000000000000000           ; 0x00 Null
    dq 0x00CF9A000000FFFF           ; 0x08 Code32: Basis 0, Limit 4 GiB, flach
    dq 0x00CF92000000FFFF           ; 0x10 Data32: Basis 0, Limit 4 GiB, flach
    dq 0x00AF9A000000FFFF           ; 0x18 Code64: L=1 (Basis/Limit ignoriert)
gdt_end:
gdt_desc:
    dw gdt_end - gdt - 1
    dd gdt

boot_drive:   db 0
spc:          db 0
e820_count:   dw 0
part_lba:     dd 0
fat_lba:      dd 0
data_lba:     dd 0
root_cluster: dd 0
cur_cluster:  dd 0
file_cluster: dd 0
fat_cached:   dd 0xFFFFFFFF
file_size:    dd 0
remain:       dd 0
dest:         dd 0

kernel_name:  db "KERNEL  ELF"

msg_banner:   db "Stage2 ", 0
msg_cpuid:    db "CPUID ok ", 0
msg_a20:      db "A20 ", 0
msg_e820:     db "E820 ", 0
msg_fat:      db "FAT ",0
msg_kernel:   db "KERNEL ",0
msg_load:     db "LOAD ",0
msg_no_lm:    db "FEHLER: CPU ohne Long Mode", 13, 10, 0
msg_no_a20:   db "FEHLER: A20", 13, 10, 0
msg_no_e820:  db "FEHLER: E820", 13, 10, 0
msg_no_fat:   db "FEHLER: keine FAT32-Partition", 13, 10, 0
msg_no_kernel:db "FEHLER: KERNEL.ELF nicht gefunden", 13, 10, 0
msg_no_load:  db "FEHLER: KERNEL.ELF nicht geladen",13, 10, 0


align 4
dap:                                ; Disk Address Packet
    db 0x10, 0
    dw 0                            ; Sektoren
    dw 0, 0                         ; Offset, Segment
    dq 0                            ; LBA

e820_buf:     times 24 db 0
secbuf:       times 512 db 0        ; VBR/BPB
fatbuf:       times 512 db 0        ; Cache fuer einen FAT-Sektor

asm_end:

; --- Platz fuer den asm-Teil: bis STAGE2C_ADDR ("TIMES value negative" = zu gross) ---
times (STAGE2C_ADDR - STAGE2_ADDR) - ($ - $$) db 0
incbin "stage2c.bin"                ; C-Teil, gelinkt an STAGE2C_ADDR

; --- auf STAGE2_SECTORS * 512 auffuellen ("negative" = Stage 2 passt nicht) ---
times (STAGE2_SECTORS * 512) - ($ - $$) db 0
