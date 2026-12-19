;
; PLATOTerm VBXE - mouse cursor Y callback
;
; cc65's P/M cursor callbacks put the cursor at scanline y + 32 (the top
; of the standard ANTIC screen). The VBXE XDL starts at scanline 8, so this
; wrapper passes y - 24 on: mouse y then equals the XDL line under the
; cursor. touch.c copies the standard callback table, points movey here
; and patches the jump below with the original movey.
;
        .export _touch_movey, _touch_movey_next

        .code
_touch_movey:
        sec
        sbc     #24
_touch_movey_next = * + 1
        jmp     $0000
