; ---------------------------------------------------------------------------
; StepTest: a module of the link program. Tests of a floppy drive's arm for
; Casso Explorer's drive test window: the stepper test, the alignment reads,
; and the quarter-track scan's position read.
;
; The commands are CMDDTSCAN, CMDDTSCANR, CMDSTSTEP, CMDSTSTEPR, CMDSTALIGN,
; CMDSTALIGNR, CMDDTCHECK, CMDDTCHECKR, CMDDTGO, CMDDTRESULTS and CMDDTPAGE.
; They are assigned ahead of this source by LinkProgram, from
; CassoLinkCodec::kCommands.
;
; The results area, its header, Send results, the controller check and the
; disk check are in DiagCommon.s.
; ---------------------------------------------------------------------------

; The results area: 8 bytes, then the test's data. Eight pages, as
; DriveTest.s's, so Send results is the same for every diagnostics module.
DTRESPAGES = 8
DTRESLEN   = DTRESPAGES * 256

; The stepper test and the alignment reads (ststep and stalign).
STSTEPID   = 5                  ; the stepper test's test id
STALIGNID  = 6                  ; and the alignment reads'

; The quarter-track scan (dtscan).
DTSCANID   = 3                  ; its test id
QPOS       = 140                ; the positions, 0 to 139; entry 140 is the re-read of track 0
QGROUP     = 4                  ; positions in each CMDDTSCANR
QREADLIM   = 24                 ; qread's nibbles, in 256s: 6,144, and the fields' about a revolution
QSETTLE    = 25                 ; ms for the arm to settle between two phases
QNOSYNC    = 1                  ; the flags' bit for a position with no prologue
QUNITSHIFT = 5                  ; the valid nibbles are stored divided by 32
QANYHI     = 32                 ; qany's wait: 32 rounds of 256 polls, about 0.1 seconds

; The stepper test's writes, reads and results.
STVOL      = $A5                ; the volume in each address field the stepper test writes
STMAXQ     = 139                ; the last position the arm is taken to
STSTEPMS   = 20                 ; ms between two quarter steps
STSETTLE   = 25                 ; ms for the arm to settle at a position
STBACK     = 8                  ; quarter steps past a position, two tracks, before the reads from below
STERPAGES  = 28                 ; sterase's bytes, in 256s: 229,376 cycles, about 1.1 revolutions
STREADLIM  = 28                 ; stread's nibbles, in 256s: 7,168, about 1.1 revolutions
STMAXF     = 32                 ; the address fields' track bytes stread stores
STGAP1     = 608                ; self-sync bytes before sector 0
STGAP2     = 5                  ; and between an address field and its data field
STGAP3     = 10                 ; and after each data field

; The alignment reads.
ALTRKS     = 8                  ; the test tracks, in altrks
ALOFFS     = 5                  ; the positions read for each, -2 to +2 quarter steps
ALREADLEN  = 5                  ; a read's bytes: fields of the track below, the track and the track above, others, and prologues
ALTRKLEN   = 2 * ALOFFS * ALREADLEN ; a track's reads, from below and from above
ALREREAD   = ALTRKS * ALTRKLEN  ; the read of track 0 at the end, after the tracks' reads
ALUSEAT    = 2 * ALREADLEN + 1  ; in a track's reads, the track's fields at its position from below
ALUSE      = 16                 ; the fewest of those for a usable disk: a revolution's
ALFIELDS   = 64                 ; alread's prologues: 4 revolutions of 16 sectors
ALREADLIM  = 112                ; and its nibbles, in 256s: 28,672, about 4.5 revolutions
ALEND      = $FF                ; CMDSTALIGNR's track for the read of track 0 at the end

        .org $5000
        .byte 'C', 'M', 7, 5    ; step test, version 5
        .word PROGVER
        .word modend - $5000
        .word 0                 ; the CRC, which the PC fills in
        .byte 5
        .byte CMDDTRESULTS
        .word dtres
        .byte CMDDTCHECK
        .word ckrun
        .byte CMDDTSCAN
        .word dtscan
        .byte CMDSTSTEP
        .word ststep
        .byte CMDSTALIGN
        .word stalign

; Zero page the program doesn't use, after DiagCommon.s's dtptr.
qp       = $52                  ; and $53: a position's 4 bytes in the results area
qnl      = $54                  ; qread: the valid nibbles, low byte
qnh      = $55                  ; and high byte
qtl      = $56                  ; and every nibble counted, low byte
qlim     = $57                  ; and the 256s of them left to read
qwl      = $58                  ; qany: its wait, low byte
qwh      = $59                  ; and high byte
stepg    = $5A                  ; sterase: the 256s of bytes left to write
stp      = $52                  ; and $53, as qp, which only dtscan uses: a position's reads in the results area

        .include "DiagCommon.s"

; The stepper test's results, after DiagCommon.s's VTRACKS.
STS0LEN    = 6                  ; a track's reads in stage 0: three of 2 bytes
STS1       = VTRACKS * STS0LEN  ; stage 1's reads, after stage 0's in the data
STS1LEN    = 12                 ; a position's reads in stage 1: six of 2 bytes
STT0       = STS1 + QPOS * STS1LEN ; the two reads of track 0, after stage 1's
STSTART    = $FE                ; CMDSTSTEPR's position for the first read of track 0
STEND      = $FF                ; and for the read at the end

; ---------------------------------------------------------------------------
; The stepper test and the alignment reads
; ---------------------------------------------------------------------------

; Stepper test (CMDSTSTEP): drive, stage, first and last. It writes, so it
; runs only as a disk check's go-ahead (dtguard); without one it ends with
; status 7 before anything is written.
;
; Stage 0 tests whole tracks, first and last 0 to 34. Track 0 is written and
; read, then each track from the first to the last is written, at position 4
; times the track, then each is read from the last down to the first, a
; quarter track above it, at it, and a quarter track below it, and track 0 is
; read again at the end. A read is 2 bytes (stread): the address fields with
; the stepper test's volume and a good checksum, then the track byte most of
; them have, which is the position they were written at, or $FF for none.
; Each track's reads go out as a CMDSTSTEPR of the track and its 6 bytes, the
; reads below, at, and above it; the reads of track 0 as one of STSTART and
; one of STEND with 2 bytes.
;
; Stage 1 tests quarter tracks, first and last 0 to 139. At each position the
; positions 2 below and 2 above it are erased (sterase) and it is written.
; Then it is read from above: the arm goes 2 above it and steps down, with a
; read a quarter track above it, at it, and a quarter track below it. The arm
; goes on down two tracks (STBACK), back up to the position, and down 2, and
; it is read from below: a quarter track below it, at it, and a quarter track
; above it. A read beyond the arm's travel is not made and is $FF, $FF. Each
; position's reads go out as a CMDSTSTEPR of the position and its 12 bytes:
; those from above, then those from below, each below, at and above it.
;
; The reads are stored in the results area at DTDATA: stage 0's 6 bytes a
; track, stage 1's 12 bytes a position at STS1, and track 0's two reads at
; STT0. A read not made is $FF, $FF. A stage 1 run after a stage 0 run doesn't
; clear stage 0's reads. DTPASS is the stage plus 1, and DTDONE the
; tracks or positions tested. Cancel is taken between tracks and positions.
; The arm ends at the half track nearest it, with its phases off, and the
; program's position for the drive is set to it.
;
; With the disk write-protected the test ends with status 3, and with no
; nibble from the drive at track 0 with status 4, before anything is written.
ststep: jsr dtguard
        bcc ssarmed
        lda #STSTEPID
        jsr dtbegin
        lda #DTNOCHECK
        jmp dtend
ssarmed: lda p_PKTBUF+1
        and #1
        sta sstage
        beq ssfresh
        lda dtarea+DTTEST
        cmp #STSTEPID
        bne ssfresh
        lda #0                  ; stage 1 after stage 0: stage 0's reads aren't cleared
        sta dtarea+DTSTATUS
        jsr dtopen
        jmp ssset
ssfresh: lda #STSTEPID
        jsr dtbegin
        jsr stfill
ssset:  lda sstage
        clc
        adc #1
        sta dtarea+DTPASS
        lda #0
        sta dtarea+DTDONE
        sta dtarea+DTDONE+1
        ldx #VTRACKS-1
        lda sstage
        beq sslim
        ldx #QPOS-1
sslim:  stx stlim
        lda p_PKTBUF+3
        cmp stlim
        bcc sslast
        lda stlim
sslast: sta slast
        lda p_PKTBUF+2
        cmp slast
        bcc ssfirst
        lda slast
ssfirst: sta spos
        jsr p_motoron
        jsr p_wpsense
        bcc sswp
        lda #DTPROT
        jmp dtend
sswp:   ldx p_drive             ; stage 0: the arm to track 0's stop, from as far out as it can be
        lda sstage
        beq ssrecal
        lda p_curhalf-1,x       ; stage 1: from where stage 0 parked it, when known
        cmp #$FF
        bne ssknown
ssrecal: lda #80
        sta p_curhalf-1,x
ssknown: lda #0
        sta p_target
        sta scur
        jsr p_stepto
        ldx p_diskx
        jsr dsany
        bcc ssdisk
        lda #DTNODISK
        jmp dtend
ssdisk: lda sstage
        beq ss0
        jmp ss1

; Stage 0: whole tracks.
ss0:    lda #2
        sta sreclen
        lda #0
        jsr stgo
        lda #0
        jsr stwrite
        jsr stclear
        jsr stread
        ldx #0
        jsr stput
        lda #<(dtarea+DTDATA+STT0)
        sta stp
        lda #>(dtarea+DTDATA+STT0)
        sta stp+1
        lda #STSTART
        jsr stsend
        lda #<(dtarea+DTDATA)
        sta stbase
        lda #>(dtarea+DTDATA)
        sta stbase+1
        lda #STS0LEN
        sta sreclen
        lda spos
        sta stq
s0write: lda stq                ; each track written, first to last
        asl a
        asl a
        pha
        jsr stgo
        pla
        jsr stwrite
        jsr dtpoll
        bcc s0wnext
        jmp sscancel
s0wnext: lda stq
        cmp slast
        beq s0read
        inc stq
        jmp s0write
s0read: jsr stclear             ; each track read, last to first
        lda stq
        asl a
        asl a
        clc
        adc #1
        jsr stgo
        jsr stread
        ldx #4
        jsr stput
        lda stq
        asl a
        asl a
        jsr stgo
        jsr stread
        ldx #2
        jsr stput
        lda stq
        beq s0send              ; nothing below track 0
        asl a
        asl a
        sec
        sbc #1
        jsr stgo
        jsr stread
        ldx #0
        jsr stput
s0send: lda stq
        jsr stplace
        lda stq
        jsr stsend
        jsr stdone
        jsr dtpoll
        bcc s0rnext
        jmp sscancel
s0rnext: lda stq
        cmp spos
        beq s0end
        dec stq
        jmp s0read
s0end:  lda #0                  ; track 0 read again
        jsr stgo
        jsr stclear
        jsr stread
        ldx #0
        jsr stput
        lda #2
        sta sreclen
        lda #<(dtarea+DTDATA+STT0+2)
        sta stp
        lda #>(dtarea+DTDATA+STT0+2)
        sta stp+1
        lda #STEND
        jsr stsend
        lda #DTOK
        jmp stend
sscancel: lda #DTCANCELED
        jmp stend

; Stage 1: quarter tracks.
ss1:    lda #<(dtarea+DTDATA+STS1)
        sta stbase
        lda #>(dtarea+DTDATA+STS1)
        sta stbase+1
        lda #STS1LEN
        sta sreclen
s1pos:  jsr stclear
        lda spos                ; 2 below erased
        cmp #2
        bcc s1up
        sbc #2
        jsr stgo
        jsr stfree
        jsr sterase
s1up:   lda spos                ; and 2 above, or the last position
        clc
        adc #2
        cmp #STMAXQ+1
        bcc s1above
        lda #STMAXQ
        sta stq
        jmp s1write
s1above: sta stq
        jsr stgo
        jsr stfree
        jsr sterase
s1write: lda spos               ; the position written
        jsr stgo
        jsr stfree
        lda spos
        jsr stwrite
        lda stq                 ; read from above
        jsr stgo
        lda spos
        cmp #STMAXQ
        beq s1at
        clc
        adc #1
        jsr stgo
        jsr stread
        ldx #4
        jsr stput
s1at:   lda spos
        jsr stgo
        jsr stread
        ldx #2
        jsr stput
        lda spos
        beq s1back
        sec
        sbc #1
        jsr stgo
        jsr stread
        ldx #0
        jsr stput
s1back: lda spos                ; down two tracks, back up, and down 2
        sec
        sbc #STBACK
        bcs s1far
        lda #0
s1far:  jsr stgo
        lda spos
        jsr stgo
        lda spos
        sec
        sbc #2
        bcs s1low
        lda #0
s1low:  jsr stgo
        lda spos                ; read from below
        beq s1bat
        sec
        sbc #1
        jsr stgo
        jsr stread
        ldx #6
        jsr stput
s1bat:  lda spos
        jsr stgo
        jsr stread
        ldx #8
        jsr stput
        lda spos
        cmp #STMAXQ
        beq s1send
        clc
        adc #1
        jsr stgo
        jsr stread
        ldx #10
        jsr stput
s1send: lda spos
        jsr stplace
        lda spos
        jsr stsend
        jsr stdone
        jsr dtpoll
        bcc s1next
        jmp sscancel
s1next: lda spos
        cmp slast
        beq s1done
        inc spos
        jmp s1pos
s1done: lda #DTOK
        jmp stend

; stend: the test's end with status A, after the arm is parked (stpark).
stend:  pha
        jsr stpark
        pla
        jmp dtend

; stdone: one more track or position tested.
stdone: inc dtarea+DTDONE
        bne stdn
        inc dtarea+DTDONE+1
stdn:   rts

; stfill: the data of the results area $FF, every read not made.
stfill: lda #<dtarea
        sta stp
        lda #>dtarea
        sta stp+1
        ldx #DTRESPAGES
        ldy #DTDATA
        lda #$FF
stfloop: sta (stp),y
        iny
        bne stfloop
        inc stp+1
        dex
        bne stfloop
        rts

; stclear: sres's reads $FF, not made.
stclear: ldx #STS1LEN-1
        lda #$FF
stcloop: sta sres,x
        dex
        bpl stcloop
        rts

; stput: stread's read into sres at X.
stput:  lda sgood
        sta sres,x
        lda smode
        sta sres+1,x
        rts

; stplace: stp at record A of the stage, stbase plus A times sreclen.
stplace: tax
        lda stbase
        sta stp
        lda stbase+1
        sta stp+1
        cpx #0
        beq splend
spladd: clc
        lda stp
        adc sreclen
        sta stp
        bcc splnext
        inc stp+1
splnext: dex
        bne spladd
splend: rts

; stsend: sreclen bytes of sres stored at stp and sent as CMDSTSTEPR, after
; the position in A: a whole track in stage 0 and a quarter-track position in
; stage 1. The status line is drawn with the quarter-track position, and with
; track 0 for STSTART and STEND, the reads of track 0.
stsend: sta dtpkt
        cmp #STSTART
        bcc stsknown
        lda #0
stsknown: ldx sstage
        bne stsq
        asl a
        asl a
stsq:   jsr dtquart
        ldy #0
stscopy: lda sres,y
        sta (stp),y
        sta dtpkt+1,y
        iny
        cpy sreclen
        bne stscopy
        iny
        tya
        tax
        lda #CMDSTSTEPR
        jmp dtsend

; stwrite: the track under the head written (vplay) with 16 sectors whose
; address fields have the stepper test's volume and A as their track byte.
stwrite: jsr stbuild
        jmp vplay

; stbuild: DTSTRM, the stream vplay writes: STGAP1 self-sync bytes, then for
; each sector 0 to 15 its address field, STGAP2 self-sync bytes, a data
; field of 342 zeros and its checksum, and STGAP3 self-sync bytes, then the
; end mark. The track byte is A. Format and verify formats these tracks
; again before it rewrites a data field in place, so STGAP2 needn't be
; DriveTest.s's VGAP2.
stbuild: sta stbyte
        lda #<DTSTRM
        sta vp
        lda #>DTSTRM
        sta vp+1
        lda #0
        tax
        jsr vputn               ; 256
        jsr vputn               ; 256, with X 0 again
        ldx #STGAP1-512
        jsr vputn
        lda #0
        sta stsec
sbsec:  lda #$D5
        jsr vput
        lda #$AA
        jsr vput
        lda #$96
        jsr vput
        lda #STVOL
        jsr vput44
        lda stbyte
        jsr vput44
        lda stsec
        jsr vput44
        lda #STVOL
        eor stbyte
        eor stsec
        jsr vput44
        jsr vepi
        lda #0
        ldx #STGAP2
        jsr vputn
        lda #$D5
        jsr vput
        lda #$AA
        jsr vput
        lda #$AD
        jsr vput
        lda p_wrtab             ; the disk byte of the value 0
        ldx #0
        jsr vputn               ; 256 of the 342 values
        ldx #87                 ; the other 86, and the checksum, 0
        jsr vputn
        jsr vepi
        lda #0
        ldx #STGAP3
        jsr vputn
        inc stsec
        lda stsec
        cmp #16
        bne sbsec
        lda #p_PEND
        jmp vput

; stread: the position under the head read (srscan), then smode, the track
; byte most of its fields have, or $FF with none. Of two bytes with as many
; fields, the first read is smode.
stread: jsr srscan
        lda #$FF
        sta smode
        lda #0
        sta smcount
        ldx #0
smi:    cpx sgood
        bcs smdone
        lda sttrk,x
        ldy #0
        sty smn
smj:    cmp sttrk,y
        bne smjnext
        inc smn
smjnext: iny
        cpy sgood
        bne smj
        ldy smn
        cpy smcount
        bcc sminext
        beq sminext
        sty smcount
        sta smode
sminext: inx
        jmp smi
smdone: rts

; srscan: about a revolution of the position under the head, STREADLIM * 256
; nibbles, with interrupts off: each address field with the stepper test's
; volume and a good checksum counted in sgood, and its track byte stored in
; sttrk, up to STMAXF of them. Nibbles are counted as in ckcount, and at the
; limit vrcount ends srscan through vrend. No nibble from the drive in about
; 0.1 seconds (dsany) ends it with sgood 0.
srscan: lda #0
        sta sgood
        sta vrl
        lda #STREADLIM
        sta vrh
        php
        sei
        ldx p_diskx
        jsr dsany
        bcc src                 ; with the first nibble
srend:  plp
        rts
srnext: dec vrl
        bne srw
        dec vrh
        beq srend
srw:    lda p_Q6L,x
        bpl srw
src:    cmp #$D5
        bne srnext
sr2:    lda p_Q6L,x
        bpl sr2
        cmp #$AA
        bne src
sr3:    lda p_Q6L,x
        bpl sr3
        cmp #$96
        bne src
        ldy #0
sra1:   lda p_Q6L,x             ; volume, track, sector and checksum, 4 and 4
        bpl sra1
        sec
        rol a
        sta vtmp
sra2:   lda p_Q6L,x
        bpl sra2
        and vtmp
        sta vaddr,y
        iny
        cpy #4
        bne sra1
        lda #11
        jsr vrcount
        lda vaddr
        eor vaddr+1
        eor vaddr+2
        eor vaddr+3
        bne srnext              ; a bad checksum isn't counted
        lda vaddr
        cmp #STVOL
        bne srnext
        ldy sgood
        cpy #STMAXF
        bcs srnext
        lda vaddr+1
        sta sttrk,y
        inc sgood
        jmp srnext

; stgo: the arm to position A, a quarter step at a time, STSTEPMS apart, then
; STSETTLE for it to settle. An even position is a half track, under one
; phase, which is turned off after the pause. An odd position is between two
; half tracks, and both their phases stay on so the arm stays between
; them (Sather, Understanding the Apple IIe, chapter 9). Before the first
; step the phases of the position the arm is at are turned on.
stgo:   sta starget
        lda scur
        lsr a
        jsr stphon              ; the half track's phase
        lda scur
        lsr a
        bcc sgloop
        adc #0                  ; and for an odd position, the next one's
        jsr stphon
sgloop: lda scur
        cmp starget
        beq sgdone
        bcc sgup
        jsr stdown
        jmp sgstep
sgup:   jsr stup
sgstep: lda #STSTEPMS
        jsr p_delayms
        jmp sgloop
sgdone: lda #STSETTLE
        jsr p_delayms
        lda scur
        lsr a
        bcs sgodd
        jsr stphoff
sgodd:  rts

; stfree: the phases off before a write or an erase, at an odd position with
; phase 1 on. The drive doesn't write while phase 1 is on (Sather, page 9-7),
; and it is one of the two phases at the first and third quarters of every
; even track. The switches are 4 cycles apart, so the arm has no time to
; move to the phase that is turned off last. The next stgo turns both on
; again.
stfree: lda scur
        and #5
        cmp #1
        bne sfdone
        ldx p_diskx
        lda p_PHASEOFF,x
        lda p_PHASEOFF+4,x
        lda p_PHASEOFF+2,x
sfdone: rts

; stup: a quarter step up. From a half track the next phase is turned on,
; which puts the arm between the two; from between two half tracks the lower
; one's phase is turned off.
stup:   lda scur
        lsr a
        bcs suodd
        adc #1                  ; C clear
        jsr stphon
        jmp suinc
suodd:  jsr stphoff
suinc:  inc scur
        rts

; stdown: a quarter step down. From a half track the phase before it is
; turned on; from between two half tracks the upper one's phase is turned off.
stdown: lda scur
        lsr a
        bcs sdodd
        sbc #0                  ; C clear: the half track less 1
        jsr stphon
        jmp sddec
sdodd:  adc #0                  ; C set: the half track plus 1
        jsr stphoff
sddec:  dec scur
        rts

; stpark: the arm to a half track, a quarter step down from between two, its
; phase off, and the program's position for the drive set to it.
stpark: lda scur
        lsr a
        bcc spkhalf
        adc #0                  ; C set: the upper phase off
        jsr stphoff
        dec scur
        lda #STSETTLE
        jsr p_delayms
spkhalf: lda scur
        lsr a
        jsr stphoff
        ldx p_drive
        lda scur
        lsr a
        sta p_curhalf-1,x
        rts

; stphon and stphoff: phase A, of the 4, on or off.
stphon: and #3
        asl a
        ora p_diskx
        tax
        lda p_PHASEON,x
        rts
stphoff: and #3
        asl a
        ora p_diskx
        tax
        lda p_PHASEOFF,x
        rts

; ckgo: the disk check's go-ahead, with its command in A: the stepper test
; runs, and any other command ends the check with status 2.
ckgo:   cmp #CMDSTSTEP
        bne ckgono
        jmp ststep
ckgono: lda #DTCANCELED
        jmp dtend

; sterase, alone at a page's start, so no branch in it crosses a page and
; adds a cycle.
        .align 256

; sterase: about a revolution of the position under the head erased, with
; interrupts off: STERPAGES * 256 bytes of $00 written, so no flux
; transition is written (Sather, Understanding the Apple IIe, chapter 9). A
; byte goes to the drive every 32 cycles, as vplay's do.
sterase: php
        sei
        lda #STERPAGES
        sta stepg
        ldy #0
        ldx p_diskx
        lda p_Q6H,x
        lda p_Q7L,x
        lda #0
        sta p_Q7H,x             ; write mode, $00 loaded
        cmp p_Q6L,x             ; 4
        jsr vdly12              ; 12
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        jmp seloop              ; 3: 27 from the store
seloop: sta p_Q6H,x             ; 5: 32 after the last store
        cmp p_Q6L,x             ; 4, at once, or the latch loads twice
        dey                     ; 2
        beq sepage              ; 2 / 3
        jsr vdly12              ; 12
        nop                     ; 2
        nop                     ; 2
        jmp seloop              ; 3: 27 from the store
sepage: dec stepg               ; 5
        beq sedone              ; 2 / 3
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        jmp seloop              ; 3: 27 from the store
sedone: lda p_Q7L,x             ; read mode
        lda p_Q6L,x
        plp
        rts

; Alignment reads (CMDSTALIGN): the drive. Nothing is written, so no disk
; check comes first: no code of the alignment reads touches a soft switch but
; the phases, the motor through the program, and Q6L to read (Sather,
; Understanding the Apple IIe, chapter 9).
;
; Each test track of altrks is read at 5 positions: 2 quarter steps below it,
; 1 below, at it, 1 above, and 2 above. First from below: the arm goes
; STBACK below the first position and steps up through the 5, with a read
; (alread) at each. Then from above: the arm goes STBACK above the last
; position and steps down through the 5. A position below 0 or past STMAXQ
; isn't read, and its read is $FF 5 times. A read is 5 bytes: the address
; fields with a good checksum whose track byte is the track below, the
; track, and the track above, those with any other track byte, and the
; prologues. A track's 10 reads, from below and then from above, each in
; the order of the positions, are stored at DTDATA plus ALTRKLEN times the
; track's place in altrks and sent as a CMDSTALIGNR of the track and the 50
; bytes. Cancel is taken between tracks.
;
; Track 0 without a nibble, or without a prologue in its read at its
; position from below, ends the test with status 4: an empty drive can
; return noise, which is no different here from an unformatted disk. Any
; other track with fewer than ALUSE of its fields in that read is stored and
; sent without its reads from above, and ends the test with status 1: the
; disk can't be used, and the PC finds that from the track's reads. After
; the last track, the arm returns to track 0 and reads it again, stored at
; ALREREAD and sent as a CMDSTALIGNR of ALEND and its 5 bytes. The arm ends
; at the half track nearest it, with its phases off (stpark).
stalign: lda #STALIGNID
        jsr dtbegin
        jsr p_motoron
        ldx p_drive             ; the arm to track 0, from as far out as it can be when unknown
        lda p_curhalf-1,x
        cmp #$FF
        bne agknown
        lda #80
        sta p_curhalf-1,x
agknown: lda #0
        sta p_target
        sta scur
        jsr p_stepto
        ldx p_diskx
        jsr dsany
        bcc agdisk
        lda #DTNODISK
        jmp stend
agdisk: lda #<(dtarea+DTDATA)
        sta stbase
        lda #>(dtarea+DTDATA)
        sta stbase+1
        lda #0
        sta alix
agloop: ldx alix
        lda altrks,x
        sta altrk
        jsr dttrack
        lda altrk
        asl a
        asl a
        sta alctr
        ldx #ALTRKLEN-1         ; every read not made yet
        lda #$FF
agclr:  sta alres,x
        dex
        bpl agclr
        lda alctr               ; from below
        sec
        sbc #2+STBACK
        bcs agbelow
        lda #0
agbelow: jsr stgo
        lda #0
        sta aldir
        sta aloff
agup:   jsr alat
        inc aloff
        lda aloff
        cmp #ALOFFS
        bne agup
        lda alres+ALUSEAT       ; the track's fields at its position, from below
        cmp #ALUSE
        bcs aguse
        lda alix                ; track 0 without a prologue has no disk, or an unformatted one
        ora alres+ALUSEAT+3
        bne agbad
        lda #DTNODISK
        jmp stend
agbad:  jsr altrack
        lda #DTOK
        jmp stend
aguse:  lda alctr               ; from above
        clc
        adc #2+STBACK
        cmp #STMAXQ+1
        bcc agabove
        lda #STMAXQ
agabove: jsr stgo
        lda #ALOFFS*ALREADLEN
        sta aldir
        lda #ALOFFS-1
        sta aloff
agdown: jsr alat
        dec aloff
        bpl agdown
        jsr altrack
        jsr stdone
        jsr dtpoll
        bcc agnext
        jmp sscancel
agnext: inc alix
        lda alix
        cmp #ALTRKS
        beq agzero
        jmp agloop
agzero: lda #0                  ; track 0 read again
        sta altrk
        jsr stgo
        jsr alread
        ldy #0
        jsr alput
        lda #ALREADLEN
        sta sreclen
        lda #<(dtarea+DTDATA+ALREREAD)
        sta stp
        lda #>(dtarea+DTDATA+ALREREAD)
        sta stp+1
        lda #ALEND
        jsr alsend
        lda #DTOK
        jmp stend

; alat: the read at the position aloff quarter steps above the track's
; position less 2, stored in alres at aldir plus 5 times aloff. A position
; below 0 or past STMAXQ isn't read.
alat:   lda alctr
        clc
        adc aloff               ; the position plus 2
        cmp #2
        bcc alatend
        sbc #2                  ; C set
        cmp #STMAXQ+1
        bcs alatend
        jsr stgo
        jsr alread
        lda aloff
        asl a
        asl a
        adc aloff               ; C clear: aloff is at most 4
        adc aldir
        tay
        jsr alput
alatend: rts

; alput: alread's 5 counts into alres at Y.
alput:  lda allo
        sta alres,y
        lda althis
        sta alres+1,y
        lda alhi
        sta alres+2,y
        lda aloth
        sta alres+3,y
        lda alpro
        sta alres+4,y
        rts

; altrack: the track's reads, alres, stored in the track's place and sent.
altrack: lda #ALTRKLEN
        sta sreclen
        lda alix
        jsr stplace
        lda altrk
        jmp alsend

; alsend: sreclen bytes of alres stored at stp and sent as CMDSTALIGNR,
; after the track in A.
alsend: sta dtpkt
        ldy #0
alscopy: lda alres,y
        sta (stp),y
        sta dtpkt+1,y
        iny
        cpy sreclen
        bne alscopy
        iny
        tya
        tax
        lda #CMDSTALIGNR
        jmp dtsend

; alread: the position under the head read, with interrupts off, until
; ALFIELDS address field prologues, about 4 revolutions of a 16-sector
; track, or ALREADLIM * 256 nibbles. Each address field with a good
; checksum, of any volume, is counted by its track byte: allo for the track
; below altrk, althis for altrk, alhi for the track above, and aloth for
; any other. alpro counts the prologues. Nibbles are counted as in srscan,
; and at the limit vrcount ends alread through vrend. No nibble from the
; drive in about 0.1 seconds (dsany) ends it with every count 0.
;
; From an address field's last nibble to the next poll is about 90 cycles,
; under 3 nibbles of 32 cycles: the field's epilogue, so no prologue is
; missed.
alread: lda #0
        sta allo
        sta althis
        sta alhi
        sta aloth
        sta alpro
        sta vrl
        lda #ALREADLIM
        sta vrh
        php
        sei
        ldx p_diskx
        jsr dsany
        bcc lrc                 ; with the first nibble
lrend:  plp
        rts
lrnext: dec vrl
        bne lrw
        dec vrh
        beq lrend
lrw:    lda p_Q6L,x
        bpl lrw
lrc:    cmp #$D5
        bne lrnext
lr2:    lda p_Q6L,x
        bpl lr2
        cmp #$AA
        bne lrc
lr3:    lda p_Q6L,x
        bpl lr3
        cmp #$96
        bne lrc
        inc alpro
        ldy #0
        jsr dtmark
lra1:   lda p_Q6L,x             ; volume, track, sector and checksum, 4 and 4
        bpl lra1
        sec
        rol a
        sta vtmp
        nop
        nop
        nop
lra2:   lda p_Q6L,x
        bpl lra2
        and vtmp
        sta vaddr,y
        iny
        cpy #4
        bne lra1
        lda #11
        jsr vrcount
        lda vaddr
        eor vaddr+1
        eor vaddr+2
        eor vaddr+3
        bne lrlim               ; a bad checksum isn't counted
        lda vaddr+1
        sec
        sbc altrk
        beq lrthis
        cmp #1
        beq lrhi
        cmp #$FF
        beq lrlo
        inc aloth
        jmp lrlim
lrthis: inc althis
        jmp lrlim
lrhi:   inc alhi
        jmp lrlim
lrlo:   inc allo
lrlim:  lda alpro
        cmp #ALFIELDS
        bcs lrstop
        jmp lrnext
lrstop: jmp lrend

; ---------------------------------------------------------------------------
; The quarter-track scan
; ---------------------------------------------------------------------------

; Scan (CMDDTSCAN), with the drive, the first position and the last, each 0
; to 139: about a revolution read at each position (qread), and its counts
; stored at DTDATA plus 4 times the position (qstore): the valid nibbles
; divided by 32, the D5 AA 96 prologues, the address fields with a good
; checksum, and the flags. Bit 0 of the flags is set when no prologue was
; found, which includes a position where no nibble came from the drive, so a
; position scanned is never 4 zeros, which are a position not scanned.
; Nothing is written to the disk.
;
; A position is a quarter track. The arm goes to an even one, a half track,
; with the program's stepto; for an odd one, to the half track before it,
; then both that half track's phase and the next one's are turned on while
; the read runs, which puts the arm between them (Sather, Understanding
; the Apple IIe, chapter 9). They are turned off after the read.
;
; CMDDTSCANR goes out after each group of 4 positions and after the last:
; the group's first position, then 4 bytes a position. Cancel is taken
; between positions, after the group read so far is sent. After the last
; position the arm steps back to track 0 and reads it again, for entry 140,
; sent as a CMDDTSCANR of position 140 alone. A read of track 0 that
; differs from the first is the arm slipping on the way.
;
; With no nibble from the drive at track 0 the scan ends with status 4 before
; it reads a position.
dtscan: lda #DTSCANID
        jsr dtbegin
        lda p_PKTBUF+2
        cmp #QPOS
        bcc dqlast
        lda #QPOS-1
dqlast: sta qlast
        lda p_PKTBUF+1
        cmp qlast
        bcc dqfirst
        lda qlast
dqfirst: sta qpos
        sta qgfirst
        lda #0
        sta qgcount
        jsr qrtab
        jsr p_motoron
        lda #0
        sta p_track
        jsr p_seek
        ldx p_diskx
        jsr qany
        bcc dqloop
        lda #0
        sta p_index
        lda #DTNODISK
        jmp dtend
dqloop: lda qpos
        jsr qgo
        jsr qread
        jsr qoff
        lda qpos
        jsr qstore
        inc dtarea+DTDONE
        bne dqcount
        inc dtarea+DTDONE+1
dqcount: inc qgcount
        lda qpos
        cmp qlast
        beq dqback
        lda qgcount
        cmp #QGROUP
        bne dqpoll
        jsr qsend
dqpoll: jsr dtpoll
        bcs dqcancel
        inc qpos
        jmp dqloop
dqback: jsr qsend
        lda #0
        jsr qgo
        jsr qread
        lda #QPOS
        sta qgfirst
        jsr qstore
        lda #1
        sta qgcount
        jsr qsend
        lda #DTOK
        jmp dtend
dqcancel: lda qgcount
        beq dqcdone
        jsr qsend
dqcdone: lda #DTCANCELED
        jmp dtend

; qgo: the arm to position A. The position's low bit is stored in qodd for
; qoff.
qgo:    sta qodd
        lsr a
        sta p_target
        jsr p_stepto
        lda qodd
        and #1
        sta qodd
        beq qgdone
        lda #p_PHASEON-p_PHASEOFF
        jsr qphases
        lda #QSETTLE
        jmp p_delayms
qgdone: rts

; qoff: for an odd position, both of its phases off. The arm is left between
; the half tracks, and the next step is from the half track before it.
qoff:   lda qodd
        beq qgdone
        lda #0

; qphases: the half track's phase and the next one's, each at PHASEOFF plus
; A: off for 0, on for PHASEON less PHASEOFF.
qphases: sta qphase
        ldx p_drive
        lda p_curhalf-1,x
        jsr qphase1
        ldx p_drive
        lda p_curhalf-1,x
        clc
        adc #1
qphase1: and #3
        asl a
        ora p_diskx
        ora qphase
        tax
        lda p_PHASEOFF,x
        rts

; qrtab: QRTAB, the 6-and-2 read table: each disk byte's six-bit value, from
; the program's write table, and $FF for a byte that isn't one.
qrtab:  ldx #0
        lda #$FF
qrtff:  sta QRTAB,x
        inx
        bne qrtff
        ldx #63
qrtset: lda p_wrtab,x
        tay
        txa
        sta QRTAB,y
        dex
        bpl qrtset
        rts

; qany: C clear with the first nibble in A, or C set when the drive at slot
; offset X doesn't return a nibble in about 0.1 seconds.
qany:   lda #0
        sta qwl
        lda #QANYHI
        sta qwh
qawait: lda p_Q6L,x
        bmi qagot
        dec qwl
        bne qawait
        dec qwh
        bne qawait
        sec
        rts
qagot:  clc
        rts

; qread's loop, alone at a page's start, so no branch in it crosses a page
; and adds a cycle to the counts below.
        .align 256

; qread: the position under the head read, with interrupts off, for
; QREADLIM * 256 nibbles outside its address fields, about a revolution. The
; valid 6-and-2 nibbles go to qunits, divided by 32; the prologues to qpro;
; the address fields with a good checksum to qgood; and QNOSYNC to qflags
; when qpro is 0. No nibble from the drive in about 0.1 seconds (qany) is
; a read with no counts.
;
; A nibble is in the latch about 8 cycles, and 4 more for each zero bit
; after it (Sather, table 9.5), and the next comes 32 cycles after it.
; From one read to the next is 30 cycles for a valid nibble and 28 for one
; that isn't, so the next is never missed and a sync byte isn't read twice.
qread:  lda #0
        sta qnl
        sta qnh
        sta qtl
        sta qpro
        sta qgood
        lda #QREADLIM
        sta qlim
        php
        sei
        ldx p_diskx
        jsr qany
        bcc qrc                 ; with the first nibble
        jmp qrend
qrw:    lda p_Q6L,x             ; 4
        bpl qrw                 ; 2
qrc:    tay                     ; 2
        lda QRTAB,y            ; 4, QRTAB is on a page's start
        bmi qrinv               ; 2 / 3
        inc qnl                 ; 5
        bne qrtot               ; 3
        inc qnh
qrtot:  inc qtl                 ; 5
        bne qrw                 ; 3
        dec qlim
        bne qrw
        beq qrend               ; always
qrinv:  cpy #$D5                ; 2
        bne qrtot               ; 3
qrd5:   lda p_Q6L,x
        bpl qrd5
        cmp #$AA
        bne qrc
qr96:   lda p_Q6L,x
        bpl qr96
        cmp #$96
        bne qrc
        inc qpro
        ldy #0
        jsr dtmark
qra1:   lda p_Q6L,x             ; volume, track, sector and checksum, 4 and 4
        bpl qra1
        sec
        rol a
        sta qtmp
        nop
        nop
        nop
qra2:   lda p_Q6L,x
        bpl qra2
        and qtmp
        sta qfield,y
        iny
        cpy #4
        bne qra1
        lda qfield
        eor qfield+1
        eor qfield+2
        eor qfield+3
        bne qrw
        inc qgood
        jmp qrw
qrend:  plp
        lda qnl
        ldy #QUNITSHIFT
qrshr:  lsr qnh
        ror a
        dey
        bne qrshr
        sta qunits
        lda #0
        ldy qpro
        bne qrflags
        lda #QNOSYNC
qrflags: sta qflags
        rts

; qaddr: qp at position A's 4 bytes in the results area.
qaddr:  ldy #0
        sty qp+1
        asl a
        rol qp+1
        asl a
        rol qp+1
        clc
        adc #<(dtarea+DTDATA)
        sta qp
        lda qp+1
        adc #>(dtarea+DTDATA)
        sta qp+1
        rts

; qstore: qread's counts stored for position A.
qstore: jsr qaddr
        ldy #0
        lda qunits
        sta (qp),y
        iny
        lda qpro
        sta (qp),y
        iny
        lda qgood
        sta (qp),y
        iny
        lda qflags
        sta (qp),y
        rts

; qsend: the qgcount positions from qgfirst sent as CMDDTSCANR, and the next
; group started after qpos.
qsend:  lda qpos
        jsr dtquart
        lda qgfirst
        sta dtpkt
        jsr qaddr
        lda qgcount
        asl a
        asl a
        tax
        ldy #0
qscopy: lda (qp),y
        sta dtpkt+1,y
        iny
        dex
        bne qscopy
        iny
        tya
        tax
        lda #CMDDTSCANR
        jsr dtsend
        lda #0
        sta qgcount
        ldx qpos
        inx
        stx qgfirst
        rts


qpos:    .byte 0                ; dtscan: the position being read
qlast:   .byte 0                ; and the last
qgfirst: .byte 0                ; qsend: the group's first position
qgcount: .byte 0                ; and its positions read
qodd:    .byte 0                ; qgo: 1 for an odd position, for qoff
qphase:  .byte 0                ; qphases: 0 off, or PHASEON less PHASEOFF
qunits:  .byte 0                ; qread: the valid nibbles divided by 32
qpro:    .byte 0                ; and the prologues
qgood:   .byte 0                ; and the address fields with a good checksum
qflags:  .byte 0                ; and the flags
qtmp:    .byte 0                ; an address field's odd bits
qfield:  .ds 4                  ; an address field's volume, track, sector and checksum
sstage:  .byte 0                ; ststep: the stage, 0 for whole tracks, 1 for quarter tracks
spos:    .byte 0                ; and the track or position being tested
slast:   .byte 0                ; and the last
stq:     .byte 0                ; and a position
stlim:   .byte 0                ; and the last track or position of the stage
scur:    .byte 0                ; stgo: the position the arm is at
starget: .byte 0                ; and the one it goes to
stbyte:  .byte 0                ; stbuild: the address fields' track byte
stsec:   .byte 0                ; and the sector
sgood:   .byte 0                ; stread: the address fields read with the stepper test's volume
smode:   .byte 0                ; and the track byte most of them have, $FF for none
smn:     .byte 0                ; and the fields with the track byte being counted
smcount: .byte 0                ; and with smode's
sreclen: .byte 0                ; stsend: the bytes of a record
stbase:  .word 0                ; stplace: the first record of the stage
sttrk:   .ds STMAXF             ; stread: each field's track byte
sres:    .ds STS1LEN            ; a position's reads, 2 bytes each
altrks:  .byte 0, 1, 2, 16, 17, 32, 33, 34 ; stalign: the test tracks
alix:    .byte 0                ; and the place of the track being read
altrk:   .byte 0                ; and the track
alctr:   .byte 0                ; and its position
aloff:   .byte 0                ; alat: the position read, 0 to 4 for -2 to +2
aldir:   .byte 0                ; and its direction's place in alres, 0 from below
allo:    .byte 0                ; alread: the fields of the track below
althis:  .byte 0                ; and of the track
alhi:    .byte 0                ; and of the track above
aloth:   .byte 0                ; and with another track byte
alpro:   .byte 0                ; and the prologues
alres:   .ds ALTRKLEN           ; a track's reads, 5 bytes each

; The results area, at a page's start, so each page packet is one page.
         .align 256
dtarea:  .ds DTRESLEN

modend:

; The buffers of DiagCommon.s's track reads and writes, after the module's
; bytes and not part of them, below the module area's end at $9000. The
; scan's read table is DiagCommon.s's, on a page's start.
DTSTRM = (modend + $FF) & $FF00
DTRTAB = DTSTRM + 27 * 256
DTTGT  = DTRTAB + 256
DTEND  = DTTGT + 342
QRTAB  = DTRTAB
QEND   = QRTAB + 256
