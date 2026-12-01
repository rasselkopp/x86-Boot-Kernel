/*
 * loader.c -- UEFI-Loader, Schritt 2: KERNEL.ELF aus dem Dateisystem lesen
 *
 * Wird von efi.asm aufgerufen. Windows-x64-Konvention = Standard auf dem
 * Windows-Target, daher hier kein EFIAPI noetig, aber zur Klarheit gesetzt.
 */
#include "efi.h"

static EFI_SYSTEM_TABLE *g_st;

static void puts16(const CHAR16 *s) { g_st->ConOut->OutputString(g_st->ConOut, s); }

static void put_hex(UINT64 v)
{
    static const char digits[] = "0123456789ABCDEF";
    CHAR16 buf[19];
    buf[0] = '0'; buf[1] = 'x';
    for (int i = 0; i < 16; i++){ buf[2 + i] = digits[(v >> (60 - 4 * i)) & 0xF];}
    buf[18] = 0;
    puts16(buf);
}

static void fail(const CHAR16 *msg, EFI_STATUS st)
{
    puts16(u"FEHLER: "); puts16(msg); puts16(u" status="); put_hex(st); puts16(u"\r\n");
    for (;;) __asm__ volatile("hlt");
}

static void *read_kernel_file(EFI_HANDLE image, UINTN *size_out)
{
    EFI_BOOT_SERVICES *bs = g_st->BootServices;
    EFI_STATUS st;
    EFI_LOADED_IMAGE_PROTOCOL *li;

    /* 1. Von welchem Geraet wurden wir gestartet? */
    st = bs->HandleProtocol(image, &EFI_LOADED_IMAGE_PROTOCOL_GUID, (void **)&li);
    if(EFI_ERROR(st)) {fail(u"LoadedImage", st);}
    else{ puts16(u"Handle Image successful\n\r");}

    // 2. Dateisystem dieses Geraets (unsere FAT32-Partition) 
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs;
    st = bs->HandleProtocol(li->DeviceHandle, &EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID, (void **)&fs);
    if(EFI_ERROR(st)){ fail(u"SimpleFileSystem", st);}
    else{ puts16(u"SimpleFileSystem successful\n\r");}

    EFI_FILE_PROTOCOL *root;
    st = fs->OpenVolume(fs, &root);
    if(EFI_ERROR(st)){fail(u"OpenVolume", st);}
    else{ puts16(u"OpenVolume successful\r\n");}

    // 3. Datei oeffnen (UEFI-Pfade nutzen '\')
    EFI_FILE_PROTOCOL *file;
    st = root->Open(root, &file, u"\\KERNEL.ELF", EFI_FILE_MODE_READ, 0);
    if(EFI_ERROR(st)){	fail(u"KERNEL.ELF oeffnen", st);}
    else{ puts16(u"Kernel.efl open successful\r\n");}

    // 4. Groesse ueber EFI_FILE_INFO ermitteln
    UINT64 info_buf[64];                            // 512 Byte, 8-Byte-ausgerichtet
    UINTN info_size = sizeof info_buf;
    st = file->GetInfo(file, &EFI_FILE_INFO_GUID, &info_size, info_buf);
    if (EFI_ERROR(st)){fail(u"GetInfo", st);}
    else{ puts16(u"Getinfo File successfull\r\n");}
    UINTN fsize = (UINTN)((EFI_FILE_INFO *)info_buf)->FileSize;

    // 5. Puffer + Lesen
    void *buf;
    st = bs->AllocatePool(EfiLoaderData, fsize, &buf);
    if (EFI_ERROR(st)){ fail(u"AllocatePool", st);}
    else{ puts16(u"Allocatepool successful\r\n");}

    UINTN got = fsize;
    st = file->Read(file, &got, buf);
    if (EFI_ERROR(st) || got != fsize){ fail(u"Read", st);}
    else{ puts16(u"Read successful\r\n");}

    file->Close(file);
    root->Close(root);
    *size_out = fsize;
    return buf;
}


EFI_STATUS EFIAPI loader_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *st)
{
    g_st = st;
    UINTN size = 0;

    puts16(u"\r\nMyKernel UEFI-Loader\r\n");

    const uint8_t *elf = read_kernel_file(image, &size);

    puts16(u"KERNEL.ELF: "); put_hex(size); puts16(u" Byte @ "); put_hex((UINT64)(uintptr_t)elf);
    puts16(u"\r\nELF-Magic: ");
    puts16(size >= 4 && elf[0] == 0x7F && elf[1] == 'E' && elf[2] == 'L' && elf[3] == 'F'
            ? u"ok\r\n" : u"FALSCH\r\n");

    for (;;) __asm__ volatile("hlt");

}
