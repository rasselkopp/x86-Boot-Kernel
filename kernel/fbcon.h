#ifndef FBCON_H
#define FBCON_H
#include "bootinfo.h"

/*
 * Statusbild auf dem Framebuffer: zeigt wichtige boot_info-Werte als Hex-Zahlen.
 * Rueckgabe 1 = gezeichnet, 0 = kein (nutzbarer) Framebuffer.
 *
 * Gedacht fuer den ersten Start auf echter Hardware, wo es keinen VGA-Text und
 * meist keine serielle Schnittstelle gibt.
 */
int fbcon_status_screen(const struct boot_info *bi);

/*
 * Panic-Bild bei einer unbehandelten Exception (rot). Rueckgabe wie oben.
 * Greift nur auf den Framebuffer zu, wenn er sicher erreichbar ist.
 */
int fbcon_panic_screen(const struct fb_info *fb, uint64_t vector, uint64_t error_code,
                       uint64_t rip, uint64_t cr2, uint64_t rsp);
#endif
