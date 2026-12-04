/*
 * uefi_info.h -- UEFI-Hardwareinfos -> boot_info-Felder (reine Rechenfunktionen,
 * rufen keine UEFI-Dienste auf, sind also auch nach ExitBootServices() nutzbar).
 */
#ifndef UEFI_INFO_H
#define UEFI_INFO_H

#include "efi.h"
#include "bootinfo.h"

/*
 * GOP-Modus -> struct fb_info.
 * Rueckgabe: 0 = ok, -1 = kein direkt beschreibbarer Framebuffer
 *            (PixelBltOnly, Basisadresse 0 oder unbekanntes Format).
 * Es wird 32 Bit pro Pixel angenommen (alle in der Praxis vorkommenden Formate).
 */
int uefi_gop_to_fb(const EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info, UINT64 base,
                   struct fb_info *out);

/* Farbe (je 0..255) in den Pixelwert dieses Framebuffers umrechnen. */
uint32_t fb_pack(const struct fb_info *fb, uint8_t r, uint8_t g, uint8_t b);

/* ACPI-RSDP aus der ConfigurationTable: bevorzugt ACPI 2.0, sonst 1.0, sonst 0. */
uint64_t uefi_find_rsdp(const EFI_CONFIGURATION_TABLE *tables, UINTN count);

#endif
