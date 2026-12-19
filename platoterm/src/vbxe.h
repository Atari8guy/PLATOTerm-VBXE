/**
 * PLATOTerm VBXE - VBXE back-end interface
 *
 * VRAM layout (19-bit VBXE addresses):
 *   $00000  master page   512 x 512, HR 4bpp, 256 bytes/line (128 KB)
 *   $20000  overview      512 x 224, HR 4bpp, 256 bytes/line (56 KB)
 *   $2E000  glyphs, master, even x   8x16 -> 4 bytes x 16 rows, 64 B each
 *   $32800  glyphs, master, odd x    5 bytes x 16 rows, 80 B each
 *   $38200  glyphs, overview, even x 4 bytes x 7 rows, 32 B stride
 *   $3A600  glyphs, overview, odd x  5 bytes x 7 rows, 40 B stride
 *   $3E000  blitter command block queue (one 4K bank)
 *   $3F000  XDL
 * Everything stays below $40000 so a RAMBO core's upper half is untouched.
 *
 * Glyph slots: M0 0-95, M1 96-159, M2 160-223, M3 224-287.
 */
#ifndef VBXE_H
#define VBXE_H

#include <stdint.h>

#define VB_VIDEO_CONTROL 0x40
#define VB_XDL_ADR0      0x41
#define VB_XDL_ADR1      0x42
#define VB_XDL_ADR2      0x43
#define VB_CSEL          0x44
#define VB_PSEL          0x45
#define VB_CR            0x46
#define VB_CG            0x47
#define VB_CB            0x48
#define VB_BLITTER_START 0x53
#define VB_MEMAC_CTRL    0x5E
#define VB_MEMAC_BANK    0x5F

#define VC_XDL_ENABLED 0x01
#define VC_NO_TRANS    0x04

#define XDLC_GMON   0x0002
#define XDLC_OVOFF  0x0004
#define XDLC_RPTL   0x0020
#define XDLC_OVADR  0x0040
#define XDLC_OVATT  0x0800
#define XDLC_HR     0x1000
#define XDLC_END    0x8000

#define VR_MASTER   0x00000ul
#define VR_OVERVIEW 0x20000ul
#define VR_GME      0x2E000ul
#define VR_GMO      0x32800ul
#define VR_GOE      0x38200ul
#define VR_GOO      0x3A600ul
#define VR_BOLD     0x3D400ul    /* bold scratch: 2x-wide glyph, built per char */
#define VR_BCB      0x3E000ul
#define VR_XDL      0x3F000ul

#define OVERVIEW_LINES 224

/* blitter modes (BCB control byte, bits 0-2) */
#define BLT_COPY 0
#define BLT_OR   3
#define BLT_AND  4
/* mode 6 (HR overlay) is not used: in testing it did not skip single zero nibbles */

/* vbxe_gfx.s */
extern uint8_t  vg_winhi;           /* MEMAC A window base, high byte */
extern uint8_t  vg_cur_bank;        /* MEMAC bank cache, $FF = unknown */
extern uint16_t plot_x, plot_m;     /* point: x 0-511, master row 0-511 (0 = top) */
extern uint8_t  plot_c;             /* colour 0-15 */
extern uint16_t line_x1, line_m1;   /* line end point (start = plot_x/plot_m) */
extern uint8_t  orow_tab[512];      /* master row -> overview row */
extern uint8_t  bcb[21];            /* blitter command block, pushed by vg_bcb_push */
extern uint16_t ch_x, ch_m, ch_slot;
extern uint8_t  ch_and, ch_xor, ch_mode;
extern uint8_t  ch_and2, ch_xor2, ch_mode2;   /* second pass, ch_mode2 = 0xFF for none */

void __fastcall__ vg_patch(uint8_t regpage);  /* $D6 or $D7 */
void vg_plot2(void);       /* plot plot_x/plot_m in both buffers */
void vg_line(void);        /* line plot_x/plot_m -> line_x1/line_m1, both buffers */
void vg_bcb_push(void);    /* queue bcb[] (flushes if the queue is full) */
void vg_flush(void);       /* run the queue and wait for the blitter */
void vg_char(void);        /* queue one glyph (master + overview) */
void vg_expand(void);
void vg_text(void);        /* tx_str/tx_count/tx_base from ch_x, row ch_m */
extern uint8_t *tx_str;
extern uint8_t tx_count;
extern uint16_t tx_base;      /* ex_src/ex_rows/ex_shift -> g_even/g_odd */
extern const uint8_t *ex_src;
extern uint8_t ex_rows, ex_shift;
extern uint8_t g_even[64], g_odd[80];

/* vbxe_paint.s: row primitives for paint */
extern uint8_t  fp_base, fp_c, fp_f, fp_want;
extern uint16_t fp_y, fp_x0, fp_x1;
void fp_setrow(void);
uint8_t fp_get(void);
void fp_find_r(void);
void fp_find_l(void);
void fp_fill(void);

/* screen.c */
void screen_overlay(uint8_t on);
void screen_view_toggle(void);
void screen_view_scroll(int8_t dir);
uint8_t screen_view_is_zoom(void);
uint16_t screen_view_zoom_top(void);
void screen_view_pan(int8_t rows);         /* zoom view: scroll by rows */
#ifdef DEMO
#include "protocol.h"
void screen_touch_mark(padPt *Coord);      /* demo: cross at a touch */
#endif
void screen_char_loaded(uint8_t charnum, const uint8_t *rows16);

#endif
