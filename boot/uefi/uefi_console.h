/* Kleine Ausgabehilfen fuer die neuen Module (loader.c hat seine eigenen). */
#ifndef UEFI_CONSOLE_H
#define UEFI_CONSOLE_H
#include "efi.h"

void uc_init(EFI_SYSTEM_TABLE *st);
void uc_puts(const CHAR16 *s);
void uc_ascii(const char *s);
void uc_hex(UINT64 v);
void uc_dec(UINT64 v);
__attribute__((noreturn)) void uc_fail(const CHAR16 *msg, EFI_STATUS status);

#endif
