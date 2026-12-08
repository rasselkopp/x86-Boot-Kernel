[BITS 64]
default rel

%include "include/efi.inc"
extern loader_main              ; in loader.c (Windows-x64-Konvention)
global efi_main

section .text

efi_main:

    ; EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL 
    ; RDX enthält EFI_SYSTEM_TABLE*
    ; 32 Byte Shadow Space reservieren.
    ; RCX = This-Zeiger des Protokolls
    ; RAX = Zeiger auf Protokollendpunkt
    ; RDX = Zeiger auf den UTF-16-Text
    ; EFI_SUCCESS = 0

    push rbx
    push rcx
    push rdx
    mov rbx, rdx
    sub rsp,32
        

    mov rax, [rbx + EFI_SYSTEM_TABLE.ConOut]
    mov rcx, rax
    mov rax, [rax + EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL.ClearScreen]
    call rax

    mov rax, [rbx + EFI_SYSTEM_TABLE.RuntimeServices]
    mov rax, [rax + EFI_RUNTIME_SERVICES.GetTime] 
    sub rsp, 16
    xor rdx, rdx
    lea rcx, [rsp + 32]
    call rax

    test eax, eax
    jnz error 

year:
    sub rsp, 32
    movzx eax, word [rsp + 64]
    xor rdx, rdx
    mov ecx, 1000
    div ecx

    add eax, '0'
    mov word [rsp + 32], ax

    mov eax,edx
    xor rdx, rdx
    mov ecx, 100
    div ecx

    add eax, '0'
    mov word [rsp + 34], ax

    mov eax, edx
    xor rdx, rdx
    mov ecx, 10
    div ecx

    add eax, '0'
    mov word [rsp + 36],ax

    mov eax, edx
    
    add eax, '0'
    mov word [rsp + 38], ax
    mov dword [rsp + 40], 0x20
month:
    movzx eax, byte [rsp + 64 + EFI_TIME.Month]
    xor rdx, rdx
    mov ecx, 10
    div ecx

    add eax, '0'
    mov word [rsp + 42], ax
    
    mov eax, edx
    add eax, '0'
    mov word [rsp + 44], ax
    mov dword [rsp + 46], 0x20
day:
    movzx eax, byte [rsp + 64 + EFI_TIME.Day]
    xor rdx, rdx
    mov ecx, 10
    div ecx

    add eax, '0'
    mov word [rsp + 48], ax
    
    mov eax, edx
    add eax, '0'
    mov word [rsp + 50], ax
    mov word [rsp + 52], 0x0

    mov rax, [rbx + EFI_SYSTEM_TABLE.ConOut]
    mov rcx, rax
    mov rax, [rax + EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL.OutputString]
    lea rdx, [rsp + 32]
    call rax     

    mov rax, [rbx + EFI_SYSTEM_TABLE.BootServices]
    mov rax, [rax + EFI_BOOT_SERVICES.Stall] 
    mov ecx, 2000000
    call rax
    test eax, eax
    jnz error  

    add rsp, 80
    pop rdx
    pop rcx
    pop rbx
    sub rsp, 40

    call loader_main
    add rsp, 40 

error:
    mov rax, [rbx + EFI_SYSTEM_TABLE.ConOut]
    mov rcx, rax
    mov rax, [rax + EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL.OutputString]
    lea rdx, [error_string]
    call rax
hang:
    hlt
    jmp hang

section .rdata

message:
    dw 'H','a','l','l','o',' ','U','E','F','I','!'
    dw 13, 10, 0
error_string:
    dw 'E','R','R','O','R',13, 10, 0
