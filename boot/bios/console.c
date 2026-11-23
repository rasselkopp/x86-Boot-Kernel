/* Debug-Ausgabe von Stage 2 (Long Mode): COM1 + VGA-Textmodus (identity-gemappt). */
#include "console.h"

static volatile uint16_t *const vga = (volatile uint16_t *)0xB8000;
static unsigned vga_pos;

void con_putc(char c)
{
    if (c == '\n') vga_pos = (vga_pos / 80 + 1) * 80;
    else           vga[vga_pos++] = (uint16_t)(0x0700 | (uint8_t)c);

    if (vga_pos >= 80 * 25) {
        for (unsigned i = 0; i < 80 * 24; i++) vga[i] = vga[i + 80];
        for (unsigned i = 80 * 24; i < 80 * 25; i++) vga[i] = 0x0720;
        vga_pos = 80 * 24;
    }
}

void con_puts(const char *s) { while (*s) con_putc(*s++); }

void con_puthex(uint64_t v)
{
    static const char hex[] = "0123456789ABCDEF";
    con_puts("0x");
    for (int i = 60; i >= 0; i -= 4) con_putc(hex[(v >> i) & 0xF]);
}
