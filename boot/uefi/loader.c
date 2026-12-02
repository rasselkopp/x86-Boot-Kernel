/*
 * loader.c -- UEFI-Loader, Schritt 2: KERNEL.ELF aus dem Dateisystem lesen
 *
 * Wird von efi.asm aufgerufen. Windows-x64-Konvention = Standard auf dem
 * Windows-Target, daher hier kein EFIAPI noetig, aber zur Klarheit gesetzt.
 */
#include "efi.h"
#include "bootinfo.h"
#include "bootlayout.h"      /* nur KERNEL_PHYS_MIN/MAX */
#include "elf64.h"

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

/* ASCII-String (z.B. von elf64_strerror) ausgeben: jedes Zeichen auf UTF-16 erweitern. */
static void put_ascii(const char *s)
{
    CHAR16 c[2] = { 0, 0 };
    while (*s) { c[0] = (CHAR16)(uint8_t)*s++; puts16(c); }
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
    else{ puts16(u"Kernel.elf open successful\r\n");}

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

/*
 * Schritt 3: ELF pruefen, Zielbereich reservieren, Segmente kopieren.
 *
 * Reihenfolge ist wichtig:
 *   1. elf64_check   -- schreibt nichts, liefert den Zielbereich [phys_lo, phys_hi)
 *   2. AllocatePages -- Firmware weiss danach, dass der Bereich uns gehoert
 *   3. elf64_copy    -- erst jetzt darf an p_paddr geschrieben werden
 * Wuerden wir einfach nach 0x100000 schreiben, koennten wir Firmware-Daten
 * zerstoeren, die dort liegen.
 */

static struct elf64_info load_kernel(const void *elf, UINTN size)
{
    struct elf64_params ep = {
        .file        = elf,
        .file_size   = size,
        .min_phys    = KERNEL_PHYS_MIN,
        .max_phys    = KERNEL_PHYS_MAX,
        .virt_offset = KERNEL_VIRT_BASE,
        .avoid_base  = (uint64_t)(uintptr_t)elf,      /* Ziel darf die Datei im Puffer nicht treffen */
        .avoid_len   = size,
        .map         = 0,                             /* keine E820-Pruefung: AllocatePages entscheidet */
        .map_count   = 0,
    };
    struct elf64_info info;

    enum elf64_status es = elf64_check(&ep, &info);
    if (es != ELF_OK) {
        puts16(u"FEHLER: "); put_ascii(elf64_strerror(es)); puts16(u"\r\n");
        for (;;) __asm__ volatile("hlt");
    }

    UINT64 lo = info.phys_lo & ~0xFFFULL;                    /* auf Seitengrenzen runden */
    UINT64 hi = (info.phys_hi + 0xFFFULL) & ~0xFFFULL;
    UINT64 addr = lo;
    EFI_STATUS st = g_st->BootServices->AllocatePages(AllocateAddress, EfiLoaderData,
                                                      (hi - lo) >> 12, &addr);
    if (EFI_ERROR(st)) fail(u"AllocatePages(Kernel-Ziel)", st);

    elf64_copy(&ep);
    return info;
}

EFI_STATUS EFIAPI loader_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *st)
{
    g_st = st;
    UINTN size = 0;

    st->BootServices->SetWatchdogTimer(0, 0, 0, 0);     /* 5-Minuten-Reset abschalten */

    puts16(u"\r\nMyKernel UEFI-Loader\r\n");

    const uint8_t *elf = read_kernel_file(image, &size);

    puts16(u"KERNEL.ELF: "); put_hex(size); puts16(u" Byte @ "); put_hex((UINT64)(uintptr_t)elf);
    puts16(u"\r\nELF-Magic: ");
    puts16(size >= 4 && elf[0] == 0x7F && elf[1] == 'E' && elf[2] == 'L' && elf[3] == 'F'
            ? u"ok\r\n" : u"FALSCH\r\n");

    struct elf64_info info = load_kernel(elf, size);

    puts16(u"Kernel phys : "); put_hex(info.phys_lo);
    puts16(u" .. ");          put_hex(info.phys_hi);
    puts16(u"\r\nEntry (virt): "); put_hex(info.entry);
    puts16(u"\r\nerste 8 Byte: "); put_hex(*(const UINT64 *)(uintptr_t)info.phys_lo);
 

    for (;;) __asm__ volatile("hlt");

}
