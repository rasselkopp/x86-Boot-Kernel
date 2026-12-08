/*
 * handoff.c -- Schritt 6: Uebergabe an den Kernel vorbereiten (ohne zu springen).
 */
#include "handoff.h"
#include "uefi_console.h"
#include "paging.h"
#include "mem.h"

extern const uint8_t handoff_start[], handoff_end[];      /* handoff.asm */

#define LOW_LIMIT   0x3FFFFFFFULL         /* hoechste erlaubte Endadresse: 1 GiB - 1 */
#define STACK_PAGES 4

uint64_t handoff_alloc_low(EFI_SYSTEM_TABLE *st, UINT32 mem_type, UINTN pages, const CHAR16 *what)
{
    /* AllocateMaxAddress: "Memory" ist die HOECHSTE erlaubte Endadresse der Reservierung. */
    UINT64 addr = LOW_LIMIT;
    EFI_STATUS s = st->BootServices->AllocatePages(AllocateMaxAddress, mem_type, pages, &addr);
    if (EFI_ERROR(s)) uc_fail(what, s);
    memset((void *)(uintptr_t)addr, 0, pages * 4096);      /* AllocatePages liefert KEINEN genullten Speicher */
    return addr;
}

/* ---- Mapping-Selbsttest ---- */
static int g_checked, g_bad;

static void expect_map(uint64_t cr3, const CHAR16 *what, uint64_t va, uint64_t expect_pa)
{
    uint64_t pa = 0;
    int ok = paging_translate(cr3, va, &pa) && pa == expect_pa;
    g_checked++;
    if (!ok) {
        g_bad++;
        uc_puts(u"  Mapping FALSCH: "); uc_puts(what);
        uc_puts(u"  va="); uc_hex(va); uc_puts(u" erwartet "); uc_hex(expect_pa);
        uc_puts(u"\r\n");
    }
}

void handoff_prepare(const struct handoff_params *p, struct handoff_ctx *ctx)
{
    EFI_SYSTEM_TABLE *st = p->st;
    uc_init(st);

    /* ---- 1. Speicher: alles unter 1 GiB (Higher-Half-Fenster des Kernels) ---- */
    uint64_t bi_addr     = handoff_alloc_low(st, EfiLoaderData, 1,            u"boot_info");
    uint64_t pt_addr     = handoff_alloc_low(st, EfiLoaderData, PAGING_TABLE_PAGES, u"Page Tables");
    uint64_t stack_addr  = handoff_alloc_low(st, EfiLoaderData, STACK_PAGES,  u"Stack");
    /* LoaderCode, nicht LoaderData: Datenseiten koennen von der Firmware als NX
     * gemappt sein -- dann waere der Stub nicht ausfuehrbar. */
    uint64_t stub_addr   = handoff_alloc_low(st, EfiLoaderCode, 1,            u"Stub-Seite");

    /* ---- 2. Page Tables (identisch zum BIOS-Weg: gemeinsamer Code) ---- */
    uint64_t cr3 = paging_build_boot_tables((void *)(uintptr_t)pt_addr);

    /* ---- 3. Stub-Seite: Code, GDT, GDTR, struct handoff ---- */
    size_t stub_len = (size_t)(handoff_end - handoff_start);
    if (stub_len > HANDOFF_STUB_MAX) uc_fail(u"Stub zu gross", stub_len);
    memcpy((void *)(uintptr_t)stub_addr, handoff_start, stub_len);

    uint64_t *gdt = (uint64_t *)(uintptr_t)(stub_addr + HANDOFF_GDT_OFF);
    gdt[0] = 0;
    gdt[1] = 0x00AF9A000000FFFFULL;           /* 0x08: Code, 64 Bit (L=1) */
    gdt[2] = 0x00CF92000000FFFFULL;           /* 0x10: Daten */

    uint8_t *gdtr = (uint8_t *)(uintptr_t)(stub_addr + HANDOFF_GDTR_OFF);
    uint16_t limit = 3 * 8 - 1;
    uint64_t base  = stub_addr + HANDOFF_GDT_OFF;
    memcpy(gdtr, &limit, 2);
    memcpy(gdtr + 2, &base, 8);

    struct handoff *h = (struct handoff *)(uintptr_t)(stub_addr + HANDOFF_STRUCT_OFF);
    h->cr3       = cr3;
    h->gdtr      = stub_addr + HANDOFF_GDTR_OFF;
    h->entry     = p->kernel.entry;
    h->bootinfo  = bi_addr;
    h->stack_top = stack_addr + (uint64_t)STACK_PAGES * 4096;

    /* ---- 4. boot_info (mem_map folgt erst mit der FINALEN Memory Map in Schritt 7) ---- */
    struct boot_info *bi = (struct boot_info *)(uintptr_t)bi_addr;
    bi->magic       = BOOTINFO_MAGIC;
    bi->version     = BOOTINFO_VERSION;
    bi->size        = sizeof *bi;
    bi->boot_method = BOOT_METHOD_UEFI;
    if (p->fb) bi->fb = *p->fb;
    bi->rsdp        = p->rsdp;
    bi->kernel_phys = p->kernel.phys_lo;
    bi->kernel_size = p->kernel.phys_hi - p->kernel.phys_lo;

    ctx->bi   = bi;
    ctx->cr3  = cr3;
    ctx->h    = h;
    ctx->stub = (void (EFIAPI *)(struct handoff *))(uintptr_t)stub_addr;

    /* ---- 5. Selbsttest: was der Kernel nach dem CR3-Wechsel braucht, muss gemappt sein ---- */
    g_checked = g_bad = 0;
    uint64_t k_lo = p->kernel.phys_lo, k_hi = p->kernel.phys_hi;
    expect_map(cr3, u"Kernel-Entry (Higher Half)", p->kernel.entry, p->kernel.entry - KERNEL_VIRT_BASE);
    expect_map(cr3, u"Kernel-Ende (Higher Half)",  KERNEL_VIRT_BASE + k_hi - 1, k_hi - 1);
    expect_map(cr3, u"Kernel (Identity)",          k_lo, k_lo);
    expect_map(cr3, u"boot_info (Identity)",       bi_addr, bi_addr);
    expect_map(cr3, u"boot_info (Higher Half)",    KERNEL_VIRT_BASE + bi_addr, bi_addr);
    expect_map(cr3, u"Stack",                      h->stack_top - 8, h->stack_top - 8);
    expect_map(cr3, u"Stub-Code",                  stub_addr, stub_addr);
    expect_map(cr3, u"Stub-Code (letztes Byte)",   stub_addr + stub_len - 1, stub_addr + stub_len - 1);
    expect_map(cr3, u"GDT/GDTR/handoff",           stub_addr + HANDOFF_STRUCT_OFF, stub_addr + HANDOFF_STRUCT_OFF);

    uc_puts(u"Handoff    : boot_info @ "); uc_hex(bi_addr);
    uc_puts(u"\r\n             Tabellen @ "); uc_hex(pt_addr);
    uc_puts(u", Stack @ "); uc_hex(stack_addr);
    uc_puts(u"\r\n             Stub @ "); uc_hex(stub_addr);
    uc_puts(u" ("); uc_dec(stub_len); uc_puts(u" Byte), CR3 = "); uc_hex(cr3);
    uc_puts(u"\r\n             Mapping-Selbsttest: "); uc_dec(g_checked - g_bad);
    uc_puts(u"/"); uc_dec(g_checked); uc_puts(u" ok\r\n");
    if (g_bad) uc_fail(u"Mapping-Selbsttest", g_bad);

    /* ---- 6. Warnungen: was die Identity-Map (0..4 GiB) NICHT abdeckt ---- */
    if (p->fb && p->fb->addr) {
        uint64_t fb_end = p->fb->addr + (uint64_t)p->fb->pitch * p->fb->height;
        if (fb_end > 0x100000000ULL) {
            uc_puts(u"Hinweis    : Framebuffer reicht ueber 4 GiB -> der Kernel muss ihn selbst mappen\r\n");
        }
    }
    if (p->rsdp >= 0x100000000ULL)
        uc_puts(u"Hinweis    : RSDP liegt ueber 4 GiB -> der Kernel muss die ACPI-Tabellen selbst mappen\r\n");
}
