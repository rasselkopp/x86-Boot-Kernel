/*
 * bootlayout.h -- feste physische Adressen des BIOS-Boot-Pfads
 *
 * ACHTUNG: Nur Zeilen der Form  "#define NAME WERT"  (WERT = Dezimal- oder
 * Hex-Zahl ohne Suffix). Das Makefile erzeugt daraus build/bootlayout.inc
 * fuer NASM. So gibt es genau EINE Quelle der Wahrheit fuer C und Assembler.
 *
 *  0x00000500  boot_info            (192 Byte reserviert)
 *  0x000005C0  stage2_args          (64 Byte reserviert)
 *  0x00000600  Memory Map           (bis 0x00000F60, MEMMAP_MAX Eintraege)
 *  0x00002000  ... Stack waechst von 0x7C00 nach unten
 *  0x00007C00  Stage 1 (MBR)
 *  0x00007E00  Stage 2 (asm)        --> 0x0000A000 Stage 2 (C), bis 0x0000FE00
 *  0x00010000  Bounce-Buffer 64 KiB (INT 13h liest hierhin)
 *  0x00020000  Boot-Page-Tables     (3 Seiten, nur bis zum C-Teil von Stage 2)
 *  0x00030000  Final-Page-Tables    (7 Seiten, werden an den Kernel uebergeben)
 *  0x00100000  Kernel (physisch)
 *  0x00400000  Staging: ELF-Datei wie von FAT32 gelesen
 */
#ifndef BOOTLAYOUT_H
#define BOOTLAYOUT_H

#define BOOTINFO_ADDR      0x00000500
#define STAGE2_ARGS_ADDR   0x000005C0
#define MEMMAP_ADDR        0x00000600
#define MEMMAP_MAX         100			/* Achtung muss offen sein */

#define BOOT_STACK_TOP     0x00007C00
#define STAGE1_ADDR        0x00007C00
#define STAGE2_ADDR        0x00007E00
#define STAGE2C_ADDR       0x0000A000
#define STAGE2_LBA         1
#define STAGE2_SECTORS     64

#define BOUNCE_SEG         0x1000
#define BOUNCE_ADDR        0x00010000

#define BOOT_PT_ADDR       0x00020000
#define FINAL_PT_ADDR      0x00030000

#define STAGING_ADDR       0x00400000
#define STAGING_MAX        0x00800000

#define KERNEL_PHYS_MIN    0x00100000
#define KERNEL_PHYS_MAX    0x40000000

#define PART_START_LBA     2048

#endif
