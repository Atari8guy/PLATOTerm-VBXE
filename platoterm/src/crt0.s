;
; Startup code for cc65 (ATARI version)
;
; Contributing authors:
;       Mark Keates
;       Freddy Offenga
;       Christian Groessler
;       Stefan Haubenthal
;

        .export         __STARTUP__ : absolute = 1      ; Mark as startup
        .export         _exit, start, excexit, SP_save

        .import         initlib, donelib
        .import         callmain, zerobss
        .import         __RESERVED_MEMORY__
        .import         __MAIN_START__, __MAIN_SIZE__
        .import         __LOWCODE_RUN__, __LOWCODE_SIZE__
.ifdef __ATARIXL__
        .import         __STACKSIZE__
        .import         sram_init
        .import         scrdev
        .import         findfreeiocb
        .forceimport    sramprep                        ; force inclusion of the "shadow RAM preparation" load chunk
        .include        "save_area.inc"
.endif

        .include        "zeropage.inc"
        .include        "atari.inc"

; ------------------------------------------------------------------------

.segment        "STARTUP"

; Real entry point:

start:

; Clear the BSS data.

        jsr     zerobss

; Set up the stack.

        tsx
        stx     SP_save

; PLATOTerm VBXE: switch BASIC off on an XL/XE so the program, the C stack
; and the VBXE window all fit. Only when RAMTOP is below $C0 and the RAM
; under BASIC answers after the switch; then reopen E: so the screen and
; MEMTOP move to the top of RAM.

        lda     RAMTOP
        cmp     #$C0
        bcs     basic_done              ; nothing in the way
        lda     PORTB
        pha
        ora     #$02                    ; BASIC off
        sta     PORTB
        lda     $A000                   ; is there RAM there now?
        pha
        eor     #$FF
        sta     $A000
        cmp     $A000
        bne     basic_rom               ; still ROM (400/800 cartridge)
        pla
        sta     $A000
        pla                             ; drop the saved PORTB
        lda     #$01
        sta     BASICF                  ; BASIC stays off on RESET
        lda     #$C0
        sta     RAMTOP
        ldx     #$00                    ; IOCB 0: close and reopen E:
        lda     #CLOSE
        sta     ICCOM,x
        jsr     CIOV
        ldx     #$00
        lda     #OPEN
        sta     ICCOM,x
        lda     #<edev
        sta     ICBAL,x
        lda     #>edev
        sta     ICBAH,x
        lda     #$0C
        sta     ICAX1,x
        lda     #$00
        sta     ICAX2,x
        jsr     CIOV
        jmp     basic_done
basic_rom:
        pla                             ; byte read from $A000 (ROM, untouched)
        pla
        sta     PORTB                   ; restore
basic_done:

; Report the memory usage.

        lda     APPMHI
        ldx     APPMHI+1
        sta     APPMHI_save             ; remember old APPMHI value
        stx     APPMHI_save+1

        sec
        lda     MEMTOP
        sbc     #<__RESERVED_MEMORY__
        sta     APPMHI                  ; initialize our APPMHI value
        sta     c_sp                      ; set up runtime stack part 1
        lda     MEMTOP+1
        sbc     #>__RESERVED_MEMORY__
        sta     APPMHI+1
        sta     c_sp+1                    ; set up runtime stack part 2

; Call the module constructors.

        jsr     initlib

; Push the command-line arguments; and, call main().

        jsr     callmain

; Call the module destructors. This is also the exit() entry.

_exit:  ldx     SP_save
        txs                     ; Restore stack pointer

; Restore the system stuff.

excexit:jsr     donelib         ; Run module destructors; 'excexit' is called from the exec routine

; Back to DOS.

        rts

; *** end of main startup code

; ------------------------------------------------------------------------

.bss

SP_save:        .res    1
APPMHI_save:	.res    2

.rodata
edev:           .byte   "E:", $9B

; ------------------------------------------------------------------------

.segment "LOWCODE"       ; have at least one (empty) segment of LOWCODE, so that the next line works even if the program doesn't make use of this segment
.assert (__LOWCODE_RUN__ + __LOWCODE_SIZE__ <= $4000 || __LOWCODE_RUN__ > $7FFF || __LOWCODE_SIZE__ = 0), warning, "'lowcode area' reaches into $4000..$7FFF bank memory window"
; check for LOWBSS_SIZE = 0 not needed since the only file which uses LOWBSS (irq.s) also uses LOWCODE
; check for LOWCODE_RUN > $7FFF is mostly for cartridges, where this segment is loaded high (into cart ROM)
; there is a small chance that if the user loads the program really high, LOWCODE is above $7FFF, but LOWBSS is below -- no warning emitted in this case
