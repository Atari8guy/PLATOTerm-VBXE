/**
 * PLATOTerm VBXE
 * Based on PLATOTERM for Atari by Thomas Cherryhomes
 *
 * Screen functions - VBXE back-end
 *
 * Every primitive draws into two VRAM buffers:
 *   master   512x512, true PLATO resolution, shown 1:1 in the zoom view
 *   overview 512x224 (rows scaled by 7/16), the default view
 * Text uses the 8x16 PLATO font in the master and a 5x6 font in 8x7
 * cells in the overview. Glyphs are drawn by the blitter.
 */

#include <atari.h>
#include <conio.h>
#include <string.h>
#include <stdlib.h>
#include <peekpoke.h>
#include "screen.h"
#include "protocol.h"
#include "vbxe.h"
#include "touch.h"


extern uint8_t font_full[];
extern void screen_beep(void);
extern void *sdlst_save;

unsigned char CharWide = 8;
unsigned char CharHigh = 16;
padPt TTYLoc;

static volatile uint8_t *vb;
extern char _HIBSS_RUN__, _HIBSS_SIZE__;   /* linker: end of our RAM use */
static uint8_t fg = 1;              /* PLATO orange */
static uint8_t bg = 0;              /* black */
static uint8_t pen;                 /* current dot/line colour */

static uint8_t view_zoom = 0;
static uint16_t zoom_top = 0;       /* first master row shown in zoom view */
uint8_t vbxe_top_margin = 8;        /* blank XDL lines above the overlay (saved) */
#define top_margin vbxe_top_margin

static const char s1[] = "PLATOTERM VBXE 0.9";
static const char s2[] = "BASED ON PLATOTERM 1.5 (C) IRATA.ONLINE";
static const char s3[] = "SELECT+V ZOOM  SELECT+-/= MOVE  SELECT+M POINTER";

/* ------------------------------------------------------------------ */
/* VRAM helpers                                                        */
/* ------------------------------------------------------------------ */

static void vram_write(uint32_t addr, const uint8_t *src, uint16_t len)
{
    uint16_t off, n;
    uint16_t win = (uint16_t)vg_winhi << 8;
    while (len) {
        off = (uint16_t)(addr & 0xFFF);
        n = 0x1000 - off;
        if (n > len) n = len;
        vb[VB_MEMAC_BANK] = 0x80 | (uint8_t)(addr >> 12);
        memcpy((void *)(win + off), src, n);
        addr += n; src += n; len -= n;
    }
    vg_cur_bank = 0xFF;
}

static void vram_read(uint32_t addr, uint8_t *dst, uint16_t len)
{
    uint16_t off = (uint16_t)(addr & 0xFFF);
    vb[VB_MEMAC_BANK] = 0x80 | (uint8_t)(addr >> 12);
    vg_cur_bank = 0xFF;
    memcpy(dst, (void *)(((uint16_t)vg_winhi << 8) + off), len);  /* never crosses a bank */
}

/* queue a glyph-style blit using the current ch_and/ch_xor/ch_mode (and pass 2) */
static void queue_blit(uint32_t src, uint8_t src_step, uint32_t dst, uint16_t dst_step,
                       uint8_t width, uint8_t height)
{
    memset(bcb, 0, sizeof(bcb));
    bcb[0] = (uint8_t)src; bcb[1] = (uint8_t)(src >> 8); bcb[2] = (uint8_t)(src >> 16);
    bcb[3] = src_step;
    bcb[5] = 1;
    bcb[6] = (uint8_t)dst; bcb[7] = (uint8_t)(dst >> 8); bcb[8] = (uint8_t)(dst >> 16);
    bcb[9] = (uint8_t)dst_step; bcb[10] = (uint8_t)(dst_step >> 8);
    bcb[11] = 1;
    bcb[12] = (uint8_t)(width - 1);
    bcb[14] = (uint8_t)(height - 1);
    bcb[15] = ch_and; bcb[16] = ch_xor; bcb[20] = ch_mode;
    vg_bcb_push();
    if (ch_mode2 != 0xFF) {
        bcb[15] = ch_and2; bcb[16] = ch_xor2; bcb[20] = ch_mode2;
        vg_bcb_push();
    }
}

/* queue a fill: AND 0 / XOR value, so the source is never read.
   width_bytes 1-256, any height (split into 256-line blocks) */
static void queue_fill(uint32_t dst, uint16_t width_bytes, uint16_t height,
                       uint8_t mode, uint8_t value)
{
    uint16_t part;
    while (height) {
        part = height > 256 ? 256 : height;
        memset(bcb, 0, sizeof(bcb));
        bcb[6]  = (uint8_t)dst;
        bcb[7]  = (uint8_t)(dst >> 8);
        bcb[8]  = (uint8_t)(dst >> 16);
        bcb[10] = 1;                    /* dst step y = 256 */
        bcb[11] = 1;                    /* dst step x */
        bcb[12] = (uint8_t)(width_bytes - 1);
        bcb[13] = (uint8_t)((width_bytes - 1) >> 8);
        bcb[14] = (uint8_t)(part - 1);
        bcb[16] = value;
        bcb[20] = mode;
        vg_bcb_push();
        dst += (uint32_t)part << 8;
        height -= part;
    }
}

/* ------------------------------------------------------------------ */
/* Glyphs                                                              */
/* ------------------------------------------------------------------ */

/* overview rows from the 8x16 rows.
   Text (M0/M1): caps sit in rows 3-11, so pick rows that keep strokes apart.
   Downloaded (M2/M3): cover all 16 rows, matching how lines are scaled. */
static const uint8_t ov_text[7][3] = {
    {3,4,4}, {5,5,5}, {6,7,7}, {8,8,8}, {9,10,10}, {11,11,11}, {13,13,13} };
/* the 8x16 g has two bowls over 8 rows: hand-drawn for the overview */
static const uint8_t ov_g[7] = { 0x00, 0x00, 0x7A, 0x84, 0x84, 0x7C, 0x78 };
static const uint8_t ov_full[7][3] = {
    {0,1,2}, {3,4,4}, {5,6,6}, {7,8,9}, {10,11,11}, {12,13,13}, {14,15,15} };

static void upload_at(uint32_t me, uint32_t mo, uint32_t oe, uint32_t oo,
                      const uint8_t *rows16, uint8_t text)
{
    static uint8_t ov[7];
    const uint8_t (*m)[3] = text ? ov_text : ov_full;
    uint8_t r;
    ex_src = rows16; ex_rows = 16; ex_shift = 0;
    vg_expand();
    vram_write(me, g_even, 64);
    vram_write(mo, g_odd, 80);
    for (r = 0; r < 7; ++r)
        ov[r] = rows16[m[r][0]] | rows16[m[r][1]] | rows16[m[r][2]];
    if (text && rows16 == font_full + ('g' - 32) * 16)
        memcpy(ov, ov_g, 7);
    ex_src = ov; ex_rows = 7; ex_shift = 0;
    vg_expand();
    vram_write(oe, g_even, 28);
    vram_write(oo, g_odd, 35);
}

static void upload_glyph(uint16_t slot, const uint8_t *rows16, uint8_t text)
{
    uint32_t s = slot;
    upload_at(VR_GME + (s << 6), VR_GMO + (s << 6) + (s << 4),
              VR_GOE + (s << 5), VR_GOO + (s << 5) + (s << 3), rows16, text);
}

/* called by terminal_char_load for M2/M3 (charnum 0-127) */
void screen_char_loaded(uint8_t charnum, const uint8_t *rows16)
{
    vg_flush();
    upload_glyph(160 + charnum, rows16, 0);
}

/* ------------------------------------------------------------------ */
/* Display                                                             */
/* ------------------------------------------------------------------ */

static uint8_t xdl[32];
static uint8_t xdl_len;

static void xdl_entry(uint16_t flags, uint16_t lines, uint32_t ovadr)
{
    uint8_t *p = xdl + xdl_len;
    *p++ = (uint8_t)flags;
    *p++ = (uint8_t)(flags >> 8);
    if (flags & XDLC_RPTL) *p++ = (uint8_t)(lines - 1);
    if (flags & XDLC_OVADR) {
        *p++ = (uint8_t)ovadr;
        *p++ = (uint8_t)(ovadr >> 8);
        *p++ = (uint8_t)(ovadr >> 16);
        *p++ = 0x00;                    /* step 256 */
        *p++ = 0x01;
    }
    if (flags & XDLC_OVATT) {
        *p++ = 0x10;                    /* narrow (512 HR px), overlay palette 1 */
        *p++ = 0xF0;                    /* over playfields, under P/M (mouse) */
    }
    xdl_len = (uint8_t)(p - xdl);
}

static void show_view(void)
{
    uint32_t src = view_zoom ? VR_MASTER + ((uint32_t)zoom_top << 8) : VR_OVERVIEW;
    xdl_len = 0;
    if (top_margin) xdl_entry(XDLC_OVOFF | XDLC_RPTL, top_margin, 0);
    xdl_entry(XDLC_RPTL | XDLC_GMON | XDLC_HR | XDLC_OVADR | XDLC_OVATT | XDLC_END,
              OVERVIEW_LINES, src);
    vram_write(VR_XDL, xdl, xdl_len);
    vb[VB_XDL_ADR0] = (uint8_t)VR_XDL;
    vb[VB_XDL_ADR1] = (uint8_t)(VR_XDL >> 8);
    vb[VB_XDL_ADR2] = (uint8_t)(VR_XDL >> 16);
}

void screen_overlay(uint8_t on)
{
    vb[VB_VIDEO_CONTROL] = on ? (VC_XDL_ENABLED | VC_NO_TRANS) : 0;
}

void screen_view_toggle(void)
{
    view_zoom ^= 1;
    show_view();
}

uint8_t screen_view_is_zoom(void) { return view_zoom; }
uint16_t screen_view_zoom_top(void) { return zoom_top; }

void screen_view_pan(int8_t rows)
{
    int16_t t = (int16_t)zoom_top + rows;
    if (!view_zoom) return;
    if (t < 0) t = 0;
    if (t > 512 - OVERVIEW_LINES) t = 512 - OVERVIEW_LINES;
    if ((uint16_t)t == zoom_top) return;
    zoom_top = (uint16_t)t;
    show_view();
}

/* dir: -1 up, +1 down.
   Zoom view: scroll 32 rows.  Overview: move the picture one line. */
void screen_view_scroll(int8_t dir)
{
    if (!view_zoom) {
        if (dir < 0) { if (top_margin) --top_margin; }
        else if (top_margin < 24) ++top_margin;
        touch_update_box();
    }
    else if (dir < 0) zoom_top = zoom_top >= 32 ? zoom_top - 32 : 0;
    else {
        zoom_top += 32;
        if (zoom_top > 512 - OVERVIEW_LINES) zoom_top = 512 - OVERVIEW_LINES;
    }
    show_view();
}

/* ------------------------------------------------------------------ */
/* Colour: PLATO sends 24-bit RGB (-color- in TUTOR). HR mode has 16    */
/* palette slots, handed out as colours appear; when all are used a     */
/* new colour maps to the nearest one. Clearing the screen frees them.  */
/* ------------------------------------------------------------------ */

static uint8_t slot_rgb[16][3];
static uint8_t slots_used;

static void slot_set(uint8_t n, uint8_t r, uint8_t g, uint8_t b)
{
    uint8_t i;
    slot_rgb[n][0] = r; slot_rgb[n][1] = g; slot_rgb[n][2] = b;
    vb[VB_PSEL] = 1;
    /* write every entry whose low nibble is n, whichever entry HR reads */
    for (i = n; ; i += 16) {
        vb[VB_CSEL] = i;
        vb[VB_CR] = r;
        vb[VB_CG] = g;
        vb[VB_CB] = b;
        if (i >= 0xF0) break;
    }
}

static uint8_t colour_slot(uint8_t r, uint8_t g, uint8_t b)
{
    uint8_t i, best = 0;
    uint16_t d, bestd = 0xFFFF;
    for (i = 0; i < slots_used; ++i) {
        d = (uint16_t)abs((int)slot_rgb[i][0] - r)
          + (uint16_t)abs((int)slot_rgb[i][1] - g)
          + (uint16_t)abs((int)slot_rgb[i][2] - b);
        if (d == 0) return i;
        if (d < bestd) { bestd = d; best = i; }
    }
    if (slots_used < 16) {
        slot_set(slots_used, r, g, b);
        return slots_used++;
    }
    return best;
}

/* restart allocation, keeping the current fg and bg colours */
static void slots_reset(void)
{
    uint8_t fr = slot_rgb[fg][0], fgr = slot_rgb[fg][1], fb = slot_rgb[fg][2];
    uint8_t br = slot_rgb[bg][0], bgr = slot_rgb[bg][1], bb = slot_rgb[bg][2];
    slots_used = 0;
    bg = colour_slot(br, bgr, bb);
    fg = colour_slot(fr, fgr, fb);
}

void screen_foreground(padRGB *c)
{
    fg = colour_slot(c->red, c->green, c->blue);
}

void screen_background(padRGB *c)
{
    bg = colour_slot(c->red, c->green, c->blue);
}

static const uint8_t pal_rgb[16][3] = {
    {0x00,0x00,0x00}, {0xFF,0xA0,0x00}, {0xFF,0xFF,0xFF}, {0x50,0x50,0x50},
    {0xFF,0x30,0x30}, {0x30,0xE0,0x30}, {0x40,0x60,0xFF}, {0xFF,0xFF,0x40},
    {0x40,0xFF,0xFF}, {0xFF,0x40,0xFF}, {0xA0,0xA0,0xA0}, {0x80,0x40,0x00},
    {0x00,0x80,0x80}, {0x80,0x00,0x80}, {0xFF,0xC0,0xC0}, {0x20,0x20,0x60}
};

/* blank ANTIC display list: no playfield DMA, more CPU time */
static uint8_t dl_buf[72];

static void antic_blank(void)
{
    uint8_t *dl = dl_buf;
    uint8_t i;
    /* keep the 33-byte list inside one 1K block */
    if ((((uint16_t)dl) & 0x3FF) > 0x3FF - 33) dl = dl_buf + 36;
    for (i = 0; i < 30; ++i) dl[i] = 0x70;
    dl[30] = 0x41;
    dl[31] = (uint8_t)(uint16_t)dl;
    dl[32] = (uint8_t)((uint16_t)dl >> 8);
    OS.color4 = 0x00;
    OS.color2 = 0x00;
    OS.sdlst = dl;
    sdlst_save = dl;
}

static uint8_t probe(uint16_t base, uint16_t win)
{
    volatile uint8_t *r = (volatile uint8_t *)base;
    volatile uint8_t *w = (volatile uint8_t *)win;
    uint8_t c = r[VB_VIDEO_CONTROL], v = r[VB_XDL_ADR0], ok;
    if ((c & 0x0F) != 0 || (c >> 4) != 1 || v == 0xFF) return 0;
    *w = 0x33;
    r[VB_MEMAC_CTRL] = (uint8_t)(win >> 8) | 0x08;
    r[VB_MEMAC_BANK] = 0x80 | 0x3D;
    *w = 0x5A; ok = (*w == 0x5A);
    *w = 0xA5; ok = ok && (*w == 0xA5);
    r[VB_MEMAC_BANK] = 0;
    ok = ok && (*w == 0x33);
    return ok;
}

static void fail(const char *msg)
{
    cputs(msg);
    for (;;) ;
}

/**
 * screen_init() - Set up VBXE
 */
void screen_init(void)
{
    uint16_t i, win;
    uint8_t k;

    /* MEMAC window: a 4K block inside the 8K reserved under MEMTOP */
    win = ((uint16_t)OS.appmhi + 0xFFF) & 0xF000;
    if (win + 0x1000 > (uint16_t)OS.memtop + 1 || win < (uint16_t)&_HIBSS_RUN__ + (uint16_t)&_HIBSS_SIZE__)
        fail("\r\nNOT ENOUGH MEMORY. TURN BASIC OFF\r\n(HOLD OPTION WHILE BOOTING).\r\n");

    if (probe(0xD600, win))      { vb = (volatile uint8_t *)0xD600; vg_patch(0xD6); }
    else if (probe(0xD700, win)) { vb = (volatile uint8_t *)0xD700; vg_patch(0xD7); }
    else fail("\r\nVBXE FX CORE NOT FOUND\r\n");

    vg_winhi = (uint8_t)(win >> 8);
    vb[VB_MEMAC_CTRL] = (uint8_t)(win >> 8) | 0x08;   /* CPU access, 4K */
    vb[VB_VIDEO_CONTROL] = 0;

    /* palette 1 */
    vb[VB_PSEL] = 1;
    vb[VB_CSEL] = 0;
    for (i = 0; i < 256; ++i) {
        k = (uint8_t)(i & 15);
        vb[VB_CR] = pal_rgb[k][0];
        vb[VB_CG] = pal_rgb[k][1];
        vb[VB_CB] = pal_rgb[k][2];
    }

    /* allocation starts with black (bg) and PLATO orange (fg) */
    slots_used = 0;
    bg = colour_slot(0x00, 0x00, 0x00);
    fg = colour_slot(0xFF, 0xA0, 0x00);

    for (i = 0; i < 512; ++i) orow_tab[i] = (uint8_t)((i * 7) >> 4);

    /* M0/M1 glyphs (slots 0-159) */
    {
        uint32_t me = VR_GME, mo = VR_GMO, oe = VR_GOE, oo = VR_GOO;
        const uint8_t *f16 = font_full;
        for (i = 0; i < 160; ++i) {
            upload_at(me, mo, oe, oo, f16, 1);
            me += 64; mo += 80; oe += 32; oo += 40;
            f16 += 16;
        }
    }
    /* M2/M3 (slots 160-287) start blank: clear them with the blitter */
    queue_fill(VR_GME + 160ul * 64, 256, 128u * 64 / 256, BLT_COPY, 0);
    queue_fill(VR_GMO + 160ul * 80, 256, 128u * 80 / 256, BLT_COPY, 0);
    queue_fill(VR_GOE + 160ul * 32, 256, 128u * 32 / 256, BLT_COPY, 0);
    queue_fill(VR_GOO + 160ul * 40, 256, 128u * 40 / 256, BLT_COPY, 0);
    vg_flush();

    screen_clear();
    show_view();
    antic_blank();
    screen_overlay(1);
}

void screen_splash(void)
{
#ifndef DEMO
    extern const char *connect_name;
#endif
    ShowPLATO((padByte *)s1, sizeof(s1) - 1);
#ifndef DEMO
    ShowPLATO((padByte *)" - CONNECTED TO ", 16);
    ShowPLATO((padByte *)connect_name, strlen(connect_name));
#endif
    TTYLoc.x = 0; TTYLoc.y -= 16; ShowPLATO((padByte *)s2, sizeof(s2) - 1);
    TTYLoc.x = 0; TTYLoc.y -= 16; ShowPLATO((padByte *)s3, sizeof(s3) - 1);
    TTYLoc.x = 0; TTYLoc.y -= 32;
}

void screen_wait(void)
{
}

void screen_clear(void)
{
    uint8_t b;
    slots_reset();
    b = (uint8_t)((bg << 4) | bg);
    queue_fill(VR_MASTER, 256, 512, BLT_COPY, b);
    queue_fill(VR_OVERVIEW, 256, OVERVIEW_LINES, BLT_COPY, b);
    vg_flush();
}

void screen_set_pen_mode(void)
{
    pen = (CurMode == ModeErase || CurMode == ModeInverse) ? bg : fg;
}

/* fill master rows mt..mb, columns x1..x2 (inclusive) in colour c,
   and the matching overview rows */
static void fill_box(uint16_t x1, uint16_t x2, uint16_t mt, uint16_t mb, uint8_t c)
{
    int16_t bstart = (x1 + 1) >> 1;
    int16_t bend = ((int16_t)x2 - 1) >> 1;
    uint8_t pass;
    uint32_t base;
    uint16_t top, h;

    for (pass = 0; pass < 2; ++pass) {
        if (pass == 0) { base = VR_MASTER; top = mt; h = mb - mt + 1; }
        else { base = VR_OVERVIEW; top = orow_tab[mt]; h = orow_tab[mb] - top + 1; }
        base += (uint32_t)top << 8;
        if (bend >= bstart)
            queue_fill(base + bstart, (uint16_t)(bend - bstart + 1), h, BLT_COPY,
                       (uint8_t)((c << 4) | c));
        if (x1 & 1) {           /* left edge: right nibble of byte x1/2 */
            queue_fill(base + (x1 >> 1), 1, h, BLT_AND, 0xF0);
            if (c) queue_fill(base + (x1 >> 1), 1, h, BLT_OR, c);
        }
        if (!(x2 & 1)) {        /* right edge: left nibble of byte x2/2 */
            queue_fill(base + (x2 >> 1), 1, h, BLT_AND, 0x0F);
            if (c) queue_fill(base + (x2 >> 1), 1, h, BLT_OR, (uint8_t)(c << 4));
        }
    }
    vg_flush();
}

void screen_block_draw(padPt *Coord1, padPt *Coord2)
{
    uint16_t x1 = Coord1->x & 0x1FF, x2 = Coord2->x & 0x1FF;
    uint16_t y1 = Coord1->y & 0x1FF, y2 = Coord2->y & 0x1FF, t;
    if (x1 > x2) { t = x1; x1 = x2; x2 = t; }
    if (y1 > y2) { t = y1; y1 = y2; y2 = t; }
    screen_set_pen_mode();
    fill_box(x1, x2, 511 - y2, 511 - y1, pen);
}

void screen_dot_draw(padPt *Coord)
{
    screen_set_pen_mode();
    plot_c = pen;
    plot_x = Coord->x & 0x1FF;
    plot_m = 511 - (Coord->y & 0x1FF);
    vg_plot2();
}

void screen_line_draw(padPt *Coord1, padPt *Coord2)
{
    screen_set_pen_mode();
    plot_c = pen;
    plot_x = Coord1->x & 0x1FF;
    plot_m = 511 - (Coord1->y & 0x1FF);
    line_x1 = Coord2->x & 0x1FF;
    line_m1 = 511 - (Coord2->y & 0x1FF);
    vg_line();
}

/* ------------------------------------------------------------------ */
/* Bold (double size, 16x32): widen the stored glyph (each pixel nibble */
/* becomes a whole byte) into a scratch area, then blit it twice with a */
/* 512-byte row step so every row appears twice.                        */
/* ------------------------------------------------------------------ */

#pragma bss-name (push, "HIBSS")
static uint8_t bold_src[64];
static uint8_t bold_even[128], bold_odd[144];
#pragma bss-name (pop)

/* widen `rows` rows of 4 bytes into 8 (even) and 9 (odd x) bytes per row */
static void bold_widen(uint8_t rows)
{
    uint8_t r, k, b, *s = bold_src, *e = bold_even, *o = bold_odd;
    for (r = 0; r < rows; ++r) {
        for (k = 0; k < 4; ++k) {
            b = s[k];
            e[2 * k]     = (uint8_t)((b & 0xF0) | (b >> 4));
            e[2 * k + 1] = (uint8_t)((b & 0x0F) | (b << 4));
        }
        o[0] = e[0] >> 4;
        for (k = 1; k < 8; ++k) o[k] = (uint8_t)((e[k - 1] << 4) | (e[k] >> 4));
        o[8] = (uint8_t)(e[7] << 4);
        s += 4; e += 8; o += 9;
    }
}

/* x 0-511, mtop = master row of the cell's top line (0-480) */
static void bold_char(uint16_t x, uint16_t mtop, uint16_t slot)
{
    uint32_t s = slot;
    uint8_t col = (uint8_t)(x >> 1), odd = (uint8_t)(x & 1);
    uint8_t w = odd ? 9 : 8, avail = (uint8_t)(256 - col);
    uint8_t cw = w < avail || avail == 0 ? w : avail;
    uint32_t src, dst;
    uint8_t otop = orow_tab[mtop];

    vg_flush();                                   /* scratch is reused */

    /* master: 16 rows -> 32 */
    vram_read(VR_GME + (s << 6), bold_src, 64);
    bold_widen(16);
    vram_write(VR_BOLD, odd ? bold_odd : bold_even, (uint16_t)w * 16);
    /* overview: 7 rows -> 14 */
    vram_read(VR_GOE + (s << 5), bold_src, 28);
    bold_widen(7);
    vram_write(VR_BOLD + 0x200, odd ? bold_odd : bold_even, (uint16_t)w * 7);

    src = VR_BOLD;
    dst = VR_MASTER + ((uint32_t)mtop << 8) + col;
    queue_blit(src, w, dst, 512, cw, 16);
    queue_blit(src, w, dst + 256, 512, cw, 16);
    src = VR_BOLD + 0x200;
    dst = VR_OVERVIEW + ((uint32_t)otop << 8) + col;
    queue_blit(src, w, dst, 512, cw, 7);
    queue_blit(src, w, dst + 256, 512, cw, 7);
    vg_flush();
}

/**
 * screen_char_draw(Coord, ch, count)
 * Write: fg on set pixels.  Erase: bg on set pixels.
 * Rewrite: fg on set, bg elsewhere.  Inverse: bg on set, fg elsewhere.
 */
void screen_char_draw(padPt *Coord, unsigned char *ch, unsigned char count)
{
    uint8_t fgb = (uint8_t)((fg << 4) | fg), bgb = (uint8_t)((bg << 4) | bg);
    uint8_t i, c, dx;
    uint16_t x, ytop;
    int16_t slot;

    ch_mode2 = 0xFF;
    switch (CurMode) {
    case ModeRewrite: ch_mode = BLT_COPY; ch_and = fgb ^ bgb; ch_xor = bgb; break;
    case ModeInverse: ch_mode = BLT_COPY; ch_and = fgb ^ bgb; ch_xor = fgb; break;
    default:
        /* Write/Erase: pass 1 clears the glyph's pixels (dest &= ~glyph),
           pass 2 ORs in the colour (skipped for colour 0) */
        c = (CurMode == ModeErase) ? bgb : fgb;
        ch_mode = BLT_AND; ch_and = 0xFF; ch_xor = 0xFF;
        if (c) { ch_mode2 = BLT_OR; ch_and2 = c; ch_xor2 = 0; }
        break;
    }

    dx = ModeBold ? 16 : 8;
    x = Coord->x & 0x1FF;
    ytop = (Coord->y & 0x1FF) + (ModeBold ? 31 : 15);
    if (ytop > 511) return;             /* cell would start above the top */
    ch_m = 511 - ytop;

    if (!ModeBold) {
        ch_x = x;
        tx_str = ch;
        tx_count = count;
        switch (CurMem) {
        case M0: tx_base = (uint16_t)-32; break;
        case M1: tx_base = 64; break;
        case M2: tx_base = 128; break;    /* 160 + c - 32 */
        default: tx_base = 192; break;    /* 160 + c + 32 */
        }
        vg_text();
        vg_flush();
        return;
    }
    for (i = 0; i < count; ++i) {
        c = ch[i];
        switch (CurMem) {
        case M0: slot = (int16_t)c - 32; break;
        case M1: slot = (int16_t)c + 64; break;
        case M2: slot = (int16_t)c + 128; break;   /* 160 + c - 32 */
        default: slot = (int16_t)c + 192; break;   /* 160 + c + 32 */
        }
        if (slot >= 0 && slot < 288)
            bold_char(x, ch_m, (uint16_t)slot);
        x += dx;
        if (x > 511) break;
    }
    vg_flush();
}

/* ------------------------------------------------------------------ */
/* Paint: PLATO flood fill. Replace the colour found at the point with */
/* the foreground colour, across the connected area of that colour.    */
/* Any other colour is a border, so detail inside a shape survives     */
/* (as Pterm shows on the CYBIS globe). Runs in master and overview.   */
/* ------------------------------------------------------------------ */

#define PAINT_STACK 96
#pragma bss-name (push, "HIBSS")
static uint16_t ps_x[PAINT_STACK], ps_y[PAINT_STACK];
#pragma bss-name (pop)
static uint8_t ps_n;

static void ps_push(uint16_t x, uint16_t y)
{
    if (ps_n < PAINT_STACK) { ps_x[ps_n] = x; ps_y[ps_n] = y; ++ps_n; }
}

/* push one seed per non-border run of row y between xl and xr */
static void ps_scan(uint16_t y, uint16_t xl, uint16_t xr)
{
    uint16_t x = xl;
    fp_y = y;
    fp_setrow();
    while (x <= xr) {
        fp_x0 = x; fp_x1 = xr; fp_want = 1;     /* next non-border pixel */
        fp_find_r();
        if (fp_x0 > xr) return;
        ps_push(fp_x0, y);
        fp_x1 = xr; fp_want = 0;                /* end of that run */
        fp_find_r();
        x = fp_x0;
    }
}

static void paint_buf(uint8_t base, uint16_t x, uint16_t y, uint16_t last_row)
{
    uint16_t xl, xr;
    fp_base = base;
    fp_f = fg;
    fp_y = y;
    fp_setrow();
    fp_x0 = x;
    fp_c = fp_get();                            /* colour to replace */
    if (fp_c == fg) return;
    ps_n = 0;
    ps_push(x, y);
    while (ps_n) {
        --ps_n;
        x = ps_x[ps_n]; y = ps_y[ps_n];
        fp_y = y;
        fp_setrow();
        fp_x0 = x;
        if (fp_get() != fp_c) continue;         /* filled already, or a border */
        fp_x0 = x; fp_x1 = 0; fp_want = 0;      /* border to the left */
        fp_find_l();
        xl = fp_x0 + 1;                         /* $FFFF + 1 = 0 */
        fp_x0 = x; fp_x1 = 511; fp_want = 0;    /* border to the right */
        fp_find_r();
        xr = fp_x0 - 1;
        fp_x0 = xl; fp_x1 = xr;
        fp_fill();
        if (y > 0) ps_scan(y - 1, xl, xr);
        if (y < last_row) ps_scan(y + 1, xl, xr);
    }
}

void screen_paint(padPt *Coord)
{
    uint16_t x = Coord->x & 0x1FF;
    uint16_t m = 511 - (Coord->y & 0x1FF);
    vg_flush();
    paint_buf(0x00, x, m, 511);
    paint_buf(0x20, x, orow_tab[m], OVERVIEW_LINES - 1);
}

#ifdef DEMO
/* demo: a small cross in white where a touch landed */
void screen_touch_mark(padPt *Coord)
{
    uint16_t x = Coord->x, m = 511 - Coord->y;
    uint8_t i;
    plot_c = colour_slot(0xFF, 0xFF, 0xFF);
    for (i = 0; i < 9; ++i) {
        if (x + i >= 4 && x + i - 4 <= 511) { plot_x = x + i - 4; plot_m = m; vg_plot2(); }
        if (m + i >= 4 && m + i - 4 <= 511) { plot_x = x; plot_m = m + i - 4; vg_plot2(); }
    }
}
#endif

void screen_tty_char(padByte theChar)
{
    if ((theChar >= 0x20) && (theChar < 0x7F)) {
        screen_char_draw(&TTYLoc, &theChar, 1);
        TTYLoc.x += CharWide;
    }
    else if (theChar == 0x0b)                   /* vertical tab */
        TTYLoc.y += CharHigh;
    else if ((theChar == 0x08) && (TTYLoc.x > 7) && (TTYLoc.y <= 496)) { /* backspace */
        TTYLoc.x -= CharWide;
        fill_box(TTYLoc.x, TTYLoc.x + CharWide - 1,
                 511 - (TTYLoc.y + CharHigh - 1), 511 - TTYLoc.y, bg);
    }
    else if (theChar == 0x0A)                   /* line feed */
        TTYLoc.y -= CharHigh;
    else if (theChar == 0x0D)                   /* carriage return */
        TTYLoc.x = 0;

    if (TTYLoc.x + CharWide > 511) {
        TTYLoc.x = 0;
        TTYLoc.y -= CharHigh;
    }
    if (TTYLoc.y < 0) {
        screen_clear();
        TTYLoc.y = 495;
    }
}

void screen_done(void)
{
    vg_flush();
    screen_overlay(0);
    vb[VB_MEMAC_BANK] = 0;
    vb[VB_MEMAC_CTRL] = 0;
    POKE(82, 2);
    POKE(559, 34);
    POKE(764, 255);
    POKE(0xD000, 0);
    POKE(0xD001, 0);
    POKE(0xD002, 0);
    POKE(0xD003, 0);
    POKE(0xD01D, 0);
}
