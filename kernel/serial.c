#include "serial.h"
#include "io.h"

#define COM1 0x3F8

void serial_init(void)
{
    outb(COM1 + 1, 0x00);   /* Interrupts aus          */
    outb(COM1 + 3, 0x80);   /* DLAB an                 */
    outb(COM1 + 0, 0x01);   /* 115200 Baud (Divisor 1) */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);   /* 8N1                     */
    outb(COM1 + 2, 0xC7);   /* FIFO                    */
    outb(COM1 + 4, 0x0B);
}

void serial_putc(char c)
{
    /* Mit Timeout: ohne UART (Laptop, Desktop) darf nichts haengen. */
    for (unsigned t = 0; t < 100000 && !(inb(COM1 + 5) & 0x20); t++) { }
    if (c == '\n') outb(COM1, '\r');
    outb(COM1, (uint8_t)c);
}

void serial_puts(const char *s) { while (*s) serial_putc(*s++); }

void serial_puthex(uint64_t v)
{
    static const char hex[] = "0123456789ABCDEF";
    serial_puts("0x");
    for (int i = 60; i >= 0; i -= 4) serial_putc(hex[(v >> i) & 0xF]);
}

void serial_putdec(uint64_t v)
{
    char buf[21];
    int i = 20;
    buf[i] = 0;
    do { buf[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    serial_puts(&buf[i]);
}
