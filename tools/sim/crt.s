; minimal startup for the py65 test: zero BSS, set C stack, call main, then BRK
        .export __STARTUP__ : absolute = 1
        .import _main, zerobss, initlib
        .import __MAIN_START__, __MAIN_SIZE__, __STACKSIZE__
        .include "zeropage.inc"
        .segment "STARTUP"
        ldx #$FF
        txs
        cld
        jsr zerobss
        lda #<$9C00
        sta c_sp
        lda #>$9C00
        sta c_sp+1
        jsr initlib
        jsr _main
        brk
