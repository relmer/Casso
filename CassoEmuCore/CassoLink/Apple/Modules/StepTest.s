; ---------------------------------------------------------------------------
; StepTest: a module of the link program. Tests of a floppy drive's arm for
; Casso Explorer's drive test window: the stepper test, the alignment reads,
; and the quarter-track scan's position read.
;
; The commands are CMDDTSCAN, CMDDTSCANR, CMDSTSTEP, CMDSTSTEPR, CMDSTALIGN,
; CMDSTALIGNR, CMDDTRESULTS and CMDDTPAGE. They are assigned ahead of this
; source by LinkProgram, from CassoLinkCodec::kCommands. CMDSTSTEP and
; CMDSTALIGN are not run yet: each ends with status 6 (dtnotsup).
;
; The results area, its header, Send results and the controller check are
; in DiagCommon.s.
; ---------------------------------------------------------------------------

; The results area: 8 bytes, then the test's data. Five pages, as
; DriveTest.s's, so Send results is the same for every diagnostics module.
DTRESPAGES = 5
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

        .org $5000
        .byte 'C', 'M', 7, 1    ; step test, version 1
        .word PROGVER
        .word modend - $5000
        .word 0                 ; the CRC, which the PC fills in
        .byte 4
        .byte CMDDTRESULTS
        .word dtres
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

        .include "DiagCommon.s"

; ---------------------------------------------------------------------------
; The stepper test and the alignment reads
; ---------------------------------------------------------------------------

; Stepper test (CMDSTSTEP): drive, stage, first position and last position.
; Not run yet: the test ends with status 6.
ststep: lda #STSTEPID
        jmp dtnotsup

; Alignment reads (CMDSTALIGN): the drive. Not run yet: the test ends with
; status 6.
stalign: lda #STALIGNID
        jmp dtnotsup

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
qra1:   lda p_Q6L,x             ; volume, track, sector and checksum, 4 and 4
        bpl qra1
        sec
        rol a
        sta qtmp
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
qsend:  lda qgfirst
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

; The results area, at a page's start, so each page packet is one page.
         .align 256
dtarea:  .ds DTRESLEN

modend:

; The read table, after the module's bytes and not part of them, on a
; page's start, below the module area's end at $9000.
QRTAB = (modend + $FF) & $FF00
QEND  = QRTAB + 256
