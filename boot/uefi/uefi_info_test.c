/* Host-Test fuer boot/uefi/uefi_info.c */
#include <stdio.h>
#include <string.h>
#include "uefi_info.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static EFI_GRAPHICS_OUTPUT_MODE_INFORMATION mode(UINT32 fmt, UINT32 w, UINT32 h, UINT32 ppsl)
{
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION m;
    memset(&m, 0, sizeof m);
    m.PixelFormat = fmt; m.HorizontalResolution = w; m.VerticalResolution = h; m.PixelsPerScanLine = ppsl;
    return m;
}

int main(void)
{
    struct fb_info fb;

    /* --- RGB: Byte 0 = Rot --- */
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION m = mode(PixelRedGreenBlueReserved8BitPerColor, 1024, 768, 1024);
    CHECK(uefi_gop_to_fb(&m, 0xC0000000ULL, &fb) == 0);
    CHECK(fb.addr == 0xC0000000ULL && fb.width == 1024 && fb.height == 768 && fb.bpp == 32);
    CHECK(fb.pitch == 4096);
    CHECK(fb.red_pos == 0 && fb.green_pos == 8 && fb.blue_pos == 16);
    CHECK(fb_pack(&fb, 255, 0, 0) == 0x000000FF);               /* Rot im niedrigsten Byte */
    CHECK(fb_pack(&fb, 0, 0, 255) == 0x00FF0000);

    /* --- BGR (QEMU/OVMF, die meisten Laptops): Byte 0 = Blau --- */
    m = mode(PixelBlueGreenRedReserved8BitPerColor, 1920, 1080, 1920);
    CHECK(uefi_gop_to_fb(&m, 0x80000000ULL, &fb) == 0);
    CHECK(fb.blue_pos == 0 && fb.green_pos == 8 && fb.red_pos == 16);
    CHECK(fb_pack(&fb, 255, 0, 0) == 0x00FF0000);
    CHECK(fb_pack(&fb, 0, 255, 0) == 0x0000FF00);
    CHECK(fb_pack(&fb, 0, 0, 255) == 0x000000FF);
    CHECK(fb_pack(&fb, 255, 255, 255) == 0x00FFFFFF);

    /* --- Pitch: PixelsPerScanLine kann groesser als die Breite sein --- */
    m = mode(PixelBlueGreenRedReserved8BitPerColor, 1366, 768, 1408);
    CHECK(uefi_gop_to_fb(&m, 0x1000, &fb) == 0 && fb.pitch == 1408 * 4 && fb.width == 1366);

    /* --- Bitmaske 8/8/8 --- */
    m = mode(PixelBitMask, 800, 600, 800);
    m.PixelInformation.RedMask = 0x00FF0000; m.PixelInformation.GreenMask = 0x0000FF00;
    m.PixelInformation.BlueMask = 0x000000FF;
    CHECK(uefi_gop_to_fb(&m, 0x1000, &fb) == 0);
    CHECK(fb.red_pos == 16 && fb.red_size == 8 && fb.blue_pos == 0 && fb.green_pos == 8);
    CHECK(fb_pack(&fb, 255, 128, 1) == 0x00FF8001);

    /* --- Bitmaske 10/10/10 (30 Bit Farbtiefe) --- */
    m.PixelInformation.RedMask = 0x3FF00000; m.PixelInformation.GreenMask = 0x000FFC00;
    m.PixelInformation.BlueMask = 0x000003FF;
    CHECK(uefi_gop_to_fb(&m, 0x1000, &fb) == 0);
    CHECK(fb.red_pos == 20 && fb.red_size == 10 && fb.green_pos == 10 && fb.blue_size == 10);
    CHECK(fb_pack(&fb, 255, 0, 0) == (255u << 2) << 20);

    /* --- Fehlerfaelle --- */
    m = mode(PixelBltOnly, 800, 600, 800);
    CHECK(uefi_gop_to_fb(&m, 0x1000, &fb) == -1);               /* kein direkter Zugriff */
    m = mode(PixelBlueGreenRedReserved8BitPerColor, 800, 600, 800);
    CHECK(uefi_gop_to_fb(&m, 0, &fb) == -1);                    /* Basisadresse 0 */
    CHECK(uefi_gop_to_fb(0, 0x1000, &fb) == -1);
    m = mode(PixelBitMask, 800, 600, 800);                      /* Masken leer */
    CHECK(uefi_gop_to_fb(&m, 0x1000, &fb) == -1);

    /* --- RSDP --- */
    int a10, a20, other;
    EFI_CONFIGURATION_TABLE t[4];
    memset(t, 0, sizeof t);
    t[0].VendorGuid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID; t[0].VendorTable = &other;       /* fremde GUID */
    t[1].VendorGuid = EFI_ACPI_10_TABLE_GUID;            t[1].VendorTable = &a10;
    t[2].VendorGuid = EFI_ACPI_20_TABLE_GUID;            t[2].VendorTable = &a20;
    CHECK(uefi_find_rsdp(t, 3) == (uint64_t)(uintptr_t)&a20);                 /* 2.0 gewinnt, auch nach 1.0 */
    CHECK(uefi_find_rsdp(t, 2) == (uint64_t)(uintptr_t)&a10);                 /* nur 1.0 vorhanden */
    CHECK(uefi_find_rsdp(t, 1) == 0);                                         /* keine ACPI-Tabelle */
    CHECK(uefi_find_rsdp(0, 5) == 0 && uefi_find_rsdp(t, 0) == 0);
    t[2].VendorTable = 0;                                                     /* NULL-Zeiger ignorieren */
    CHECK(uefi_find_rsdp(t, 3) == (uint64_t)(uintptr_t)&a10);

    printf(fails ? "uefi_info: FEHLER (%d)\n" : "uefi_info: OK\n", fails);
    return fails != 0;
}
