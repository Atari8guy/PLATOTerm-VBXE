/*
 * PLATOTerm VBXE - hardware spike (Milestone 1)
 * Low-level VBXE access shared by the C code and vbxe.s
 */
#ifndef VBXE_H
#define VBXE_H

#include <stdint.h>

/* FX core register offsets from the $D600/$D700 base */
#define VB_VIDEO_CONTROL 0x40   /* W: video control   R: CORE_VERSION   */
#define VB_XDL_ADR0      0x41   /* W: XDL address     R: MINOR_REVISION */
#define VB_XDL_ADR1      0x42
#define VB_XDL_ADR2      0x43
#define VB_CSEL          0x44
#define VB_PSEL          0x45
#define VB_CR            0x46
#define VB_CG            0x47
#define VB_CB            0x48
#define VB_BL_ADR0       0x50
#define VB_BL_ADR1       0x51
#define VB_BL_ADR2       0x52
#define VB_BLITTER_START 0x53   /* W: 1 = start       R: busy (0 = idle) */
#define VB_MEMAC_CTRL    0x5E
#define VB_MEMAC_BANK    0x5F

/* VIDEO_CONTROL bits */
#define VC_XDL_ENABLED 0x01
#define VC_XCOLOR      0x02
#define VC_NO_TRANS    0x04

/* XDLC flags (16-bit, little endian in the XDL) */
#define XDLC_TMON   0x0001
#define XDLC_GMON   0x0002
#define XDLC_OVOFF  0x0004
#define XDLC_MAPON  0x0008
#define XDLC_MAPOFF 0x0010
#define XDLC_RPTL   0x0020
#define XDLC_OVADR  0x0040
#define XDLC_OVSCRL 0x0080
#define XDLC_CHBASE 0x0100
#define XDLC_MAPADR 0x0200
#define XDLC_MAPPAR 0x0400
#define XDLC_OVATT  0x0800
#define XDLC_HR     0x1000
#define XDLC_LR     0x2000
#define XDLC_END    0x8000

/* MEMAC A: 4K window at $8000, CPU access only */
#define MEMAC_WINDOW   0x8000u
#define MEMAC_CTRL_VAL 0x88     /* base $8 (=$8000) | MCE (CPU enable) | 4K */
#define MEMAC_MGE      0x80     /* global enable bit in MEMAC_BANK */

/* VRAM layout (19-bit VBXE addresses) */
#define VR_MASTER  0x00000ul    /* 512x512 4bpp, 256 bytes/line = 128 KB  */
#define VR_RULER   0x20000ul    /* 512x288 4bpp ruler test page           */
#define VR_BCB     0x7E000ul    /* blitter command blocks (one 4K bank)   */
#define VR_XDL     0x7F000ul    /* extended display list                  */

#define LINE_BYTES 256u         /* 512 HR pixels, two per byte (narrow)   */

extern volatile uint8_t *vb;    /* register base: $D600 or $D700 */

/* vbxe.s */
extern uint16_t plot_x;
extern uint16_t plot_y;
extern uint8_t  plot_c;         /* colour 0-15 */
extern uint8_t  plot_base_bank; /* VRAM bank of buffer line 0 (addr >> 12) */
extern uint8_t  vb_cur_bank;    /* MEMAC bank cache, $FF = unknown */
void vb_set_regbase(uint8_t hi);   /* patch register page ($D6 or $D7) */
void vb_plot(void);                 /* plot plot_x, plot_y in plot_c */

#endif
