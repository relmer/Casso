; Print a message and wait for a key.

        .setcpu "6502"
        .macpack apple2
        .include "hello.inc"

.zeropage
text:   .res 2

.code

.proc main
        jsr HOME
        print greeting
        print prompt
        jsr RDKEY

        .repeat 4, I
        lda table + I
        ora #HIGH_BIT
        jsr COUT
        .endrepeat

        rts
.endproc

.proc print_text
        sta text
        stx text+1
        ldy #0
:       lda (text),y
        beq :+
        jsr COUT
        iny
        bne :-
:       rts
.endproc

.rodata

greeting:
        scrcode "Hello from Casso"
        .byte CR, 0
prompt: scrcode "Press a key "
        .byte 0

.data

table:  .byte "Bye", '!'
size    = * - table

.bss

buffer: .res 256

        .assert size = 4, error, "The table has four characters"
        .assert .sizeof(main) < 256, error, "main fits in a page"
