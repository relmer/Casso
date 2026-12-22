; ---------------------------------------------------------------------------
; Sider: a module of the link program. Facts about a First Class Peripherals
; Sider's card, ROM and controller for Casso Explorer's Sider report. Nothing
; is written to the drive: the controller is sent test drive ready and
; request sense alone.
;
; Sider probe (CMDSIDER): the part, the card's slot and a page. The reply is
; one Sider probe packet as sendpage builds it: the part as the sequence
; number, 256 bytes and their CRC-16/XMODEM. Bytes the part doesn't use are
; 0, and parts 1 to 3 with slot 0 reply with zeros.
;
; Part 0, slots: for each slot 1 to 7, the bytes at $Cn01, $Cn03, $Cn05,
; $Cn07 and $CnFF, five a slot. Byte 35 is the slot of a Multi-OS Sider
; card, $59 at $CnFF and "(C) XEBEC" at $Cn50, or 0 with none; with two
; cards, the higher slot.
;
; Part 1, ROM: page 0 is $Cn00 to $CnFF. Pages 1 to 7 are $C800 to $CEFF a
; page each, read after $CFFF and $Cn00, so the card's ROM is the one
; selected.
;
; Part 2, status: the card's status register, $C0n0, sampled through a test
; drive ready command sent as the ROM sends a command. The six command bytes
; are zeros in this code and are not taken from the request.
;
;    0      0 when the command completed; 1 for no REQ after selection, 2 for
;           no REQ after the command, 3 for a REQ with no status phase, 4 for
;           no REQ for the message byte. After 1 to 4 the controller is reset
;           with a pulse on the control register, as the ROM resets it.
;    1      the status with the bus idle
;    2      after the ID bit is written to $C0n0 and SEL is pulsed on $C0n1
;    3, 4   the polls of the status until REQ, low byte first, 15 cycles a
;           poll; the wait ends at 65,536
;    5      the status at that REQ
;    6-11   the status before each command byte is written
;    12     after the last
;    13     the status at the next REQ; the wait ends at 15 times 65,536 polls
;    14, 15 that wait's polls, low 16 bits
;    16     the completion byte, read from $C0n1
;    17     the status at the REQ after it
;    18     the message byte, read from $C0n1
;    19     the status after it
;
; Part 3, sense: request sense through the ROM's command block call at
; $Cn1A. Byte 0 is 1 when the call returns with C set, and bytes 1 to 4 are
; the four sense bytes. The zero page is saved and restored around the call
; and the Disk II's motor is turned off first, as in the block module.
; ---------------------------------------------------------------------------

; CMDSIDER is assigned ahead of this source by LinkProgram, from
; CassoLinkCodec::kCommands.
ZPBUF      = $5400              ; the zero page during the ROM's call
SIDROMLEN  = 9
SIDROMAT   = $50                ; where "(C) XEBEC" is in the slot page
FOUNDAT    = 35                 ; part 0: the Sider card's slot

        .org $5000
        .byte 'C', 'M', 5, 1    ; Sider, version 1
        .word PROGVER
        .word modend - $5000
        .word 0                 ; the CRC, which the PC fills in
        .byte 1
        .byte CMDSIDER
        .word sprobe

; Zero page the program doesn't use.
sptr     = $50                  ; and $51: a page of a card's ROM

sprobe: ldx #0
        txa
spclr:  sta p_PAGEBUF,x
        inx
        bne spclr
        lda p_PKTBUF+1
        and #7
        sta sslot
        ora #$C0
        sta spage
        lda sslot
        asl a
        asl a
        asl a
        asl a
        sta sx
        lda p_PKTBUF
        bne sppart
        jmp slots
sppart: ldx sslot
        beq spsend
        cmp #1
        bne spp2
        jmp srom
spp2:   cmp #2
        bne spp3
        jmp sstat
spp3:   cmp #3
        bne spsend
        jmp ssense
spsend: lda #CMDSIDER
        ldx p_PKTBUF
        jsr p_sendpage
        jmp p_main

; slots: part 0.
slots:  lda #0
        sta sptr
        lda #$C1
        sta sptr+1
        ldx #0
slslot: ldy #1
slbyte: lda (sptr),y
        sta p_PAGEBUF,x
        inx
        iny
        iny
        cpy #9
        bne slbyte
        ldy #$FF
        lda (sptr),y
        sta p_PAGEBUF,x
        inx
        cmp #$59
        bne slnext
        ldy #SIDROMAT+SIDROMLEN-1
slrom:  lda (sptr),y
        cmp sidrom-SIDROMAT,y
        bne slnext
        dey
        cpy #SIDROMAT-1
        bne slrom
        lda sptr+1
        and #7
        sta p_PAGEBUF+FOUNDAT
slnext: inc sptr+1
        lda sptr+1
        cmp #$C8
        bne slslot
        jmp spsend

; srom: part 1.
srom:   lda $CFFF
        lda #0
        sta sptr
        lda spage
        sta sptr+1
        ldy #0
        lda (sptr),y            ; $Cn00, for the card's ROM at $C800
        lda p_PKTBUF+2
        and #7
        beq srcopy
        clc
        adc #$C7
        sta sptr+1
srcopy: ldy #0
srbyte: lda (sptr),y
        sta p_PAGEBUF,y
        iny
        bne srbyte
        jmp spsend

; sstat: part 2. The writes are the instructions the ROM uses, STA $C080,X and
; STA $C081,X, so an NMOS 6502's read ahead of each write is the same too.
sstat:  php
        sei
        jsr p_slow              ; the polls are counted
        ldx sx
        lda $C080,x
        sta p_PAGEBUF+1
        lda #1                  ; the controller's ID bit
        sta $C080,x
        lda #$80                ; SEL, on and off
        sta $C081,x
        lda #0
        sta $C081,x
        lda $C080,x
        sta p_PAGEBUF+2
        ldy #1
        jsr swait
        sta p_PAGEBUF+5
        lda scnt
        sta p_PAGEBUF+3
        lda scnt+1
        sta p_PAGEBUF+4
        lda #1
        bcs stbad
        ldy #0
stcmd:  lda $C080,x
        sta p_PAGEBUF+6,y
        lda #0
        sta $C080,x
        iny
        cpy #6
        bne stcmd
        lda $C080,x
        sta p_PAGEBUF+12
        ldy #15
        jsr swait
        sta p_PAGEBUF+13
        lda scnt
        sta p_PAGEBUF+14
        lda scnt+1
        sta p_PAGEBUF+15
        lda #2
        bcs stbad
        lda p_PAGEBUF+13
        and #$40                ; the status phase
        bne ststat
        lda #3
        bne stbad
ststat: lda $C081,x
        sta p_PAGEBUF+16
        ldy #15
        jsr swait
        sta p_PAGEBUF+17
        lda #4
        bcs stbad
        lda $C081,x
        sta p_PAGEBUF+18
        lda $C080,x
        sta p_PAGEBUF+19
        lda #0
        beq stend
stbad:  pha
        lda #$20                ; the controller's reset, on and off
        sta $C081,x
        lda #0
        sta $C081,x
        pla
stend:  sta p_PAGEBUF
        jsr p_fast
        plp
        jmp spsend

; swait: the status polled until REQ, bit 7, for Y times 65,536 polls at
; most. The status is in A, the polls' low 16 bits in scnt, and C is set
; when the wait ends with no REQ.
swait:  lda #0
        sta scnt
        sta scnt+1
swloop: lda $C080,x
        bmi swgot
        inc scnt
        bne swloop
        inc scnt+1
        bne swloop
        dey
        bne swloop
        sec
        rts
swgot:  clc
        rts

; ssense: part 3.
ssense: jsr p_motoroff
        ldx #0
sszs:   lda $00,x
        sta ZPBUF,x
        inx
        bne sszs
        lda spage
        sta ssjsr+2
        php
        sei
        jsr p_slow              ; the ROM counts loops while it waits
        lda #>sscmd
        ldy #<sscmd
ssjsr:  jsr $C01A               ; patched: $Cn1A, the command block call
        lda #0
        rol a
        sta p_PAGEBUF
        jsr p_fast
        ldx #0
sszr:   lda ZPBUF,x
        sta $00,x
        inx
        bne sszr
        plp
        ldx #3
sscopy: lda ssbuf,x
        sta p_PAGEBUF+1,x
        dex
        bpl sscopy
        jmp spsend

sslot:   .byte 0                ; the request's slot
spage:   .byte 0                ; and its page, $Cn
sx:      .byte 0                ; and its registers' index, $n0
scnt:    .word 0                ; swait: the polls
sscmd:   .byte $03, 0, 0, 0, 0, 0 ; request sense
         .word ssbuf            ; and its buffer
ssbuf:   .byte 0, 0, 0, 0
sidrom:  .byte $28, $43, $29, $20, $58, $45, $42, $45, $43 ; "(C) XEBEC"

modend:
