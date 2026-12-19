;
; PLATOTerm VBXE - hardware spike (Milestone 1)
; Fast HR pixel plot into a 512-pixel-wide, 4bpp VRAM buffer via MEMAC A.
;
; Buffer layout: 256 bytes per line, so one 4K MEMAC bank holds 16 lines.
;   VRAM address = base + y*256 + x/2
;   bank   = base_bank + (y >> 4)
;   window = $8000 + (y & 15) * 256 + (x >> 1)
; Assumes the LEFT pixel of each byte is the HIGH nibble. The spike's
; diagonal-line test shows a zig-zag if that assumption is wrong.
;

        .export _plot_x, _plot_y, _plot_c, _plot_base_bank, _vb_cur_bank
        .export _vb_set_regbase, _vb_plot
        .importzp ptr1

        .bss
_plot_x:        .res 2
_plot_y:        .res 2
_plot_c:        .res 1

        .data
_plot_base_bank: .byte 0
_vb_cur_bank:    .byte $FF

        .code

; void vb_set_regbase(uint8_t hi)  -- hi = $D6 or $D7, in A
_vb_set_regbase:
        sta     bankreg+2
        rts

; void vb_plot(void)
_vb_plot:
        ; bank = base_bank + (y >> 4), y is 0..511
        lda     _plot_y+1
        lsr                     ; bit 8 of y -> carry
        lda     _plot_y
        ror                     ; A = y >> 1 (8 bits)
        lsr
        lsr
        lsr                     ; A = y >> 4
        clc
        adc     _plot_base_bank
        ora     #$80            ; MGE: global MEMAC enable
        cmp     _vb_cur_bank
        beq     plot_bankok
        sta     _vb_cur_bank
bankreg:
        sta     $D65F           ; MEMAC_BANK_SEL (page patched at init)
plot_bankok:
        lda     _plot_y
        and     #$0F
        ora     #>$8000
        sta     ptr1+1
        lda     _plot_x+1
        lsr                     ; bit 8 of x -> carry
        lda     _plot_x
        ror                     ; A = x >> 1, carry = x & 1
        sta     ptr1
        ldy     #0
        lda     _plot_c
        and     #$0F
        bcs     @odd
        ; even x: high nibble
        asl
        asl
        asl
        asl
        sta     tmp
        lda     (ptr1),y
        and     #$0F
        ora     tmp
        sta     (ptr1),y
        rts
@odd:
        sta     tmp
        lda     (ptr1),y
        and     #$F0
        ora     tmp
        sta     (ptr1),y
        rts

        .bss
tmp:    .res 1
