/* Host-Test: rendert das Panic-Bild als PPM. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fbcon.h"
int main(int argc, char **argv)
{
    uint32_t w = 1280, h = 800, pps = 1344;
    uint32_t *buf = calloc((size_t)pps * h, 4);
    struct fb_info fb;
    memset(&fb, 0, sizeof fb);
    fb.addr = (uint64_t)(uintptr_t)buf; fb.width = w; fb.height = h; fb.pitch = pps * 4; fb.bpp = 32;
    fb.red_pos = 16; fb.green_pos = 8; fb.blue_pos = 0; fb.red_size = fb.green_size = fb.blue_size = 8;
    int r = fbcon_panic_screen(&fb, 0x0E, 0x02, 0xFFFFFFFF80100123ULL, 0xFFFF800000000000ULL, 0xFFFFFFFF80105FF0ULL);
    printf("panic -> %d\n", r);
    fb.addr = 0;
    if (fbcon_panic_screen(&fb, 0, 0, 0, 0, 0) != 0) { printf("FAIL: addr=0 muss 0 liefern\n"); return 1; }
    if (fbcon_panic_screen(NULL, 0, 0, 0, 0, 0) != 0) { printf("FAIL: NULL muss 0 liefern\n"); return 1; }
    if (argc > 1) {
        FILE *f = fopen(argv[1], "wb");
        fprintf(f, "P6\n%u %u\n255\n", w, h);
        for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++) {
            uint32_t p = buf[(size_t)y * pps + x];
            fputc((p >> 16) & 255, f); fputc((p >> 8) & 255, f); fputc(p & 255, f);
        }
        fclose(f);
    }
    free(buf);
    return r ? 0 : 1;
}
