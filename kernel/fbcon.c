/*
 * fbcon.c -- minimales Statusbild ueber den Framebuffer aus boot_info.
 *
 * Voraussetzung: Die Page Tables des Loaders sind noch aktiv (Identity-Map
 * 0..4 GiB). Liegt der Framebuffer darueber, kann dieser Code ihn nicht
 * erreichen -- dann muss der Kernel ihn zuerst selbst mappen (spaeter).
 */
#include <stdint.h>
#include "fbcon.h"
#include "font_hex.h"

#ifndef FBCON_MAX_ADDR
#define FBCON_MAX_ADDR 0x100000000ULL      /* Ende der Identity-Map des Loaders */
#endif

struct canvas {
    volatile uint32_t *px;
    uint32_t stride;                       /* Pixel pro Zeile (pitch / 4) */
    uint32_t w, h;
    const struct fb_info *fb;
};

static uint32_t scale_chan(uint8_t c, uint8_t size, uint8_t pos)
{
    uint32_t v = size >= 8 ? (uint32_t)c << (size - 8) : (uint32_t)c >> (8 - size);
    return v << pos;
}

static uint32_t rgb(const struct canvas *cv, uint8_t r, uint8_t g, uint8_t b)
{
    const struct fb_info *f = cv->fb;
    return scale_chan(r, f->red_size, f->red_pos) | scale_chan(g, f->green_size, f->green_pos)
         | scale_chan(b, f->blue_size, f->blue_pos);
}

static void fill_rect(const struct canvas *cv, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color)
{
    for (uint32_t j = 0; j < h && y + j < cv->h; j++)
        for (uint32_t i = 0; i < w && x + i < cv->w; i++)
            cv->px[(uint64_t)(y + j) * cv->stride + x + i] = color;
}

static void draw_digit(const struct canvas *cv, uint32_t x, uint32_t y, uint32_t s, unsigned d, uint32_t color)
{
    for (unsigned row = 0; row < 7; row++)
        for (unsigned col = 0; col < 5; col++)
            if (font_hex[d & 15][row] & (1u << (4 - col)))
                fill_rect(cv, x + col * s, y + row * s, s, s, color);
}

/* 'ndigits' Hex-Ziffern von 'value', hoechstwertige zuerst. Rueckgabe: Breite in Pixel. */
static uint32_t draw_hex(const struct canvas *cv, uint32_t x, uint32_t y, uint32_t s,
                         uint64_t value, unsigned ndigits, uint32_t color)
{
    for (unsigned i = 0; i < ndigits; i++)
        draw_digit(cv, x + i * 6 * s, y, s, (unsigned)(value >> (4 * (ndigits - 1 - i))) & 15, color);
    return ndigits * 6 * s;
}

/* Nur zeichnen, was wir sicher beschreiben koennen (sonst waere ein Fehler hier
 * selbst wieder eine Exception, ausgerechnet im Panic-Pfad). */
static int canvas_init(struct canvas *cv, const struct fb_info *f)
{
    if (!f || f->addr == 0 || f->bpp != 32 || f->width < 64 || f->height < 64 || f->pitch < f->width * 4)
        return 0;
    uint64_t bytes = (uint64_t)f->pitch * f->height;
    if (f->addr + bytes < f->addr || f->addr + bytes > FBCON_MAX_ADDR)
        return 0;
    cv->px = (volatile uint32_t *)(uintptr_t)f->addr;
    cv->stride = f->pitch / 4;
    cv->w = f->width;
    cv->h = f->height;
    cv->fb = f;
    return 1;
}

static void flush_framebuffer(void)
{
#ifndef FBCON_HOST_TEST
    /* Der Framebuffer ist hier write-back gemappt (Identity-Map des Loaders). Ohne
     * Rueckschreiben koennten Zeilen im Cache haengen bleiben und nie im Bild ankommen.
     * Spaeter: PAT/Write-Combining statt wbinvd. */
    __asm__ volatile("wbinvd" ::: "memory");
#endif
}

int fbcon_status_screen(const struct boot_info *bi)
{
    const struct fb_info *f = &bi->fb;
    struct canvas cv;
    if (!canvas_init(&cv, f)) return 0;

    uint32_t s = f->width >= 1600 ? 8 : f->width >= 1000 ? 6 : 4;       /* Pixel je Font-Punkt */
    uint32_t bg = rgb(&cv, 16, 24, 64), fg = rgb(&cv, 255, 255, 255);

    fill_rect(&cv, 0, 0, f->width, f->height, bg);

    /* Zeile 0: Gesamtstatus. Gruen = boot_info gueltig (Magic und Groesse), Rot = ungueltig. */
    int ok = bi->magic == BOOTINFO_MAGIC && bi->size == sizeof *bi;
    uint32_t margin = 2 * s, y = margin;
    fill_rect(&cv, margin, y, 12 * s, 7 * s, ok ? rgb(&cv, 0, 200, 0) : rgb(&cv, 220, 0, 0));
    y += 10 * s;

    /* Weitere Zeilen: farbiger Marker + Wert. Die Reihenfolge ist fest (siehe README). */
    struct { uint8_t r, g, b; uint64_t value; unsigned digits; } rows[] = {
        { 255,  64,  64, bi->boot_method,   1 },    /* rot:     1 = BIOS, 2 = UEFI        */
        { 255, 220,  64, bi->mem_map_count, 4 },    /* gelb:    Anzahl Memory-Map-Eintraege */
        {  64, 220, 255, bi->rsdp,         16 },    /* cyan:    ACPI-RSDP (phys.)          */
        { 255,  64, 255, bi->kernel_phys,  16 },    /* magenta: Kernel physisch            */
        { 255, 160,  32, bi->fb.pitch,      4 },    /* orange:  Pitch in Byte              */
    };
    for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        fill_rect(&cv, margin, y, 7 * s, 7 * s, rgb(&cv, rows[i].r, rows[i].g, rows[i].b));
        draw_hex(&cv, margin + 9 * s, y, s, rows[i].value, rows[i].digits, fg);
        y += 10 * s;
    }

    flush_framebuffer();
    return 1;
}

/*
 * Panic-Bild: roter Hintergrund, darauf die Werte der Exception als Hex-Zahlen.
 * Zeilen (Markerfarbe -> Bedeutung):  weiss = Vektor, gelb = Fehlercode,
 * cyan = RIP (Adresse der fehlerhaften Instruktion), magenta = CR2 (Zugriffsadresse
 * bei #PF), orange = RSP.
 */
int fbcon_panic_screen(const struct fb_info *f, uint64_t vector, uint64_t error_code,
                       uint64_t rip, uint64_t cr2, uint64_t rsp)
{
    struct canvas cv;
    if (!canvas_init(&cv, f)) return 0;

    uint32_t s = f->width >= 1600 ? 8 : f->width >= 1000 ? 6 : 4;
    uint32_t bg = rgb(&cv, 150, 0, 0), fg = rgb(&cv, 255, 255, 255);
    fill_rect(&cv, 0, 0, f->width, f->height, bg);

    uint32_t margin = 2 * s, y = margin;
    struct { uint8_t r, g, b; uint64_t value; unsigned digits; } rows[] = {
        { 255, 255, 255, vector,      2 },
        { 255, 220,  64, error_code, 16 },
        {  64, 220, 255, rip,        16 },
        { 255,  64, 255, cr2,        16 },
        { 255, 160,  32, rsp,        16 },
    };
    for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        fill_rect(&cv, margin, y, 7 * s, 7 * s, rgb(&cv, rows[i].r, rows[i].g, rows[i].b));
        draw_hex(&cv, margin + 9 * s, y, s, rows[i].value, rows[i].digits, fg);
        y += 10 * s;
    }
    flush_framebuffer();
    return 1;
}
