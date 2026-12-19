;
; PLATOTerm VBXE - VBXE back-end primitives
;
; All drawing goes into two VRAM buffers: the 512x512 master page and the
; 512x224 overview (row = master row * 7 / 16). Both are HR 4bpp with
; 256 bytes per line, so one 4K MEMAC bank holds 16 lines and
;   bank   = base_bank + (row >> 4)
;   window = winhi:00 + (row & 15) * 256 + (x >> 1)
; The left pixel of each byte is the high nibble (confirmed on hardware).
;
; Register page ($D6/$D7) is patched into the code by vg_patch.
;

        .export _vg_winhi, _vg_cur_bank, _vg_bankreg_page
        .export _plot_x, _plot_m, _plot_c, _line_x1, _line_m1
        .export _orow_tab, _bcb
        .export _ch_x, _ch_m, _ch_slot, _ch_and, _ch_xor, _ch_mode
        .export _ch_and2, _ch_xor2, _ch_mode2
        .export _vg_text, _tx_str, _tx_count, _tx_base
        .export _vg_patch, _vg_plot2, _vg_line, _vg_bcb_push, _vg_flush, _vg_char
        .export _vg_expand, _ex_src, _ex_rows, _ex_shift, _g_even, _g_odd

        .importzp ptr1, ptr2, tmp1, tmp2, tmp3, tmp4

OV_BANK   = $20         ; overview base bank ($20000 >> 12)
BCB_BANK  = $3E         ; $3E000 >> 12
BCB_SIZE  = 21
BCB_LIMIT = 4096 - BCB_SIZE

        .zeropage
tx_ptr:         .res 2

; ------------------------------------------------------------------
        .data
_vg_winhi:      .byte $A0
_vg_cur_bank:   .byte $FF
_vg_bankreg_page: .byte $D6

        .bss
_plot_x:        .res 2
_plot_m:        .res 2
_plot_c:        .res 1
_line_x1:       .res 2
_line_m1:       .res 2
        .segment "HIBSS"        ; above the loaded image, filled at init
_orow_tab:      .res 512
        .bss
_bcb:           .res BCB_SIZE
_ch_x:          .res 2
_ch_m:          .res 2
_ch_slot:       .res 2
_ch_and:        .res 1
_ch_xor:        .res 1
_ch_mode:       .res 1
_ch_and2:       .res 1      ; second pass ($FF in _ch_mode2 = none)
_ch_xor2:       .res 1
_ch_mode2:      .res 1
_tx_str:        .res 2      ; vg_text: string
_tx_count:      .res 1      ; vg_text: length
_tx_base:       .res 2      ; vg_text: 16-bit slot offset for the font memory
tx_i:           .res 1

prow:           .res 2      ; row being plotted
pbase:          .res 1      ; base bank of the buffer
pc_hi:          .res 1      ; colour << 4
pc_lo:          .res 1      ; colour
q_off:          .res 2      ; bytes used in the BCB queue
q_prev:         .res 2      ; window address of the previous BCB's control byte
l_dx:           .res 2
l_dy:           .res 2
l_err:          .res 2
l_cnt:          .res 2
l_sx:           .res 1      ; 0 = +1, $FF = -1
l_sy:           .res 1
s_tmp:          .res 2      ; slot multiples
o_tmp:          .res 2
m_src:          .res 3
o_src:          .res 3
o_row:          .res 1
m_rowhi:        .res 1
g_bytes:        .res 1
_ex_src:        .res 2      ; vg_expand: 1bpp rows (0 = blank)
_ex_rows:       .res 1
_ex_shift:      .res 1      ; 1 = shift each row right one pixel
        .segment "HIBSS"        ; scratch, never needs zeroing
_g_even:        .res 64     ; 4 bytes/row
_g_odd:         .res 80     ; 5 bytes/row (one nibble to the right)
        .bss

        .code

; ------------------------------------------------------------------
; void __fastcall__ vg_patch(uint8_t page) -- A = $D6 or $D7
_vg_patch:
        sta     _vg_bankreg_page
        sta     bank_a+2
        sta     bank_b+2
        sta     bl0+2
        sta     bl1+2
        sta     bl2+2
        sta     blstart+2
        sta     blbusy+2
        sta     bank_c+2
        lda     #$FF
        sta     _vg_cur_bank
        lda     #0
        sta     q_off
        sta     q_off+1
        rts

; ------------------------------------------------------------------
; set_colour: pc_hi/pc_lo from _plot_c
set_colour:
        lda     _plot_c
        and     #$0F
        sta     pc_lo
        asl
        asl
        asl
        asl
        sta     pc_hi
        rts

; plot_row: plot _plot_x at row prow (0-511) of the buffer at bank pbase
plot_row:
        lda     prow+1
        lsr                     ; bit 8 -> carry
        lda     prow
        ror                     ; row >> 1
        lsr
        lsr
        lsr                     ; row >> 4
        clc
        adc     pbase
        ora     #$80            ; MGE
        cmp     _vg_cur_bank
        beq     pr_bank_ok
        sta     _vg_cur_bank
bank_a: sta     $D65F
pr_bank_ok:
        lda     prow
        and     #$0F
        ora     _vg_winhi
        sta     ptr1+1
        lda     _plot_x+1
        lsr
        lda     _plot_x
        ror                     ; x >> 1, carry = x & 1
        sta     ptr1
        ldy     #0
        bcs     pr_odd
        lda     (ptr1),y
        and     #$0F
        ora     pc_hi
        sta     (ptr1),y
        rts
pr_odd: lda     (ptr1),y
        and     #$F0
        ora     pc_lo
        sta     (ptr1),y
        rts

; plot_both: master row _plot_m, then the overview row from orow_tab
plot_both:
        lda     _plot_m
        sta     prow
        lda     _plot_m+1
        and     #$01
        sta     prow+1
        lda     #0
        sta     pbase
        jsr     plot_row
        ldx     _plot_m
        lda     _plot_m+1
        and     #$01
        bne     pb_hi
        lda     _orow_tab,x
        jmp     pb_ov
pb_hi:  lda     _orow_tab+256,x
pb_ov:  sta     prow
        lda     #0
        sta     prow+1
        lda     #OV_BANK
        sta     pbase
        jmp     plot_row

; void vg_plot2(void)
_vg_plot2:
        jsr     set_colour
        jmp     plot_both

; ------------------------------------------------------------------
; void vg_line(void) -- Bresenham from (_plot_x,_plot_m) to (_line_x1,_line_m1)
; _plot_x/_plot_m are used as the moving point.
_vg_line:
        jsr     set_colour
        ; dx = |x1 - x0|, sx
        lda     #0
        sta     l_sx
        sec
        lda     _line_x1
        sbc     _plot_x
        sta     l_dx
        lda     _line_x1+1
        sbc     _plot_x+1
        sta     l_dx+1
        bpl     ln_dxpos
        dec     l_sx            ; $FF = step -1
        sec
        lda     #0
        sbc     l_dx
        sta     l_dx
        lda     #0
        sbc     l_dx+1
        sta     l_dx+1
ln_dxpos:
        ; dy = |m1 - m0|, sy
        lda     #0
        sta     l_sy
        sec
        lda     _line_m1
        sbc     _plot_m
        sta     l_dy
        lda     _line_m1+1
        sbc     _plot_m+1
        sta     l_dy+1
        bpl     ln_dypos
        dec     l_sy
        sec
        lda     #0
        sbc     l_dy
        sta     l_dy
        lda     #0
        sbc     l_dy+1
        sta     l_dy+1
ln_dypos:
        ; x-major if dx >= dy
        lda     l_dx
        cmp     l_dy
        lda     l_dx+1
        sbc     l_dy+1
        bcc     ln_ymajor

; --- x-major: cnt = dx, err = dx / 2
        lda     l_dx
        sta     l_cnt
        lda     l_dx+1
        sta     l_cnt+1
        lsr
        sta     l_err+1
        lda     l_dx
        ror
        sta     l_err
lx_loop:
        jsr     plot_both
        lda     l_cnt
        ora     l_cnt+1
        bne     lx_more
        rts
lx_more:
        lda     l_cnt
        bne     :+
        dec     l_cnt+1
:       dec     l_cnt
        jsr     step_x
        ; err -= dy
        sec
        lda     l_err
        sbc     l_dy
        sta     l_err
        lda     l_err+1
        sbc     l_dy+1
        sta     l_err+1
        bpl     lx_loop
        jsr     step_m
        clc
        lda     l_err
        adc     l_dx
        sta     l_err
        lda     l_err+1
        adc     l_dx+1
        sta     l_err+1
        jmp     lx_loop

; --- y-major: cnt = dy, err = dy / 2
ln_ymajor:
        lda     l_dy
        sta     l_cnt
        lda     l_dy+1
        sta     l_cnt+1
        lsr
        sta     l_err+1
        lda     l_dy
        ror
        sta     l_err
ly_loop:
        jsr     plot_both
        lda     l_cnt
        ora     l_cnt+1
        bne     ly_more
        rts
ly_more:
        lda     l_cnt
        bne     :+
        dec     l_cnt+1
:       dec     l_cnt
        jsr     step_m
        sec
        lda     l_err
        sbc     l_dx
        sta     l_err
        lda     l_err+1
        sbc     l_dx+1
        sta     l_err+1
        bpl     ly_loop
        jsr     step_x
        clc
        lda     l_err
        adc     l_dy
        sta     l_err
        lda     l_err+1
        adc     l_dy+1
        sta     l_err+1
        jmp     ly_loop

step_x: lda     l_sx
        bne     sx_dec
        inc     _plot_x
        bne     :+
        inc     _plot_x+1
:       rts
sx_dec: lda     _plot_x
        bne     :+
        dec     _plot_x+1
:       dec     _plot_x
        rts

step_m: lda     l_sy
        bne     sm_dec
        inc     _plot_m
        bne     :+
        inc     _plot_m+1
:       rts
sm_dec: lda     _plot_m
        bne     :+
        dec     _plot_m+1
:       dec     _plot_m
        rts

; ------------------------------------------------------------------
; void vg_bcb_push(void) -- append _bcb to the queue at $3E000
_vg_bcb_push:
        lda     q_off+1         ; room for one more block?
        cmp     #>BCB_LIMIT
        bcc     bp_room
        bne     bp_full
        lda     q_off
        cmp     #<BCB_LIMIT
        bcc     bp_room
bp_full:
        jsr     _vg_flush
bp_room:
        lda     #(BCB_BANK | $80)
        cmp     _vg_cur_bank
        beq     :+
        sta     _vg_cur_bank
bank_b: sta     $D65F
:
        ; ptr1 = window + q_off
        lda     q_off
        sta     ptr1
        lda     q_off+1
        ora     _vg_winhi
        sta     ptr1+1
        ; chain: set NEXT on the previous block's control byte
        lda     q_off
        ora     q_off+1
        beq     bp_first
        lda     q_prev
        sta     ptr2
        lda     q_prev+1
        sta     ptr2+1
        ldy     #0
        lda     (ptr2),y
        ora     #$08
        sta     (ptr2),y
bp_first:
        ldy     #0              ; unrolled: 21 x (lda abs / sta (zp),y / iny)
        .repeat BCB_SIZE, I
        lda     _bcb+I
        sta     (ptr1),y
        .if I < BCB_SIZE-1
        iny
        .endif
        .endrep
        ; q_prev = ptr1 + 20
        clc
        lda     ptr1
        adc     #BCB_SIZE-1
        sta     q_prev
        lda     ptr1+1
        adc     #0
        sta     q_prev+1
        ; q_off += 21
        clc
        lda     q_off
        adc     #BCB_SIZE
        sta     q_off
        bcc     :+
        inc     q_off+1
:       rts

; void vg_flush(void) -- run the queue, wait until the blitter is idle
_vg_flush:
        lda     q_off
        ora     q_off+1
        beq     fl_done
        lda     #$00
bl0:    sta     $D650
        lda     #$E0
bl1:    sta     $D651
        lda     #$03
bl2:    sta     $D652
        lda     #$01
blstart:
        sta     $D653
fl_wait:
blbusy: lda     $D653
        bne     fl_wait
        lda     #0
        sta     q_off
        sta     q_off+1
fl_done:
        rts

; ------------------------------------------------------------------
; void vg_char(void) -- queue one glyph into the master and the overview
;   _ch_x    0-511
;   _ch_m    master row of the glyph's top line, 0-496
;   _ch_slot glyph slot 0-287
;   _ch_and/_ch_xor/_ch_mode     blitter transform, pass 1
;   _ch_and2/_ch_xor2/_ch_mode2  pass 2 ($FF in _ch_mode2 = none)
; Writes 2 or 4 blitter command blocks straight into the VRAM queue:
; master pass 1 field by field, the others copied from the one before
; and patched. One room check, bank switch and chain link per glyph.
_vg_char:
        ; tmp1 = destination byte column, tmp2 = glyph row bytes (4/5)
        lda     _ch_x+1
        lsr
        lda     _ch_x
        ror
        sta     tmp1
        lda     #4
        adc     #0              ; carry = odd x -> 5
        sta     tmp2
        ; tmp3 = clipped width - 1
        sta     tmp3
        lda     tmp1
        cmp     #252
        bcc     vc_noclip
        lda     #0
        sec
        sbc     tmp1            ; 256 - col
        cmp     tmp3
        bcs     vc_noclip
        sta     tmp3
vc_noclip:
        dec     tmp3

        ; ---- source addresses: s_tmp = slot*16 (or *8 for overview)
        ; master: even slot*64 + $2E000, odd slot*80 + $32800
        lda     _ch_slot
        sta     s_tmp
        lda     _ch_slot+1
        sta     s_tmp+1
        asl     s_tmp           ; *8
        rol     s_tmp+1
        asl     s_tmp
        rol     s_tmp+1
        asl     s_tmp
        rol     s_tmp+1
        lda     s_tmp           ; keep slot*8 for the overview
        sta     o_tmp
        lda     s_tmp+1
        sta     o_tmp+1
        asl     s_tmp           ; *16
        rol     s_tmp+1
        lda     s_tmp           ; ptr2 = slot*16
        sta     ptr2
        lda     s_tmp+1
        sta     ptr2+1
        asl     s_tmp           ; *64
        rol     s_tmp+1
        asl     s_tmp
        rol     s_tmp+1
        lda     tmp2
        cmp     #5
        beq     vc_m_odd
        clc
        lda     s_tmp
        adc     #<.loword($2E000)
        sta     m_src
        lda     s_tmp+1
        adc     #>.loword($2E000)
        sta     m_src+1
        lda     #^$2E000
        adc     #0
        sta     m_src+2
        jmp     vc_ov_src
vc_m_odd:
        clc                     ; slot*64 + slot*16 + $32800
        lda     s_tmp
        adc     ptr2
        sta     s_tmp
        lda     s_tmp+1
        adc     ptr2+1
        sta     s_tmp+1
        clc
        lda     s_tmp
        adc     #<.loword($32800)
        sta     m_src
        lda     s_tmp+1
        adc     #>.loword($32800)
        sta     m_src+1
        lda     #^$32800
        adc     #0
        sta     m_src+2
vc_ov_src:
        ; overview: even slot*32 + $38200, odd slot*40 + $3A600
        lda     o_tmp           ; slot*8
        sta     ptr2
        lda     o_tmp+1
        sta     ptr2+1
        asl     o_tmp
        rol     o_tmp+1
        asl     o_tmp           ; slot*32
        rol     o_tmp+1
        lda     tmp2
        cmp     #5
        beq     vc_o_odd
        clc
        lda     o_tmp
        adc     #<.loword($38200)
        sta     o_src
        lda     o_tmp+1
        adc     #>.loword($38200)
        sta     o_src+1
        lda     #^$38200
        adc     #0
        sta     o_src+2
        jmp     vc_orow
vc_o_odd:
        clc
        lda     o_tmp
        adc     ptr2
        sta     o_tmp
        lda     o_tmp+1
        adc     ptr2+1
        sta     o_tmp+1
        clc
        lda     o_tmp
        adc     #<.loword($3A600)
        sta     o_src
        lda     o_tmp+1
        adc     #>.loword($3A600)
        sta     o_src+1
        lda     #^$3A600
        adc     #0
        sta     o_src+2
vc_orow:
        ldx     _ch_m
        lda     _ch_m+1
        and     #$01
        sta     m_rowhi
        bne     :+
        lda     _orow_tab,x
        jmp     :++
:       lda     _orow_tab+256,x
:       sta     o_row

        ; ---- room: 42 or 84 bytes
        lda     #BCB_SIZE*2
        ldx     _ch_mode2
        cpx     #$FF
        beq     :+
        lda     #BCB_SIZE*4
:       sta     g_bytes
        clc
        adc     q_off
        sta     tmp4            ; low byte of the new end
        lda     q_off+1
        adc     #0
        cmp     #$10            ; past 4096?
        bcc     vc_room
        bne     vc_full
        lda     tmp4
        beq     vc_room         ; exactly 4096 is fine
vc_full:
        jsr     _vg_flush
vc_room:
        lda     #(BCB_BANK | $80)
        cmp     _vg_cur_bank
        beq     :+
        sta     _vg_cur_bank
bank_c: sta     $D65F
:       lda     q_off
        sta     ptr1
        lda     q_off+1
        ora     _vg_winhi
        sta     ptr1+1
        ; chain from the previous block
        lda     q_off
        ora     q_off+1
        beq     vc_first
        lda     q_prev
        sta     ptr2
        lda     q_prev+1
        sta     ptr2+1
        ldy     #0
        lda     (ptr2),y
        ora     #$08
        sta     (ptr2),y
vc_first:
        ; ---- block 1: master, pass 1 (written field by field)
        ldy     #0
        lda     m_src
        sta     (ptr1),y
        iny
        lda     m_src+1
        sta     (ptr1),y
        iny
        lda     m_src+2
        sta     (ptr1),y
        iny
        lda     tmp2            ; src step y
        sta     (ptr1),y
        iny
        lda     #0
        sta     (ptr1),y
        iny
        lda     #1              ; src step x
        sta     (ptr1),y
        iny
        lda     tmp1            ; dst = row*256 + col
        sta     (ptr1),y
        iny
        lda     _ch_m
        sta     (ptr1),y
        iny
        lda     m_rowhi
        sta     (ptr1),y
        iny
        lda     #0              ; dst step y = 256
        sta     (ptr1),y
        iny
        lda     #1
        sta     (ptr1),y
        iny
        sta     (ptr1),y        ; dst step x = 1
        iny
        lda     tmp3            ; width - 1
        sta     (ptr1),y
        iny
        lda     #0
        sta     (ptr1),y
        iny
        lda     #15             ; height - 1
        sta     (ptr1),y
        iny
        lda     _ch_and
        sta     (ptr1),y
        iny
        lda     _ch_xor
        sta     (ptr1),y
        iny
        lda     #0
        sta     (ptr1),y        ; collision mask
        iny
        sta     (ptr1),y        ; zoom
        iny
        sta     (ptr1),y        ; pattern
        iny
        lda     _ch_mode
        ora     #$08            ; more blocks follow
        sta     (ptr1),y

        lda     _ch_mode2
        cmp     #$FF
        beq     vc_ov1
        ; ---- block 2: master, pass 2
        jsr     next_copy
        ldy     #15
        lda     _ch_and2
        sta     (ptr1),y
        iny
        lda     _ch_xor2
        sta     (ptr1),y
        ldy     #20
        lda     _ch_mode2
        ora     #$08
        sta     (ptr1),y
vc_ov1:
        ; ---- block 3: overview, pass 1
        jsr     next_copy
        ldy     #0
        lda     o_src
        sta     (ptr1),y
        iny
        lda     o_src+1
        sta     (ptr1),y
        iny
        lda     o_src+2
        sta     (ptr1),y
        ldy     #7
        lda     o_row
        sta     (ptr1),y
        iny
        lda     #^$20000
        sta     (ptr1),y
        ldy     #14
        lda     #6
        sta     (ptr1),y
        iny
        lda     _ch_and
        sta     (ptr1),y
        iny
        lda     _ch_xor
        sta     (ptr1),y
        ldy     #20
        lda     _ch_mode2
        cmp     #$FF
        beq     vc_last1
        lda     _ch_mode
        ora     #$08
        sta     (ptr1),y
        ; ---- block 4: overview, pass 2
        jsr     next_copy
        ldy     #15
        lda     _ch_and2
        sta     (ptr1),y
        iny
        lda     _ch_xor2
        sta     (ptr1),y
        ldy     #20
        lda     _ch_mode2
        sta     (ptr1),y        ; last: no NEXT
        jmp     vc_done
vc_last1:
        lda     _ch_mode
        sta     (ptr1),y        ; last: no NEXT
vc_done:
        ; q_prev = ptr1 + 20, q_off += g_bytes
        clc
        lda     ptr1
        adc     #BCB_SIZE-1
        sta     q_prev
        lda     ptr1+1
        adc     #0
        sta     q_prev+1
        clc
        lda     q_off
        adc     g_bytes
        sta     q_off
        bcc     :+
        inc     q_off+1
:       rts

; void vg_text(void) -- queue a run of normal-size glyphs from _ch_x
; slot = char + _tx_base (16-bit: M0 -32, M1 +64, M2 +128, M3 +192)
; must be 0..287; stops at the right edge. Caller sets _ch_m and the
; blitter transform.
_vg_text:
        lda     #0
        sta     tx_i
vt_loop:
        lda     tx_i
        cmp     _tx_count
        bcs     vt_done
        lda     _tx_str
        sta     tx_ptr
        lda     _tx_str+1
        sta     tx_ptr+1
        ldy     tx_i
        lda     (tx_ptr),y
        ; slot = char + base, 16-bit
        clc
        adc     _tx_base
        sta     _ch_slot
        lda     _tx_base+1
        adc     #0
        sta     _ch_slot+1
        bmi     vt_next         ; below 0
        cmp     #1
        bcc     vt_draw         ; 0-255
        bne     vt_next         ; >= 512
        lda     _ch_slot
        cmp     #<(288-256)
        bcs     vt_next         ; >= 288
vt_draw:
        jsr     _vg_char
vt_next:
        inc     tx_i
        clc
        lda     _ch_x
        adc     #8
        sta     _ch_x
        bcc     :+
        inc     _ch_x+1
:       lda     _ch_x+1
        cmp     #2
        bcc     vt_loop         ; x < 512
vt_done:
        rts

; copy the block at ptr1 to ptr1+21 and move ptr1 there
next_copy:
        clc
        lda     ptr1
        adc     #BCB_SIZE
        sta     ptr2
        lda     ptr1+1
        adc     #0
        sta     ptr2+1
        ldy     #0
        .repeat BCB_SIZE, I
        lda     (ptr1),y
        sta     (ptr2),y
        .if I < BCB_SIZE-1
        iny
        .endif
        .endrep
        lda     ptr2
        sta     ptr1
        lda     ptr2+1
        sta     ptr1+1
        rts

; ------------------------------------------------------------------
; void vg_expand(void) -- 1bpp rows -> HR 4bpp, even and odd-x forms
; A set pixel becomes nibble $F. For row byte b, hi = b>>4, lo = b&15:
;   even: TA[hi] TB[hi] TA[lo] TB[lo]
;   odd:  OA[hi] OB[hi] OC[hi]|OD[lo] OB[lo] OE[lo]
        .rodata
TA:     .byte $00,$00,$00,$00,$0F,$0F,$0F,$0F,$F0,$F0,$F0,$F0,$FF,$FF,$FF,$FF
TB:     .byte $00,$0F,$F0,$FF,$00,$0F,$F0,$FF,$00,$0F,$F0,$FF,$00,$0F,$F0,$FF
OA:     .byte $00,$00,$00,$00,$00,$00,$00,$00,$0F,$0F,$0F,$0F,$0F,$0F,$0F,$0F
OB:     .byte $00,$00,$0F,$0F,$F0,$F0,$FF,$FF,$00,$00,$0F,$0F,$F0,$F0,$FF,$FF
OC:     .byte $00,$F0,$00,$F0,$00,$F0,$00,$F0,$00,$F0,$00,$F0,$00,$F0,$00,$F0
OD:     .byte $00,$00,$00,$00,$00,$00,$00,$00,$0F,$0F,$0F,$0F,$0F,$0F,$0F,$0F
OE:     .byte $00,$F0,$00,$F0,$00,$F0,$00,$F0,$00,$F0,$00,$F0,$00,$F0,$00,$F0

        .code
_vg_expand:
        lda     _ex_src
        sta     ptr1
        lda     _ex_src+1
        sta     ptr1+1
        lda     #0
        sta     tmp1            ; source row index
        sta     tmp2            ; even output index
        sta     tmp3            ; odd output index
ex_row:
        lda     tmp1
        cmp     _ex_rows
        bcc     :+
        rts
:       lda     ptr1+1
        beq     ex_blank        ; NULL source -> blank row
        ldy     tmp1
        lda     (ptr1),y
        ldx     _ex_shift
        beq     :+
        lsr
:       jmp     ex_have
ex_blank:
        lda     #0
ex_have:
        sta     tmp4
        and     #$0F
        sta     ptr2            ; lo nibble
        lda     tmp4
        lsr
        lsr
        lsr
        lsr
        sta     ptr2+1          ; hi nibble
        ; even
        ldy     tmp2
        ldx     ptr2+1
        lda     TA,x
        sta     _g_even,y
        lda     TB,x
        sta     _g_even+1,y
        ldx     ptr2
        lda     TA,x
        sta     _g_even+2,y
        lda     TB,x
        sta     _g_even+3,y
        tya
        clc
        adc     #4
        sta     tmp2
        ; odd
        ldy     tmp3
        ldx     ptr2+1
        lda     OA,x
        sta     _g_odd,y
        lda     OB,x
        sta     _g_odd+1,y
        lda     OC,x
        ldx     ptr2
        ora     OD,x
        sta     _g_odd+2,y
        lda     OB,x
        sta     _g_odd+3,y
        lda     OE,x
        sta     _g_odd+4,y
        tya
        clc
        adc     #5
        sta     tmp3
        inc     tmp1
        jmp     ex_row
