/*
 * exit.c -- Schritt 7: Boot Services verlassen und in den Kernel springen.
 */
#include "handoff.h"
#include "uefi_memmap.h"
#include "uefi_console.h"

#define EXIT_DELAY_US   5000000ULL     /* 5 s Pause, damit die letzte Ausgabe lesbar bleibt (0 = keine) */
#define EXIT_TRIES      8

__attribute__((noreturn))
void uefi_exit_and_jump(EFI_HANDLE image, EFI_SYSTEM_TABLE *st, struct handoff_ctx *ctx)
{
    EFI_BOOT_SERVICES *bs = st->BootServices;
    UINTN map_size = 0, map_key = 0, desc_size = 0;
    UINT32 desc_ver = 0;

    /* 1. Groesse erfragen, dann ALLE Puffer anlegen (jede Allokation aendert die Map!). */
    EFI_STATUS s = bs->GetMemoryMap(&map_size, 0, &map_key, &desc_size, &desc_ver);
    if (s != EFI_BUFFER_TOO_SMALL) uc_fail(u"GetMemoryMap(Groesse)", s);

    UINTN n_est   = map_size / desc_size + 32;                 /* Reserve */
    UINTN raw_cap = n_est * desc_size;

    void *raw;
    s = bs->AllocatePool(EfiLoaderData, raw_cap, &raw);
    if (EFI_ERROR(s)) uc_fail(u"AllocatePool(Map)", s);

    /* Das Ergebnis geht an den Kernel -> unter 1 GiB. */
    uint64_t out_addr = handoff_alloc_low(st, EfiLoaderData,
                                          (n_est * sizeof(struct mem_entry) + 4095) >> 12, u"mem_map");
    struct mem_entry *out = (struct mem_entry *)(uintptr_t)out_addr;

    /* 2. Letzte Ausgabe. Danach NICHTS mehr ausgeben oder allokieren. */
    uc_puts(u"ExitBootServices: Sprung in den Kernel");
    if (EXIT_DELAY_US) { uc_puts(u" in 5 s\r\n"); bs->Stall(EXIT_DELAY_US); }
    else uc_puts(u"\r\n");

    /* 3. Map holen + umrechnen + Exit. Aendert sich die Map dazwischen (die Firmware
     *    darf das, z.B. durch Ereignisse beim Verlassen), ist der MapKey ungueltig:
     *    EFI_INVALID_PARAMETER -> alles noch einmal. Fehler vor dem Exit duerfen
     *    ausgegeben werden: die Boot Services existieren ja noch. */
    uint32_t count = 0;
    int exited = 0;
    for (int attempt = 0; attempt < EXIT_TRIES && !exited; attempt++) {
        map_size = raw_cap;
        s = bs->GetMemoryMap(&map_size, raw, &map_key, &desc_size, &desc_ver);
        if (EFI_ERROR(s)) uc_fail(u"GetMemoryMap(final)", s);

        int rc = uefi_memmap_convert(raw, map_size, desc_size, out, (uint32_t)n_est, &count);
        if (rc != 0) uc_fail(u"Memory-Map umrechnen", (EFI_STATUS)(int64_t)rc);

        s = bs->ExitBootServices(image, map_key);
        if (!EFI_ERROR(s)) exited = 1;
        else if (s != EFI_INVALID_PARAMETER) uc_fail(u"ExitBootServices", s);
    }
    if (!exited) uc_fail(u"ExitBootServices: Map aendert sich ununterbrochen", 0);

    /* ---- Ab hier KEIN UEFI-Dienst mehr (auch kein uc_*)! ---- */
    __asm__ volatile("cli" ::: "memory");

    /* Der MapKey war gueltig -> 'out' beschreibt genau die Map, die jetzt gilt. */
    ctx->bi->mem_map       = out_addr;
    ctx->bi->mem_map_count = count;

    ctx->stub(ctx->h);                  /* CR3, GDT, CS laden, in den Kernel springen */

    for (;;) __asm__ volatile("hlt");   /* nur erreichbar, wenn der Stub zurueckkehrt */
}
