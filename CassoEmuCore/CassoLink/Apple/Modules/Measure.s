; ---------------------------------------------------------------------------
; Measure: a module of the link program. The nibbles between sector 0's
; address field on one track and on the next, for a capture's track alignment.
;
; Measure track (CMDMEASURE): the drive, the track and the read's
; percentages. The reply is Track measure, then Status.
;
; It reads address fields only, so it writes to no disk buffer, and it stays
; loaded until an operation that does.
; ---------------------------------------------------------------------------

; CMDMEASURE and the other commands are assigned ahead of this source by
; LinkProgram, from CassoLinkCodec::kCommands.
        .org $5000
        .byte 'C', 'M', 6, 1    ; measure, version 1
        .word PROGVER
        .word modend - $5000
        .word 0                 ; the CRC, which the PC fills in
        .byte 1
        .byte CMDMEASURE
        .word domeasure

; msfind's loop has few cycles to spare for each nibble, so none of its
; branches may cross a page, which costs a cycle more. MSSPAN is its bytes to
; msover, and it starts at a page boundary only when they would cross one
; where it is. A unit test checks the span.
MSSPAN   = $C4
        if (* & $FF) > ($100 - MSSPAN)
        .align 256
        endif

; msfind: the nibbles read counted in mcnt until sector 0's address field on
; `track` is read through its sector number, with the field's volume in mvol.
; Each nibble is compared as it arrives, so none is missed while another is
; decoded. C is set when the count is $5000, about three turns.
msfind: lda p_track
        lsr a
        ora #$AA
        sta mtodd
        lda p_track
        ora #$AA
        sta mteven
        ldx p_diskx
msread: lda p_Q6L,x
        bpl msread
        inc mcnt
        bne msd5
        inc mcnt+1
        ldy mcnt+1
        cpy #$50
        bcc msd5
        jmp msover
msd5:   cmp #$D5
        bne msread
msr1:   lda p_Q6L,x
        bpl msr1
        inc mcnt
        bne msaa
        inc mcnt+1
msaa:   cmp #$AA
        bne msd5
msr2:   lda p_Q6L,x
        bpl msr2
        inc mcnt
        bne ms96
        inc mcnt+1
ms96:   cmp #$96
        bne msd5
msv1:   lda p_Q6L,x
        bpl msv1
        inc mcnt
        bne msv1s
        inc mcnt+1
msv1s:  sta mvodd
msv2:   lda p_Q6L,x
        bpl msv2
        inc mcnt
        bne msv2s
        inc mcnt+1
msv2s:  sta mveven
mst1:   lda p_Q6L,x
        bpl mst1
        inc mcnt
        bne mst1c
        inc mcnt+1
mst1c:  cmp mtodd
        bne msd5
mst2:   lda p_Q6L,x
        bpl mst2
        inc mcnt
        bne mst2c
        inc mcnt+1
mst2c:  cmp mteven
        bne msmiss
mss1:   lda p_Q6L,x
        bpl mss1
        inc mcnt
        bne mss1c
        inc mcnt+1
mss1c:  cmp #$AA                ; sector 0's odd bits
        bne msmiss
mss2:   lda p_Q6L,x
        bpl mss2
        inc mcnt
        bne mss2c
        inc mcnt+1
mss2c:  cmp #$AA                ; and its even bits
        bne msmiss
        lda mvodd
        sec
        rol a
        and mveven
        sta mvol
        clc
        rts
msmiss: jmp msd5                ; out of a branch's range
msover: sec
        rts

; msstep: stepto, with a fixed delay of 1,023 cycles for each millisecond. The
; step takes the same number of cycles at 1 MHz on every Apple and in every
; build, as the PC converts it to a share of the disk's turn
; (TrackMeasures::kStepCycles). The program's delayms takes longer on a IIgs and
; a //c Plus, and changes with the program, so it isn't used here. A //c Plus is
; at 1 MHz for about 50 ms after each access to its drive, longer than either
; delay. No branch may cross a page. A unit test counts the cycles.
STEPSPAN = $52                  ; the bytes from msstep to msdelay's end
        if (* & $FF) > ($100 - STEPSPAN)
        .align 256
        endif
msstep: ldx p_drive
        lda p_curhalf-1,x
        cmp p_target
        beq msthere
        bcc msup
        sec
        sbc #1
        jmp msmove
msup:   clc
        adc #1
msmove: ldy p_curhalf-1,x       ; the phase that is on
        sta p_curhalf-1,x
        and #3
        asl a
        ora p_diskx
        tax
        lda p_PHASEON,x
        lda #12
        jsr msdelay
        tya
        and #3
        asl a
        ora p_diskx
        tax
        lda p_PHASEOFF,x
        jmp msstep
msthere: lda #25
        jsr msdelay
        lda p_curhalf-1,x
        and #3
        asl a
        ora p_diskx
        tax
        lda p_PHASEOFF,x
        rts

; msdelay: A times 1,023 cycles. Y is saved, and X isn't used.
msdelay: sty p_savex
msouter: ldy #203
msinner: dey
        bne msinner
        sec
        sbc #1
        bne msouter
        ldy p_savex
        rts
msstend:

; Measure track: on the track before `track`, sector 0's address field found;
; the arm stepped to `track` by msstep, whose time is always the same; and the
; nibbles read counted until sector 0's address field on it is read through
; its sector number, then on to its next pass. Every nibble read is counted,
; so a count is a time. Track measure has the first count, the second less
; the field's nine nibbles, so a turn's, each low byte first, and the field's
; volume; then the status. On track 0 the first count is 0.
domeasure: lda p_PKTBUF+1
        sta mtrack
        lda p_PKTBUF+3          ; the percentages, after the sector count begin takes,
        sta p_PKTBUF+4          ; so the bar is drawn with the read's share
        lda p_PKTBUF+2
        sta p_PKTBUF+3
        lda #0
        sta p_PKTBUF+2          ; no sector count for begin
        sta mfirst
        sta mfirst+1
        lda mtrack
        beq msbegin
        dec p_PKTBUF+1          ; begun on the track before
msbegin: lda #p_OPREAD
        jsr p_begin
        bcs msdone
        jsr p_slow              ; to opdone, as main ends it
        lda #0
        sta mcnt
        sta mcnt+1
        lda mtrack
        beq msturn
        lda #0
        sta p_sector
        jsr p_findsector
        bcs msdone
        lda mtrack
        sta p_track
        asl a
        sta p_target
        jsr msstep
        jsr msfind
        bcs msnone
        lda mcnt
        sta mfirst
        lda mcnt+1
        sta mfirst+1
        jmp msagain
msturn: jsr msfind
        bcs msnone
msagain: lda #9                 ; the field's nibbles read so far
        sta mcnt
        lda #0
        sta mcnt+1
        jsr msfind
        bcs msnone
        sec
        lda mcnt
        sbc #9
        sta mcnt
        lda mcnt+1
        sbc #0
        sta mcnt+1
        jsr sendmeasure
        jmp msdone
msnone: lda #p_ERRNOTFND
        sta p_err
msdone: jmp p_opdone

; sendmeasure: Track measure, with mfirst, mcnt and mvol.
sendmeasure: ldx #0
mshead: lda mshdr,x
        jsr p_putb
        inx
        cpx #mshend-mshdr
        bne mshead
        lda #0
        sta p_peor
        lda mfirst
        jsr p_putpe
        lda mfirst+1
        jsr p_putpe
        lda mcnt
        jsr p_putpe
        lda mcnt+1
        jsr p_putpe
        lda mvol
        jsr p_putpe
        lda p_peor
        jmp p_putb

mshdr:  .byte $C1, $05, $00, CMDMEASURED, $C1 ^ $05 ^ $00 ^ CMDMEASURED
mshend:
mtrack: .byte 0                 ; the track measured
mfirst: .byte 0, 0              ; the nibbles from the step to sector 0
mcnt:   .byte 0, 0              ; the nibbles counted
mvol:   .byte 0                 ; sector 0's address field's volume
mvodd:  .byte 0                 ; and its two nibbles
mveven: .byte 0
mtodd:  .byte 0                 ; the track's two nibbles
mteven: .byte 0

modend:
