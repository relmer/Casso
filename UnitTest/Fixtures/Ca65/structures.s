; Structures, enumerations, scopes, and conditional source.

        .pc02
        .org $6000

.enum Color
        Black
        Green
        White = 7
.endenum

.struct Sprite
        xpos    .word
        ypos    .byte
        color   .byte
        image   .addr
.endstruct

.scope screen
base    = $2000
.proc clear
        stz base
        inx
        bne clear
        rts
.endproc
.endscope

.define SPRITES 3
.define at(index, field) sprites + (index) * .sizeof(Sprite) + Sprite::field

start:  jsr screen::clear
        ldy #0
@loop:  lda #Color::White
        sta at 0, color
        sta at {SPRITES - 1}, color
        iny
        cpy #SPRITES
        bne @loop
        jmp (vector)

.if SPRITES > 2 && .defined(screen::base)
        .byte "many"
.else
        .byte "few"
.endif

vector: .addr start
        .dbyt start
        .lobytes start, vector
        .hibytes start, vector
        .align 16
sprites:
        .tag Sprite
        .res .sizeof(Sprite) * (SPRITES - 1), $FF
