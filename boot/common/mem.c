/*
 * Minimale mem*-Funktionen fuer den Loader (keine libc).
 *
 * memcpy/memset/memmove sind bewusst mit "rep movsb/stosb" geschrieben statt
 * als C-Schleife: GCC und Clang erkennen Kopierschleifen und ersetzen sie
 * durch einen Aufruf von memcpy -- also von sich selbst (Endlosrekursion).
 * Inline-Assembler kann der Optimierer nicht umschreiben.
 * (ERMS-CPUs machen "rep movsb" schnell; fuer einen Loader ist es ohnehin egal.)
 */
#include "mem.h"

void *memcpy(void *dst, const void *src, size_t n)
{
    void *ret = dst;
    __asm__ volatile("rep movsb" : "+D"(dst), "+S"(src), "+c"(n) : : "memory");
    return ret;
}

void *memmove(void *dst, const void *src, size_t n)
{
    void *ret = dst;
    if (dst == src || n == 0) return ret;
    if ((uintptr_t)dst < (uintptr_t)src || (uintptr_t)dst >= (uintptr_t)src + n) {
        __asm__ volatile("rep movsb" : "+D"(dst), "+S"(src), "+c"(n) : : "memory");
    } else {                                    /* Ziel ueberlappt hinten -> rueckwaerts */
        dst = (char *)dst + n - 1;
        src = (const char *)src + n - 1;
        __asm__ volatile("std\n\trep movsb\n\tcld" : "+D"(dst), "+S"(src), "+c"(n) : : "memory");
    }
    return ret;
}

void *memset(void *dst, int c, size_t n)
{
    void *ret = dst;
    __asm__ volatile("rep stosb" : "+D"(dst), "+c"(n) : "a"(c) : "memory");
    return ret;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = a, *y = b;
    for (; n; n--, x++, y++)
        if (*x != *y) return *x < *y ? -1 : 1;
    return 0;
}

