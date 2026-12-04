#include "uefi_info.h"
#include "mem.h"

static int guid_eq(const EFI_GUID *a, const EFI_GUID *b)
{
    return memcmp(a, b, sizeof(EFI_GUID)) == 0;
}

/* Lage einer zusammenhaengenden Bitmaske: Position (niedrigstes Bit) und Breite. */
static void mask_to_pos_size(uint32_t mask, uint8_t *pos, uint8_t *size)
{
    if (mask == 0) { *pos = 0; *size = 0; return; }
    *pos  = (uint8_t)__builtin_ctz(mask);
    *size = (uint8_t)__builtin_popcount(mask);
}

int uefi_gop_to_fb(const EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info, UINT64 base,
                   struct fb_info *out)
{
    if (!info || !out || base == 0) return -1;

    struct fb_info fb;
    memset(&fb, 0, sizeof fb);
    fb.addr   = base;
    fb.width  = info->HorizontalResolution;
    fb.height = info->VerticalResolution;
    fb.bpp    = 32;
    fb.pitch  = info->PixelsPerScanLine * 4;       /* Bytes je Zeile: PixelsPerScanLine, nicht Breite! */

    switch (info->PixelFormat) {
    case PixelRedGreenBlueReserved8BitPerColor:    /* Byte 0 = R  -> Bit 0..7 = R */
        fb.red_pos = 0;  fb.red_size = 8;
        fb.green_pos = 8; fb.green_size = 8;
        fb.blue_pos = 16; fb.blue_size = 8;
        break;
    case PixelBlueGreenRedReserved8BitPerColor:    /* Byte 0 = B  -> Bit 0..7 = B */
        fb.blue_pos = 0;  fb.blue_size = 8;
        fb.green_pos = 8; fb.green_size = 8;
        fb.red_pos = 16;  fb.red_size = 8;
        break;
    case PixelBitMask:
        mask_to_pos_size(info->PixelInformation.RedMask,   &fb.red_pos,   &fb.red_size);
        mask_to_pos_size(info->PixelInformation.GreenMask, &fb.green_pos, &fb.green_size);
        mask_to_pos_size(info->PixelInformation.BlueMask,  &fb.blue_pos,  &fb.blue_size);
        if (!fb.red_size || !fb.green_size || !fb.blue_size) return -1;
        break;
    default:                                       /* PixelBltOnly u.a. */
        return -1;
    }

    *out = fb;
    return 0;
}

static uint32_t scale(uint8_t c, uint8_t size, uint8_t pos)
{
    uint32_t v = size >= 8 ? (uint32_t)c << (size - 8) : (uint32_t)c >> (8 - size);
    return v << pos;
}

uint32_t fb_pack(const struct fb_info *fb, uint8_t r, uint8_t g, uint8_t b)
{
    return scale(r, fb->red_size,   fb->red_pos)
         | scale(g, fb->green_size, fb->green_pos)
         | scale(b, fb->blue_size,  fb->blue_pos);
}

uint64_t uefi_find_rsdp(const EFI_CONFIGURATION_TABLE *tables, UINTN count)
{
    uint64_t v1 = 0;
    for (UINTN i = 0; tables && i < count; i++) {
        if (!tables[i].VendorTable) continue;
        if (guid_eq(&tables[i].VendorGuid, &EFI_ACPI_20_TABLE_GUID))
            return (uint64_t)(uintptr_t)tables[i].VendorTable;          /* 2.0 gewinnt sofort */
        if (guid_eq(&tables[i].VendorGuid, &EFI_ACPI_10_TABLE_GUID) && !v1)
            v1 = (uint64_t)(uintptr_t)tables[i].VendorTable;            /* 1.0 als Reserve merken */
    }
    return v1;
}
