/*
 * PLATOTerm VBXE - hardware spike (Milestone 1)
 *
 * Standalone test program. It answers the questions the project plan
 * needs settled before any renderer work:
 *   1. Is VBXE present, which core, which register page?
 *   2. How many overlay lines are visible on this machine (NTSC/PAL)?
 *   3. Does a 512x512 master page in VRAM work, shown 1:1 (zoom) by
 *      pointing the XDL into it, and halved (overview) with a 512-byte step?
 *   4. Is the HR nibble order right (left pixel = high nibble)?
 *   5. How fast are blitter fills and CPU plotting/lines?
 *
 * Coordinates here are screen-style (y down). The real back-end will
 * flip PLATO's y-up coordinates.
 */

#include <atari.h>
#include <conio.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "vbxe.h"

volatile uint8_t *vb;
static uint8_t core_ver, core_rev, is_pal;

/* settings found with the view keys, shown on the menu */
static uint8_t view_top = 8;        /* XDL lines skipped before the overlay */
static uint16_t view_lines = 240;   /* overlay lines shown                  */

/* ------------------------------------------------------------------ */
/* Detection                                                           */
/* ------------------------------------------------------------------ */

static uint8_t probe(uint16_t base)
{
    volatile uint8_t *r = (volatile uint8_t *)base;
    volatile uint8_t *w = (volatile uint8_t *)MEMAC_WINDOW;
    uint8_t c = r[VB_VIDEO_CONTROL];
    uint8_t v = r[VB_XDL_ADR0];
    uint8_t ok;

    if ((c & 0x0F) != 0 || (c >> 4) != 1 || v == 0xFF)
        return 0;

    /* MEMAC round trip: RAM sentinel, then VRAM pattern, then RAM again */
    *w = 0x33;
    r[VB_MEMAC_CTRL] = MEMAC_CTRL_VAL;
    r[VB_MEMAC_BANK] = MEMAC_MGE | 0x7D;
    *w = 0x5A;
    ok = (*w == 0x5A);
    *w = 0xA5;
    ok = ok && (*w == 0xA5);
    r[VB_MEMAC_BANK] = 0;
    ok = ok && (*w == 0x33);
    r[VB_MEMAC_CTRL] = 0;

    if (ok) {
        core_ver = c;
        core_rev = v;
    }
    return ok;
}

static uint8_t detect(void)
{
    if (probe(0xD600)) { vb = (volatile uint8_t *)0xD600; vb_set_regbase(0xD6); return 1; }
    if (probe(0xD700)) { vb = (volatile uint8_t *)0xD700; vb_set_regbase(0xD7); return 1; }
    return 0;
}

/* ------------------------------------------------------------------ */
/* VRAM, palette, blitter                                              */
/* ------------------------------------------------------------------ */

static void memac_on(void)
{
    vb[VB_MEMAC_CTRL] = MEMAC_CTRL_VAL;
    vb_cur_bank = 0xFF;
}

static void memac_off(void)
{
    vb[VB_MEMAC_BANK] = 0;
    vb[VB_MEMAC_CTRL] = 0;
    vb_cur_bank = 0xFF;
}

static void vram_write(uint32_t addr, const uint8_t *src, uint16_t len)
{
    uint16_t off, n;
    while (len) {
        off = (uint16_t)(addr & 0xFFF);
        n = 0x1000 - off;
        if (n > len) n = len;
        vb[VB_MEMAC_BANK] = MEMAC_MGE | (uint8_t)(addr >> 12);
        memcpy((void *)(MEMAC_WINDOW + off), src, n);
        addr += n; src += n; len -= n;
    }
    vb_cur_bank = 0xFF;
}

static const uint8_t pal_rgb[16][3] = {
    {0x00,0x00,0x00}, /*  0 black                */
    {0xFF,0xA0,0x00}, /*  1 PLATO plasma orange  */
    {0xFF,0xFF,0xFF}, /*  2 white                */
    {0x50,0x50,0x50}, /*  3 dark grey            */
    {0xFF,0x30,0x30}, /*  4 red                  */
    {0x30,0xE0,0x30}, /*  5 green                */
    {0x40,0x60,0xFF}, /*  6 blue                 */
    {0xFF,0xFF,0x40}, /*  7 yellow               */
    {0x40,0xFF,0xFF}, /*  8 cyan                 */
    {0xFF,0x40,0xFF}, /*  9 magenta              */
    {0xA0,0xA0,0xA0}, /* 10 mid grey             */
    {0x80,0x40,0x00}, /* 11 brown                */
    {0x00,0x80,0x80}, /* 12 teal                 */
    {0x80,0x00,0x80}, /* 13 purple               */
    {0xFF,0xC0,0xC0}, /* 14 pink                 */
    {0x20,0x20,0x60}  /* 15 navy                 */
};

static void palette_init(void)
{
    uint16_t i;
    uint8_t k;
    vb[VB_PSEL] = 1;            /* overlay palette 1 */
    vb[VB_CSEL] = 0;
    for (i = 0; i < 256; ++i) {
        k = (uint8_t)(i & 15);
        if (k == 0) k = (uint8_t)(i >> 4);   /* cover either nibble mapping */
        vb[VB_CR] = pal_rgb[k][0];
        vb[VB_CG] = pal_rgb[k][1];
        vb[VB_CB] = pal_rgb[k][2];           /* CB write advances CSEL */
    }
}

/* Blitter command blocks: built in RAM, copied to VRAM, run as a chain */
#define BCB_SIZE 21
#define BCB_MAX  64
static uint8_t bcb[BCB_SIZE * BCB_MAX];
static uint8_t bcb_n;

static void bcb_fill(uint32_t dst, uint16_t step_y, uint16_t width_bytes,
                     uint16_t height, uint8_t colour)
{
    uint8_t *b = bcb + (uint16_t)bcb_n * BCB_SIZE;
    memset(b, 0, BCB_SIZE);          /* src addr/steps unused: AND mask 0 */
    b[6]  = (uint8_t)dst;
    b[7]  = (uint8_t)(dst >> 8);
    b[8]  = (uint8_t)(dst >> 16);
    b[9]  = (uint8_t)step_y;
    b[10] = (uint8_t)(step_y >> 8);
    b[11] = 1;                       /* dest step x */
    b[12] = (uint8_t)(width_bytes - 1);
    b[13] = (uint8_t)((width_bytes - 1) >> 8);
    b[14] = (uint8_t)(height - 1);   /* max 256 lines per block */
    b[15] = 0x00;                    /* AND mask: ignore source  */
    b[16] = (uint8_t)((colour << 4) | colour); /* XOR = fill byte */
    b[20] = 0x00;                    /* mode 0 = copy, NEXT set below */
    if (bcb_n) bcb[(uint16_t)(bcb_n - 1) * BCB_SIZE + 20] |= 0x08;
    ++bcb_n;
}

static void blit_run(void)
{
    if (!bcb_n) return;
    vram_write(VR_BCB, bcb, (uint16_t)bcb_n * BCB_SIZE);
    vb[VB_BL_ADR0] = (uint8_t)VR_BCB;
    vb[VB_BL_ADR1] = (uint8_t)(VR_BCB >> 8);
    vb[VB_BL_ADR2] = (uint8_t)(VR_BCB >> 16);
    vb[VB_BLITTER_START] = 1;
    while (vb[VB_BLITTER_START]) ;
    bcb_n = 0;
}

static void blit_flush_if_full(void)
{
    if (bcb_n == BCB_MAX) blit_run();
}

/* fill rect in a 512-wide buffer; x and w must be even (byte aligned) */
static void fill_rect(uint32_t base, uint16_t x, uint16_t y,
                      uint16_t w, uint16_t h, uint8_t c)
{
    uint16_t part;
    while (h) {
        part = h > 256 ? 256 : h;
        bcb_fill(base + (uint32_t)y * LINE_BYTES + (x >> 1),
                 LINE_BYTES, w >> 1, part, c);
        blit_flush_if_full();
        y += part; h -= part;
    }
}

static void clear_buffer(uint32_t base, uint16_t lines, uint8_t c)
{
    fill_rect(base, 0, 0, 512, lines, c);
    blit_run();
}

/* ------------------------------------------------------------------ */
/* CPU drawing                                                         */
/* ------------------------------------------------------------------ */

static void use_buffer(uint32_t base)
{
    plot_base_bank = (uint8_t)(base >> 12);
    vb_cur_bank = 0xFF;
}

static void plot(uint16_t x, uint16_t y, uint8_t c)
{
    plot_x = x; plot_y = y; plot_c = c;
    vb_plot();
}

static void hline(uint16_t x0, uint16_t x1, uint16_t y, uint8_t c)
{
    plot_y = y; plot_c = c;
    for (plot_x = x0; plot_x <= x1; ++plot_x) vb_plot();
}

static void vline(uint16_t x, uint16_t y0, uint16_t y1, uint8_t c)
{
    plot_x = x; plot_c = c;
    for (plot_y = y0; plot_y <= y1; ++plot_y) vb_plot();
}

static void line(int x0, int y0, int x1, int y1, uint8_t c)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2;
    plot_c = c;
    for (;;) {
        plot_x = x0; plot_y = y0; vb_plot();
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* 3x5 digits, drawn at 2x scale (6x10 px) */
static const uint8_t digits[10][5] = {
    {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
    {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7}
};

static void draw_digit(uint16_t x, uint16_t y, uint8_t d, uint8_t c)
{
    uint8_t row, col, bits;
    for (row = 0; row < 5; ++row) {
        bits = digits[d][row];
        for (col = 0; col < 3; ++col) {
            if (bits & (4 >> col)) {
                plot(x + col * 2,     y + row * 2,     c);
                plot(x + col * 2 + 1, y + row * 2,     c);
                plot(x + col * 2,     y + row * 2 + 1, c);
                plot(x + col * 2 + 1, y + row * 2 + 1, c);
            }
        }
    }
}

static void draw_number(uint16_t x, uint16_t y, uint16_t n, uint8_t c)
{
    char buf[6];
    uint8_t i;
    utoa(n, buf, 10);
    for (i = 0; buf[i]; ++i) draw_digit(x + i * 8, y, buf[i] - '0', c);
}

/* ------------------------------------------------------------------ */
/* XDL                                                                 */
/* ------------------------------------------------------------------ */

static uint8_t xdl[64];
static uint8_t xdl_len;

static void xdl_entry(uint16_t flags, uint16_t lines, uint32_t ovadr, uint16_t step)
{
    uint8_t *p = xdl + xdl_len;
    *p++ = (uint8_t)flags;
    *p++ = (uint8_t)(flags >> 8);
    if (flags & XDLC_RPTL) *p++ = (uint8_t)(lines - 1);
    if (flags & XDLC_OVADR) {
        *p++ = (uint8_t)ovadr;
        *p++ = (uint8_t)(ovadr >> 8);
        *p++ = (uint8_t)(ovadr >> 16);
        *p++ = (uint8_t)step;
        *p++ = (uint8_t)(step >> 8);
    }
    if (flags & XDLC_OVATT) {
        *p++ = 0x10;    /* narrow width (512 HR px), overlay palette 1 */
        *p++ = 0xFF;    /* overlay above all playfields and players    */
    }
    xdl_len = (uint8_t)(p - xdl);
}

/* top = blank XDL lines first; then `lines` of overlay from ovadr */
static void show_overlay(uint8_t top, uint16_t lines, uint32_t ovadr, uint16_t step)
{
    uint16_t part;
    uint16_t flags;
    uint8_t first = 1;

    xdl_len = 0;
    if (top) xdl_entry(XDLC_OVOFF | XDLC_RPTL, top, 0, 0);
    while (lines) {
        part = lines > 256 ? 256 : lines;
        flags = XDLC_RPTL;
        if (first) flags |= XDLC_GMON | XDLC_HR | XDLC_OVADR | XDLC_OVATT;
        if (lines == part) flags |= XDLC_END;
        xdl_entry(flags, part, ovadr, step);
        lines -= part;
        first = 0;
    }
    vram_write(VR_XDL, xdl, xdl_len);
    vb[VB_XDL_ADR0] = (uint8_t)VR_XDL;
    vb[VB_XDL_ADR1] = (uint8_t)(VR_XDL >> 8);
    vb[VB_XDL_ADR2] = (uint8_t)(VR_XDL >> 16);
    vb[VB_VIDEO_CONTROL] = VC_XDL_ENABLED | VC_NO_TRANS;
}

static void overlay_off(void)
{
    vb[VB_VIDEO_CONTROL] = 0;
}

/* ------------------------------------------------------------------ */
/* Test 1: line-count ruler                                            */
/* ------------------------------------------------------------------ */

#define RULER_LINES 288

static void test_ruler(void)
{
    uint16_t y;
    uint8_t c;

    clrscr();
    cputs("Drawing ruler...");
    memac_on();
    clear_buffer(VR_RULER, RULER_LINES, 15);
    use_buffer(VR_RULER);
    vline(0, 0, RULER_LINES - 1, 7);
    vline(511, 0, RULER_LINES - 1, 7);
    vline(256, 0, RULER_LINES - 1, 3);
    for (y = 0; y < RULER_LINES; y += 8) {
        if ((y & 15) == 0) {
            c = (y & 63) == 0 ? 1 : 10;
            hline(1, 510, y, c);
            draw_number(8, y + 3, y, 2);
            draw_number(464, y + 3, y, 2);
        } else {
            hline(1, 24, y, 10);
            hline(487, 510, y, 10);
        }
    }
    show_overlay(0, RULER_LINES, VR_RULER, LINE_BYTES);
    cgetc();
    overlay_off();
    memac_off();
}

/* ------------------------------------------------------------------ */
/* Test 2: 512x512 PLATO page, zoom (1:1) and overview (every 2nd line) */
/* ------------------------------------------------------------------ */

static void draw_master(void)
{
    uint16_t i;
    clear_buffer(VR_MASTER, 512, 0);
    use_buffer(VR_MASTER);

    /* grid every 64 px, labelled rows */
    for (i = 64; i < 512; i += 64) {
        hline(0, 511, i, 3);
        vline(i, 0, 511, 3);
    }
    for (i = 0; i < 512; i += 64) draw_number(4, i + 4, i, 10);

    /* border */
    hline(0, 511, 0, 2);   hline(0, 511, 511, 2);
    vline(0, 0, 511, 2);   vline(511, 0, 511, 2);

    /* diagonals: smooth = nibble order right, zig-zag = swapped */
    line(0, 0, 511, 511, 1);
    line(511, 0, 0, 511, 1);

    /* blitter colour swatches */
    for (i = 0; i < 8; ++i) fill_rect(VR_MASTER, 72 + i * 48, 72, 40, 40, (uint8_t)(i + 1));
    for (i = 0; i < 7; ++i) fill_rect(VR_MASTER, 72 + i * 48, 120, 40, 40, (uint8_t)(i + 9));
    blit_run();

    /* thin-line test: 1 px lines on consecutive rows 392..407.
       Overview drops every other line, so half of these vanish. */
    for (i = 392; i < 408; ++i) hline(72, 232, i, (i & 1) ? 7 : 8);
    /* same test with 2 px lines: these all survive the overview */
    for (i = 392; i < 408; i += 4) { hline(264, 424, i, 5); hline(264, 424, i + 1, 5); }

    /* single-pixel checker: shows if HR pixels are sharp */
    for (i = 0; i < 64; ++i) {
        plot(72 + (i & 7) * 2 + ((i >> 3) & 1), 440 + (i >> 3), 2);
    }
}

static void test_page(void)
{
    uint8_t overview = 0;
    uint16_t scroll = 0;
    uint8_t key;
    uint16_t maxlines;

    clrscr();
    cputs("Drawing 512x512 page...");
    memac_on();
    draw_master();

    for (;;) {
        if (overview) {
            maxlines = view_lines > 256 ? 256 : view_lines;
            show_overlay(view_top, maxlines, VR_MASTER, LINE_BYTES * 2);
        } else {
            maxlines = view_lines;
            if (scroll + maxlines > 512) scroll = 512 - maxlines;
            show_overlay(view_top, maxlines, VR_MASTER + (uint32_t)scroll * LINE_BYTES, LINE_BYTES);
        }
        key = cgetc();
        switch (key) {
        case ' ':             overview ^= 1; break;
        case CH_CURS_UP:
        case 'w': case 'W':   scroll = scroll >= 16 ? scroll - 16 : 0; break;
        case CH_CURS_DOWN:
        case 's': case 'S':   scroll += 16; break;
        case '[':             if (view_top) --view_top; break;
        case ']':             if (view_top < 64) ++view_top; break;
        case '-':             if (view_lines > 16) --view_lines; break;
        case '=':             if (view_lines < 300) ++view_lines; break;
        case CH_ESC:          goto done;
        }
    }
done:
    overlay_off();
    memac_off();
}

/* ------------------------------------------------------------------ */
/* Test 3: benchmarks                                                  */
/* ------------------------------------------------------------------ */

static uint16_t frames(void)
{
    uint8_t hi, lo;
    do { hi = OS.rtclok[1]; lo = OS.rtclok[2]; } while (hi != OS.rtclok[1]);
    return ((uint16_t)hi << 8) | lo;
}

static void report(const char *what, uint16_t f, uint16_t ops)
{
    uint16_t hz = is_pal ? 50 : 60;
    /* ops per second = ops * hz / f, kept in 32 bits */
    uint32_t rate = f ? ((uint32_t)ops * hz) / f : 0;
    printf("%-22s%5u fr %6lu/s\n", what, f, rate);
}

static void test_bench(void)
{
    uint16_t t, i;
    uint8_t c;

    clrscr();
    cputs("Benchmarks (overlay shows work)\r\n\r\n");
    memac_on();
    show_overlay(view_top, view_lines > 256 ? 256 : view_lines, VR_MASTER, LINE_BYTES * 2);

    /* B1: blitter clear of the whole 128 KB master, x10 */
    t = frames();
    for (i = 0; i < 10; ++i) clear_buffer(VR_MASTER, 512, (uint8_t)(i & 1));
    report("Blit clear 128K x10", frames() - t, 10);

    /* B2: 512 blitter rects of 32x32 px, chained 64 per start */
    t = frames();
    for (i = 0; i < 512; ++i)
        fill_rect(VR_MASTER, (i & 15) * 32, ((i >> 4) & 15) * 32, 32, 32, (uint8_t)(i & 15));
    blit_run();
    report("Blit rect 32x32 x512", frames() - t, 512);

    /* B3: 10,000 CPU dots */
    use_buffer(VR_MASTER);
    t = frames();
    plot_c = 2;
    for (i = 0; i < 10000; ++i) {
        plot_x = (i * 7) & 511;
        plot_y = (i * 13) & 511;
        vb_plot();
    }
    report("CPU dots x10000", frames() - t, 10000);

    /* B4: 128 lines, ~256 px each */
    t = frames();
    for (i = 0; i < 128; ++i) {
        c = (uint8_t)(i & 15);
        line((i * 4) & 511, 0, 511 - ((i * 4) & 511), 255, c);
    }
    report("CPU lines 256px x128", frames() - t, 128);

    /* B5: 64-col text row estimate: 64 glyphs of 8x16 drawn as dots */
    t = frames();
    plot_c = 1;
    for (i = 0; i < 64 * 8 * 16 / 2; ++i) {   /* about half the pixels set */
        plot_x = (i & 511);
        plot_y = 300 + ((i >> 9) & 15);
        vb_plot();
    }
    report("Text row (dot est.)", frames() - t, 1);

    overlay_off();      /* the opaque overlay was covering the results */
    cputs("\r\nNote these numbers, then any key.");
    cgetc();
    memac_off();
}

/* ------------------------------------------------------------------ */

static void menu(void)
{
    clrscr();
    cputs("PLATOTERM VBXE - HARDWARE SPIKE 0.1\r\n");
    cputs("-----------------------------------\r\n\r\n");
    cprintf("VBXE: FX %u.%02X at $%04X\r\n", core_ver >> 4, core_rev & 0x7F, (unsigned)vb);
    if (core_rev & 0x80) cputs("      (RAMBO core)\r\n");
    cprintf("Video: %s\r\n\r\n", is_pal ? "PAL" : "NTSC");
    cputs("1  Line-count ruler\r\n");
    cputs("2  512x512 page: zoom / overview\r\n");
    cputs("3  Benchmarks\r\n");
    cputs("Q  Quit\r\n\r\n");
    cprintf("View settings: top %u, lines %u\r\n", view_top, view_lines);
    cputs("\r\nIn view 2:\r\n");
    cputs(" SPACE  zoom <-> overview\r\n");
    cputs(" UP/DN  scroll zoom (or W/S)\r\n");
    cputs(" [ ]    top margin -/+\r\n");
    cputs(" - =    visible lines -/+\r\n");
    cputs(" ESC    back to menu\r\n");
}

int main(void)
{
    uint8_t key;

    is_pal = (GTIA_READ.pal & 0x0E) == 0;
    clrscr();
    if (!detect()) {
        cputs("VBXE FX core not found.\r\n");
        cputs("Altirra: System > Configure System >\r\n");
        cputs("Peripherals > Devices > Add VBXE.\r\n\r\nAny key.");
        cgetc();
        return 1;
    }
    palette_init();

    for (;;) {
        menu();
        key = cgetc();
        if (key == '1') test_ruler();
        else if (key == '2') test_page();
        else if (key == '3') test_bench();
        else if (key == 'q' || key == 'Q') break;
    }
    overlay_off();
    memac_off();
    return 0;
}
