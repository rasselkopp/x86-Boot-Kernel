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
#include "uefi_memmap.h"
#include "uefi_info.h"
#include "mem.h"
#include "handoff.h"

static EFI_SYSTEM_TABLE *g_st;
static struct handoff_ctx g_ctx;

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

static void put_dec(UINT64 v)
{
    CHAR16 buf[21];
    int i = 20;
    buf[i] = 0;
    do { buf[--i] = (CHAR16)('0' + v % 10); v /= 10; } while (v);
    puts16(&buf[i]);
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

/* Liest \KERNEL.ELF komplett in einen per AllocatePool angelegten Puffer. */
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

/* Ergebnisse von Schritt 5; Schritt 6 kopiert sie in boot_info. */
static struct fb_info g_fb;      /* addr == 0: kein Framebuffer */
static UINT64         g_rsdp;    /* 0: keine ACPI-Tabelle gefunden */

/*
 * Schritt 5a: Framebuffer ueber das Graphics Output Protocol.
 * Nicht fatal: ohne GOP (Server, "-nographic") bootet der Kernel eben ohne Grafik.
 * Wir lassen den Modus unveraendert -- die Firmware hat schon einen sinnvollen gewaehlt.
 */
static void gop_step(void)
{
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop;
    EFI_STATUS st = g_st->BootServices->LocateProtocol(&EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID, 0, (void **)&gop);
    if (EFI_ERROR(st)) { puts16(u"GOP        : nicht vorhanden\r\n"); return; }

    const EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE *m = gop->Mode;
    if (uefi_gop_to_fb(m->Info, m->FrameBufferBase, &g_fb) != 0) {
        puts16(u"GOP        : kein direkter Framebuffer (Format ");
        put_dec(m->Info->PixelFormat); puts16(u")\r\n");
        g_fb.addr = 0;
        return;
    }

    puts16(u"GOP        : "); put_dec(g_fb.width); puts16(u"x"); put_dec(g_fb.height);
    puts16(u", "); put_dec(g_fb.bpp); puts16(u" bpp, pitch "); put_dec(g_fb.pitch);
    puts16(u" @ "); put_hex(g_fb.addr);
    puts16(u"\r\n             R/G/B-Position: "); put_dec(g_fb.red_pos); puts16(u"/");
    put_dec(g_fb.green_pos); puts16(u"/"); put_dec(g_fb.blue_pos);
    puts16(u"  (Firmware-Format "); put_dec(m->Info->PixelFormat); puts16(u")\r\n");

    /* Beweis, dass Adresse, Pitch und Farbmasken stimmen: drei Quadrate (rot, gruen, blau)
     * rechts oben, wo die Textkonsole nicht hinschreibt. Stimmt die Reihenfolge nicht,
     * sind die Farben vertauscht. */
    static const uint8_t col[3][3] = { {255,0,0}, {0,255,0}, {0,0,255} };
    const uint32_t size = 48, gap = 8;
    if (g_fb.width < 3 * (size + gap) + 16 || g_fb.height < size + 16) return;
    uint32_t x0 = g_fb.width - 3 * (size + gap) - 8, y0 = 8;
    for (int c = 0; c < 3; c++) {
        uint32_t px = fb_pack(&g_fb, col[c][0], col[c][1], col[c][2]);
        for (uint32_t y = 0; y < size; y++) {
            volatile uint32_t *row = (volatile uint32_t *)(uintptr_t)(g_fb.addr + (UINT64)(y0 + y) * g_fb.pitch);
            for (uint32_t x = 0; x < size; x++) row[x0 + c * (size + gap) + x] = px;
        }
    }
}

/*
 * Schritt 5b: ACPI-RSDP aus der ConfigurationTable der Firmware.
 * (Beim BIOS-Weg muss man danach suchen, bei UEFI sagt die Firmware, wo sie liegt.)
 */
static void acpi_step(void)
{
    g_rsdp = uefi_find_rsdp(g_st->ConfigurationTable, g_st->NumberOfTableEntries);
    puts16(u"ACPI RSDP  : ");
    if (!g_rsdp) { puts16(u"nicht gefunden\r\n"); return; }

    const uint8_t *r = (const uint8_t *)(uintptr_t)g_rsdp;
    put_hex(g_rsdp);
    puts16(memcmp(r, "RSD PTR ", 8) == 0 ? u"  Signatur ok, Revision " : u"  SIGNATUR FALSCH, Revision ");
    put_dec(r[15]);                                     /* 0 = ACPI 1.0 (RSDT), >= 2 = XSDT vorhanden */
    puts16(u"\r\n");
}

/*
 * Schritt 4: UEFI-Memory-Map holen und in struct mem_entry[] umrechnen.
 *
 * Reihenfolge (jeder Fehler hier ist spaeter schwer zu finden):
 *   1. GetMemoryMap mit Groesse 0   -> EFI_BUFFER_TOO_SMALL + noetige Groesse
 *   2. ALLE Puffer anlegen (mit Reserve!) -- jede Allokation veraendert die Map
 *   3. GetMemoryMap fuer die echten Daten  -- zuletzt, damit MapKey stimmt
 *   4. umrechnen (reine Rechnung, ruft keine UEFI-Dienste)
 * In Schritt 7 folgt auf 3. direkt ExitBootServices(MapKey); dazwischen darf
 * NICHTS ausgegeben oder allokiert werden, sonst ist der MapKey ungueltig.
 */
static void memory_map_step(void)
{
    EFI_BOOT_SERVICES *bs = g_st->BootServices;
    UINTN map_size = 0, map_key = 0, desc_size = 0;
    UINT32 desc_ver = 0;

    EFI_STATUS st = bs->GetMemoryMap(&map_size, 0, &map_key, &desc_size, &desc_ver);
    if (st != EFI_BUFFER_TOO_SMALL) fail(u"GetMemoryMap(Groesse)", st);

    UINTN n_est   = map_size / desc_size + 16;           /* Reserve fuer neue Eintraege */
    UINTN raw_cap = n_est * desc_size;

    void *raw;
    st = bs->AllocatePool(EfiLoaderData, raw_cap, &raw);
    if (EFI_ERROR(st)) fail(u"AllocatePool(Map)", st);

/* Ergebnisfeld fuer den Kernel: UNTER 1 GiB, denn nur dieses Fenster hat der Kernel anfangs. */
    UINT64 out_addr = 0x3FFFFFFFULL;                     /* AllocateMaxAddress: hoechste erlaubte Endadresse */
    st = bs->AllocatePages(AllocateMaxAddress, EfiLoaderData,
                           (n_est * sizeof(struct mem_entry) + 4095) >> 12, &out_addr);
    if (EFI_ERROR(st)) fail(u"AllocatePages(mem_map)", st);
    struct mem_entry *out = (struct mem_entry *)(uintptr_t)out_addr;

    map_size = raw_cap;
    st = bs->GetMemoryMap(&map_size, raw, &map_key, &desc_size, &desc_ver);
    if (EFI_ERROR(st)) fail(u"GetMemoryMap(Daten)", st);

    uint32_t count;
    int rc = uefi_memmap_convert(raw, map_size, desc_size, out, (uint32_t)n_est, &count);
    if (rc != 0) fail(u"Memory-Map umrechnen", (EFI_STATUS)(uint64_t)(int64_t)rc);

    /* ---- Ausgabe: Zusammenfassung + erste Eintraege ---- */
    UINT64 free_bytes = 0, largest = 0;
    for (uint32_t i = 0; i < count; i++)
        if (out[i].type == MEM_FREE) {
            free_bytes += out[i].length;
            if (out[i].length > largest) largest = out[i].length;
        }

    puts16(u"Memory Map : "); put_dec(map_size / desc_size);
    puts16(u" Descriptoren (je "); put_dec(desc_size); puts16(u" Byte) -> ");
    put_dec(count); puts16(u" Eintraege @ "); put_hex(out_addr);
    puts16(u"\r\nfrei gesamt: "); put_dec(free_bytes >> 20);
    puts16(u" MiB, groesster Block: "); put_dec(largest >> 20); puts16(u" MiB\r\n");

    static const char *const names[] = { "?", "frei", "reserviert", "ACPI reclaim", "ACPI NVS", "defekt" };
    for (uint32_t i = 0; i < count && i < 8; i++) {
        puts16(u"  "); put_hex(out[i].base);
        puts16(u" +");  put_hex(out[i].length);
        puts16(u" ");   put_ascii(names[out[i].type <= 5 ? out[i].type : 0]);
        puts16(u"\r\n");
    }

    g_ctx.bi->mem_map       = out_addr;
    g_ctx.bi->mem_map_count = count;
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
    puts16(u"\r\n");

    gop_step();
    acpi_step();

    struct handoff_params hp = { .st = st, .kernel = info, .fb = &g_fb, .rsdp = g_rsdp };
    handoff_prepare(&hp, &g_ctx);
    memory_map_step();

    uefi_exit_and_jump(image, st, &g_ctx);      /* kehrt nie zurück */

}
