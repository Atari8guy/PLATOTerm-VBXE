;
; PLATOTerm VBXE - row primitives for PLATO paint (flood fill)
;
; Work on one buffer row at a time. A row is 256 bytes (512 HR pixels),
; never crosses a 4K bank, so after fp_setrow the row is (ptr) + 0..255
; and byte index = x >> 1. Left pixel = high nibble.
;
;   _fp_base  buffer base bank ($00 master, $20 overview)
;   _fp_y     row (0-511)
;   _fp_c     colour being replaced (the seed pixel's colour); any other
;             colour is a border
;   _fp_f     fill colour
;   _fp_x0, _fp_x1, _fp_want  arguments; result in _fp_x0
;

        .export _fp_base, _fp_y, _fp_c, _fp_f, _fp_x0, _fp_x1, _fp_want
        .export _fp_setrow, _fp_get, _fp_find_r, _fp_find_l, _fp_fill
        .import _vg_winhi, _vg_cur_bank, _vg_bankreg_page

        .zeropage
fp_ptr: .res 2

        .bss
_fp_base:  .res 1
_fp_y:     .res 2
_fp_c:     .res 1
_fp_f:     .res 1
f_lo:      .res 1
_fp_x0:    .res 2
_fp_x1:    .res 2
_fp_want:  .res 1           ; find: 0 = find a border pixel, 1 = find a non-border pixel
c_hi:      .res 1

        .code

; void fp_setrow(void) -- map row _fp_y of buffer _fp_base
_fp_setrow:
        lda     _vg_bankreg_page
        sta     fp_bank+2
        lda     _fp_y+1
        lsr
        lda     _fp_y
        ror
        lsr
        lsr
        lsr                     ; y >> 4
        clc
        adc     _fp_base
        ora     #$80
        cmp     _vg_cur_bank
        beq     :+
        sta     _vg_cur_bank
fp_bank:
        sta     $D65F
:       lda     _fp_y
        and     #$0F
        ora     _vg_winhi
        sta     fp_ptr+1
        lda     #0
        sta     fp_ptr
        lda     _fp_c
        and     #$0F
        sta     cc
        asl
        asl
        asl
        asl
        ora     cc
        sta     cc
        lda     _fp_f
        and     #$0F
        sta     f_lo
        asl
        asl
        asl
        asl
        sta     c_hi
        rts

; pixel at x (A = lo, X = hi bit) -> A = nibble
get_at:
        stx     tmpx
        lsr     tmpx            ; bit 8 -> carry
        ror                     ; A = x >> 1, carry = x & 1
        tay
        lda     (fp_ptr),y
        bcs     :+
        lsr
        lsr
        lsr
        lsr
        rts
:       and     #$0F
        rts

; uint8_t fp_get(void) -- pixel at _fp_x0 in the current row
_fp_get:
        lda     _fp_x0
        ldx     _fp_x0+1
        jsr     get_at
        ldx     #0
        rts

; is the pixel at _fp_x0 what we want? -> carry set = yes
test_x0:
        lda     _fp_x0
        ldx     _fp_x0+1
        jsr     get_at
        cmp     _fp_c
        bne     t_border
        lda     _fp_want        ; non-border pixel
        bne     t_yes
        clc
        rts
t_border:
        lda     _fp_want
        beq     t_yes
        clc
        rts
t_yes:  sec
        rts

;
; void fp_find_r(void) -- first x in [_fp_x0, _fp_x1] matching _fp_want,
; else _fp_x1 + 1; result in _fp_x0.
; Works a byte (two pixels) at a time where it can:
;   want 0 (find a pixel != c): a byte equal to cc ($cc) is skipped whole
;   want 1 (find a pixel == c): a byte with neither nibble == c is skipped
_fp_find_r:
        ; rem = x1 - x0 + 1 (stop if x1 < x0)
        sec
        lda     _fp_x1
        sbc     _fp_x0
        sta     rem
        lda     _fp_x1+1
        sbc     _fp_x0+1
        sta     rem+1
        bcs     :+
        rts                     ; x1 < x0: result x0 (= x1 + 1)
:       inc     rem
        bne     :+
        inc     rem+1
:       ; Y = x0 >> 1
        lda     _fp_x0+1
        lsr
        lda     _fp_x0
        ror
        tay
        bcc     fr_even
        ; odd start: test the low nibble alone
        lda     (fp_ptr),y
        and     #$0F
        jsr     match           ; carry set = wanted
        bcs     fr_ret
        jsr     adv1
        iny
        lda     rem
        ora     rem+1
        beq     fr_ret
fr_even:
        ; at least two pixels left?
        lda     rem+1
        bne     fr_pair
        lda     rem
        cmp     #2
        bcc     fr_last
fr_pair:
        lda     (fp_ptr),y
        ldx     _fp_want
        bne     fr_w1
        ; want 0: skip a byte that is all c
        cmp     cc
        beq     fr_skip2
        lsr
        lsr
        lsr
        lsr
        cmp     _fp_c
        bne     fr_ret          ; left pixel differs
        jsr     adv1            ; so the right one does
        rts
fr_w1:  ; want 1: hit if either nibble == c
        sta     tmpb
        lsr
        lsr
        lsr
        lsr
        cmp     _fp_c
        beq     fr_ret          ; left pixel
        lda     tmpb
        and     #$0F
        cmp     _fp_c
        bne     fr_skip2
        jsr     adv1            ; right pixel
        rts
fr_skip2:
        clc
        lda     _fp_x0
        adc     #2
        sta     _fp_x0
        bcc     :+
        inc     _fp_x0+1
:       sec
        lda     rem
        sbc     #2
        sta     rem
        bcs     :+
        dec     rem+1
:       iny
        lda     rem
        ora     rem+1
        bne     fr_even
fr_ret: rts
fr_last:
        ; one pixel left (even x): high nibble
        lda     rem
        beq     fr_ret
        lda     (fp_ptr),y
        lsr
        lsr
        lsr
        lsr
        jsr     match
        bcs     fr_ret
        jmp     adv1            ; not found: x0 = x1 + 1

; carry set if nibble A is what _fp_want asks for
match:  cmp     _fp_c
        beq     m_eq
        lda     _fp_want        ; differs: wanted if want 0
        bne     m_no
        sec
        rts
m_eq:   lda     _fp_want        ; equal: wanted if want 1
        beq     m_no
        sec
        rts
m_no:   clc
        rts

; x0 += 1, rem -= 1 (keeps Y)
adv1:   inc     _fp_x0
        bne     :+
        inc     _fp_x0+1
:       lda     rem
        bne     :+
        dec     rem+1
:       dec     rem
        rts

; void fp_find_l(void) -- first x going down from _fp_x0 to _fp_x1 that
; matches, else _fp_x1 - 1 ($FFFF when _fp_x1 = 0); result in _fp_x0
_fp_find_l:
fl_loop:
        lda     _fp_x0+1
        bmi     fl_done         ; went below 0
        lda     _fp_x0
        cmp     _fp_x1
        lda     _fp_x0+1
        sbc     _fp_x1+1
        bcc     fl_done         ; x0 < x1
        jsr     test_x0
        bcs     fl_done
        lda     _fp_x0
        bne     :+
        dec     _fp_x0+1
:       dec     _fp_x0
        jmp     fl_loop
fl_done:
        rts

; void fp_fill(void) -- set pixels _fp_x0.._fp_x1 of the current row to the
; fill colour: edge nibbles one at a time, whole bytes in between
_fp_fill:
        lda     _fp_x1
        cmp     _fp_x0
        lda     _fp_x1+1
        sbc     _fp_x0+1
        bcc     ff_done         ; x1 < x0
        ; first byte, last byte
        lda     _fp_x0+1
        lsr
        lda     _fp_x0
        ror
        sta     fb_first
        lda     #0
        rol
        sta     fb_odd0         ; x0 odd?
        lda     _fp_x1+1
        lsr
        lda     _fp_x1
        ror
        sta     fb_last
        lda     #0
        rol
        sta     fb_odd1         ; x1 odd?
        lda     fb_first
        cmp     fb_last
        bne     ff_multi
        ; one byte: x0 and x1 in the same byte
        tay
        lda     fb_odd0
        bne     ff_lo_only      ; x0 odd -> x1 is the same odd pixel
        lda     fb_odd1
        bne     ff_whole        ; both pixels
        jmp     ff_hi_only      ; just the left pixel
ff_multi:
        ldy     fb_first
        lda     fb_odd0
        beq     :+
        jsr     ff_lo_only      ; left edge: right pixel of the first byte
        iny
        jmp     ff_mid
:
ff_mid: ; whole bytes up to (but not including) the last byte
        lda     c_hi
        ora     f_lo
        sta     tmpb
ff_mloop:
        cpy     fb_last
        beq     ff_tail
        lda     tmpb
        sta     (fp_ptr),y
        iny
        jmp     ff_mloop
ff_tail:
        lda     fb_odd1
        bne     ff_whole        ; last byte fully covered
        ; x1 even: only the left pixel of the last byte
ff_hi_only:
        lda     (fp_ptr),y
        and     #$0F
        ora     c_hi
        sta     (fp_ptr),y
        rts
ff_lo_only:
        lda     (fp_ptr),y
        and     #$F0
        ora     f_lo
        sta     (fp_ptr),y
        rts
ff_whole:
        lda     c_hi
        ora     f_lo
        sta     (fp_ptr),y
ff_done:
        rts

        .bss
tmpx:   .res 2
rem:    .res 2
tmpb:   .res 1
cc:     .res 1
fb_first: .res 1
fb_last:  .res 1
fb_odd0:  .res 1
fb_odd1:  .res 1
