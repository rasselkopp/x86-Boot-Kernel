#ifndef BIOS_CONSOLE_H
#define BIOS_CONSOLE_H
#include <stdint.h>
void con_putc(char c);
void con_puts(const char *s);
void con_puthex(uint64_t v);
#endif
