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
#endif
