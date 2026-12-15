#ifndef SERIAL_H
#define SERIAL_H
#include <stdint.h>

void serial_init(void);
void serial_putc(char c);
void serial_puts(const char *s);
void serial_puthex(uint64_t v);            /* 0x + 16 Ziffern */
void serial_putdec(uint64_t v);
#endif
