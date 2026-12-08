#include "uefi_console.h"

static EFI_SYSTEM_TABLE *g_st;

void uc_init(EFI_SYSTEM_TABLE *st) { g_st = st; }

void uc_puts(const CHAR16 *s) { g_st->ConOut->OutputString(g_st->ConOut, s); }

void uc_ascii(const char *s)
{
    CHAR16 c[2] = { 0, 0 };
    while (*s) { c[0] = (CHAR16)(uint8_t)*s++; uc_puts(c); }
}

void uc_hex(UINT64 v)
{
    static const char d[] = "0123456789ABCDEF";
    CHAR16 b[19];
    b[0] = '0'; b[1] = 'x';
    for (int i = 0; i < 16; i++) b[2 + i] = d[(v >> (60 - 4 * i)) & 0xF];
    b[18] = 0;
    uc_puts(b);
}

void uc_dec(UINT64 v)
{
    CHAR16 b[21];
    int i = 20;
    b[i] = 0;
    do { b[--i] = (CHAR16)('0' + v % 10); v /= 10; } while (v);
    uc_puts(&b[i]);
}

void uc_fail(const CHAR16 *msg, EFI_STATUS status)
{
    uc_puts(u"FEHLER: "); uc_puts(msg); uc_puts(u" status="); uc_hex(status); uc_puts(u"\r\n");
    for (;;) __asm__ volatile("hlt");
}
