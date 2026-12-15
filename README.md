# MyKernel

x86-64-Lernkernel mit zwei unabhaengigen Bootloadern (BIOS und UEFI), die dem Kernel
denselben Zustand uebergeben. Sprachen: NASM und C (freestanding).

```
boot/bios/    MBR (stage1), Stage 2 (asm: Real Mode, A20, E820, FAT32; C: ELF laden)
boot/uefi/    BOOTX64.EFI (efi.asm Einstieg, C: Dateisystem, ELF, Memory Map, GOP, ACPI,
              handoff.asm Sprung-Stub)
boot/common/  gemeinsamer Loader-Code: elf64.c, memmap.c, paging.c, mem.c
include/      bootinfo.h (Vertrag Loader <-> Kernel), bootlayout.h (BIOS-Adressen)
kernel/       Kernel (entry.asm, kernel.c, gdt/idt/exceptions, serial, fbcon)
linker/       kernel.ld (Higher Half, p_paddr != p_vaddr)
tests/        Host-Tests (laufen auf dem Entwicklungsrechner)
```

## Disk-Image (Hybrid)

| LBA | Inhalt |
|---|---|
| 0 | MBR: Stage 1 + Partitionstabelle (Partition 1: Typ 0xEF, FAT32, ab LBA 2048) |
| 1 .. 64 | Stage 2 roh (nur BIOS) |
| 2048 .. | FAT32: `\KERNEL.ELF`, `\EFI\BOOT\BOOTX64.EFI` |

## Der Kernel-Vertrag (gilt fuer BEIDE Loader)

Beim Einsprung in `_start` (virtuelle Adresse `0xFFFFFFFF80100000`) gilt:

* 64-Bit-Modus, Paging an, **Interrupts aus**.
* **RDI** = *physische* Adresse von `struct boot_info` (System-V-ABI, 1. Argument).
* Page Tables des Loaders (`boot/common/paging.c`):
  * Identity-Map 0 .. 4 GiB (2-MiB-Seiten, write-back, kein NX),
  * Higher Half `0xFFFFFFFF80000000 + phys` fuer phys 0 .. 1 GiB.
* GDT, Page Tables und Stack stammen vom Loader und sind **nur geliehen**. Der Kernel
  installiert eigene (GDT/TSS/IDT: erledigt, Page Tables: offen) und darf diesen Speicher
  erst danach freigeben. Er liegt in der Memory Map als *reserviert*.
* `boot_info`, `mem_map` (und beim UEFI-Weg Page Tables und Stack) liegen **unter 1 GiB**,
  damit der Kernel sie ueber das Higher-Half-Fenster lesen kann.

### Was der Kernel NICHT annehmen darf
* **Die Identity-Map ist nur eine Starthilfe.** Framebuffer (`fb.addr`) und ACPI-Tabellen
  (`rsdp`) koennen ueber 4 GiB liegen. Der Kernel mappt sie selbst aus der physischen Adresse.
* **Keine feste Obergrenze fuer `mem_map_count`.** BIOS liefert <= 100 Eintraege, UEFI-Maschinen
  hatten im Test 22 bis 175.
* **Memory Map ist sortiert und zusammengefasst, aber nicht bereinigt.** Typen entsprechen E820
  (1 frei, 2 reserviert, 3 ACPI reclaim, 4 ACPI NVS, 5 defekt). Bereiche unter 1 MiB gelten als
  reserviert, auch wenn die Firmware sie als frei meldet.
* Ein Framebuffer existiert nur beim UEFI-Weg (`fb.addr != 0`). Der BIOS-Weg hat noch kein VBE.

### Zustand pro Weg

| | BIOS | UEFI |
|---|---|---|
| Kernel-Image | 1 MiB, aus FAT32 gelesen | 1 MiB, per `AllocatePages(AllocateAddress)` |
| Memory Map | E820 (normalisiert) | `GetMemoryMap` (umgerechnet, BootServices = frei) |
| Framebuffer | keiner | GOP, 32 bpp, Masken in `fb_info` |
| RSDP | Suche in EBDA / 0xE0000-0xFFFFF | `ConfigurationTable` (ACPI 2.0 bevorzugt) |

## Kernel-Start (kernel_main)

1. `serial_init`
2. `gdt_init`: GDT (Null, Code64 0x08, Daten 0x10, TSS 0x18) + TSS mit IST-Stacks
3. `idt_init`: Exceptions 0..31, Double Fault / NMI / Machine Check auf eigenen Stacks
4. `boot_info` pruefen, Statusbild, Memory Map ausgeben

### Statusbild (UEFI)
Gruener Balken = `boot_info` gueltig (rot = ungueltig). Darunter Marker + Hex-Wert:
rot `boot_method` (1 BIOS, 2 UEFI), gelb Anzahl Memory-Map-Eintraege, cyan RSDP,
magenta `kernel_phys`, orange Pitch.

### Panic-Bild (unbehandelte Exception)
Roter Hintergrund. Marker + Hex-Wert: weiss Vektor, gelb Fehlercode, cyan RIP,
magenta CR2 (Zugriffsadresse bei #PF), orange RSP. Klartext mit allen Registern
und Fehlercode-Auswertung auf der seriellen Konsole.

## Tests

```
make test                    # Loader-Bausteine, GDT/IDT-Kodierung, Stub-Layout
make clean && make KTEST=n run   # Exception absichtlich ausloesen (n = 1..6)
```
`KTEST`: 1 #DE, 2 #UD, 3 #PF, 4 #GP (Fehlercode 0x28), 5 #BP, 6 #DF (Handler fuer #PF entfernt).
Nach Aenderung von `KTEST` immer `make clean`, das Makefile verfolgt die Option nicht.

## Offen
* eigene Page Tables, physischer Speichermanager, Kernel-Heap
* echte Textkonsole (volle Schrift), VBE im BIOS-Pfad
* ACPI (MADT), APIC, PCI, AHCI/NVMe
