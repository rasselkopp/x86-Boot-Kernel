/* Host-Test: Kodierung von GDT/TSS-Deskriptoren und IDT-Gates. */
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include "gdt_desc.h"
#include "idt_gate.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void)
{
    /* ---- feste Segmentdeskriptoren: Bytes einzeln nach SDM Vol. 3A, Abb. 3-8 zerlegt ---- */
    uint8_t d[8];
    uint64_t v = GDT_KERNEL_CODE64; memcpy(d, &v, 8);
    CHECK(d[5] == 0x9A);                         /* P=1, DPL=0, S=1, Typ 0xA = Code, lesbar     */
    CHECK((d[6] & 0x20) && !(d[6] & 0x40));      /* L=1 (64 Bit), D=0 -- beides zugleich waere #GP */
    CHECK((d[6] & 0x80));                        /* G=1 */
    v = GDT_KERNEL_DATA; memcpy(d, &v, 8);
    CHECK(d[5] == 0x92);                         /* P=1, DPL=0, S=1, Typ 0x2 = Daten, schreibbar */
    CHECK((d[6] & 0x40) && !(d[6] & 0x20));      /* D/B=1, L=0 */

    /* ---- TSS-Deskriptor ---- */
    uint64_t t[2];
    gdt_make_tss_desc(0xFFFFFFFF80345678ULL, 0x67, t);
    uint8_t b[16]; memcpy(b, t, 16);
    CHECK(b[0] == 0x67 && b[1] == 0x00);                                    /* Limit 15..0 */
    CHECK(b[2] == 0x78 && b[3] == 0x56 && b[4] == 0x34);                    /* Basis 23..0  */
    CHECK(b[5] == 0x89);                                                    /* P=1, Typ 9: 64-Bit-TSS (available) */
    CHECK((b[6] & 0x0F) == 0 && (b[6] & 0xF0) == 0);                        /* Limit 19..16, Flags 0 */
    CHECK(b[7] == 0x80);                                                    /* Basis 31..24 */
    CHECK(b[8] == 0xFF && b[9] == 0xFF && b[10] == 0xFF && b[11] == 0xFF);  /* Basis 63..32 */
    CHECK(b[12] == 0 && b[13] == 0 && b[14] == 0 && b[15] == 0);            /* reserviert */

    gdt_make_tss_desc(0x0000000012345678ULL, 0xABCDE, t);                   /* grosses Limit: Bits 19..16 */
    memcpy(b, t, 16);
    CHECK(b[0] == 0xDE && b[1] == 0xBC && (b[6] & 0x0F) == 0x0A);
    CHECK(b[7] == 0x12 && b[8] == 0 && b[11] == 0);

    /* ---- Strukturgroessen ---- */
    CHECK(sizeof(struct tss64) == 104);
    CHECK(offsetof(struct tss64, rsp) == 4);
    CHECK(offsetof(struct tss64, ist) == 36);                               /* SDM Abb. 7-11: IST1 bei 0x24 */
    CHECK(offsetof(struct tss64, iopb_offset) == 102);
    CHECK(sizeof(struct dt_ptr) == 10);

    /* ---- IDT-Gate ---- */
    struct idt_entry e;
    idt_make_gate(&e, 0xFFFFFFFF80123456ULL, SEL_KERNEL_CODE, 1, IDT_GATE_INTERRUPT);
    uint8_t g[16]; memcpy(g, &e, 16);
    CHECK(g[0] == 0x56 && g[1] == 0x34);                                    /* Offset 15..0  */
    CHECK(g[2] == 0x08 && g[3] == 0x00);                                    /* Selektor      */
    CHECK(g[4] == 0x01);                                                    /* IST = 1       */
    CHECK(g[5] == 0x8E);                                                    /* P, Interrupt Gate */
    CHECK(g[6] == 0x12 && g[7] == 0x80);                                    /* Offset 31..16 */
    CHECK(g[8] == 0xFF && g[9] == 0xFF && g[10] == 0xFF && g[11] == 0xFF);  /* Offset 63..32 */
    CHECK(g[12] == 0 && g[13] == 0 && g[14] == 0 && g[15] == 0);
    CHECK(idt_gate_handler(&e) == 0xFFFFFFFF80123456ULL);                   /* Rueckrechnung */

    idt_make_gate(&e, 0x1000, SEL_KERNEL_CODE, 0xFF, IDT_GATE_TRAP);        /* IST wird auf 3 Bit begrenzt */
    CHECK(e.ist == 7 && e.type_attr == 0x8F);

    e.type_attr &= 0x7F;                                                    /* "disable_vector": P-Bit weg */
    CHECK(e.type_attr == 0x0F);

    /* ---- Selektoren ---- */
    CHECK(SEL_KERNEL_CODE == 1 * 8 && SEL_KERNEL_DATA == 2 * 8 && SEL_TSS == 3 * 8);

    printf(fails ? "gdt_idt: FEHLER (%d)\n" : "gdt_idt: OK\n", fails);
    return fails != 0;
}
