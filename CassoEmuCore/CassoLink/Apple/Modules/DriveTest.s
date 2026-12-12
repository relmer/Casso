; ---------------------------------------------------------------------------
; DriveTest: a module of the link program. Tests of a floppy drive for Casso
; Explorer's drive test page: speed, format and verify, and a quarter-track
; scan.
;
; The commands are CMDDTSPEED, CMDDTSPEEDR, CMDDTVERIFY, CMDDTTRACK,
; CMDDTSCAN, CMDDTSCANR, CMDDTRESULTS and CMDDTPAGE, and the keepalive byte
; CMDDTACK. They are assigned ahead of this source by LinkProgram, from
; CassoLinkCodec::kCommands.
;
; Each test writes what it finds to the results area, after the code, and
; sends it to the PC through dtsend alone. dtsend returns at once whether or
; not the PC is there, so a test goes on to its end when the link drops,
; and the PC asks for the results area again when it connects.
;
; The results area, DTRESLEN bytes, zeros when the module is loaded:
;
;    0      the test: 0 none yet, 1 speed, 2 format and verify, 3 the
;           quarter-track scan
;    1      its status: 0 running, 1 complete, 2 canceled,
;           3 write-protected, 4 no disk, 5 no drive
;    2      the controller's slot, 1 to 7
;    3      the drive, 1 or 2
;    4      the pass, from 1
;    5      the pattern: 0 track identity, 1 dense, 2 sparse, 3 random,
;           with bit 7 set for the neighbor-track check
;    6, 7   tracks or positions done, low byte first
;    8      the test's data
;
; Send results (CMDDTRESULTS), with no payload: the results area as
; DTRESPAGES page packets (CMDDTPAGE) as the program's sendpage builds them,
; the page's number as the sequence number, 256 bytes and their
; CRC-16/XMODEM, low byte first. Then a Status.
;
; Before a test, dtbegin checks the program's disk slot for a controller:
; a Disk II's signature, $20, $00, $03 and $3C at $Cn01, $Cn03, $Cn05 and
; $Cn07, which Apple's boot ROMs look for. The //c's port and a IIgs's disk
; port in slot 6 have the same signature and an IWM in place of the Disk II's
; logic. A slot without the signature ends the test with status 5.
; ---------------------------------------------------------------------------

; The results area's fields, by offset.
DTTEST     = 0
DTSTATUS   = 1
DTSLOT     = 2
DTDRIVE    = 3
DTPASS     = 4
DTPATTERN  = 5
DTDONE     = 6
DTDATA     = 8
DTRESPAGES = 5                  ; 8 bytes, then 35 tracks of 16 results and of 16 counts
DTRESLEN   = DTRESPAGES * 256

; A test's status.
DTRUN      = 0
DTOK       = 1
DTCANCELED = 2
DTPROT     = 3
DTNODISK   = 4
DTNODRIVE  = 5

; dtctl: the controller found.
CTLNONE    = 0
CTLDISK2   = 1
CTLIWM     = 2

DTPKTMAX   = 64                 ; the longest payload dtsend sends

; The speed test (dtspeed).
DTSPEEDID  = 1                  ; its test id
DSREVS     = 4                  ; revolutions timed in a reading
DSREVSHIFT = 2                  ; and their log 2
DSSYNCLIM  = 52                 ; dsfind's limit while it looks for the first field: 13,312 nibbles, 2 revolutions
DSCALLIM   = 16                 ; and in the revolution that finds the delay: 4,096
DSRUNLIM   = 4                  ; and in a timed revolution: 1,024
DSCALDLY   = 4687               ; the first delay, in 32-cycle units: 149,984 cycles, a revolution at 400 RPM
DSMARGIN   = 128                ; a delay ends this many 32-cycle units before the field: 4,096 cycles
DSFIXED    = 401               ; a revolution's cycles not in the delay's units or dsfind's nibbles (dsacc)
DSANYHI    = 32                 ; dsany's wait: 32 rounds of 256 polls, about 0.1 seconds
DSIDLEMAX  = 2                  ; readings sent with no keepalive before the test stops
DSDUMMY    = 4                  ; dssum's offset of the sums a sync pass adds to

        .org $5000
        .byte 'C', 'M', 6, 1    ; drive test, version 1
        .word PROGVER
        .word modend - $5000
        .word 0                 ; the CRC, which the PC fills in
        .byte 2
        .byte CMDDTRESULTS
        .word dtres
        .byte CMDDTSPEED
        .word dtspeed

; Zero page the program doesn't use.
dtptr    = $50                  ; and $51: a page of the results area, or a slot's page
dsn      = $52                  ; and $53: dsfind's nibbles read
dsff     = $54                  ; and $55: of them, those that are $FF
dsdl     = $56                  ; dsdelay's count, low byte
dsdh     = $57                  ; and high byte
dsleft   = $58                  ; dswindow: the revolutions left to time
dssel    = $59                  ; dsacc: the offset into dssum, 0 or DSDUMMY
dslim    = $5A                  ; dsfind: the nibbles it may read, in 256s
dstl     = $5B                  ; dsany: its wait, low byte
dsth     = $5C                  ; and high byte

; dtres: Send results.
dtres:  lda #0
        sta dtpage
        lda #<dtarea
        sta dtptr
        lda #>dtarea
        sta dtptr+1
drpage: ldy #0
drcopy: lda (dtptr),y
        sta p_PAGEBUF,y
        iny
        bne drcopy
        lda #CMDDTPAGE
        ldx dtpage
        jsr p_sendpage
        inc dtptr+1
        inc dtpage
        lda dtpage
        cmp #DTRESPAGES
        bne drpage
        sta p_index
        lda #p_OPIDLE
        sta p_op
        lda #p_ERRNONE
        sta p_err
        jsr p_sendstatus
        jmp p_main

; dtbegin: a test's start. The test's id is in A and the drive in the
; request's first byte. The results area is cleared and its header set,
; and the program's disk slot checked for a controller (dtcheck); a slot
; without one ends the test with status 5, through dtend, as does a drive
; other than 1 or 2. The processor status is saved for dtend, whose Status
; doesn't report the program's operation, drive, or write protection.
dtbegin: pha
        php
        pla
        sta dtpsave
        lda #p_OPIDLE
        sta p_op
        lda #0
        sta p_index
        sta p_wpbit
        sta p_saw13
        sta p_saw16
        lda #<dtarea
        sta dtptr
        lda #>dtarea
        sta dtptr+1
        ldx #DTRESPAGES
        ldy #0
        lda #0
dbclr:  sta (dtptr),y
        iny
        bne dbclr
        inc dtptr+1
        dex
        bne dbclr
        pla
        sta dtarea+DTTEST
        lda p_PKTBUF
        and #$7F
        sta dtarea+DTDRIVE
        lda #1
        sta dtarea+DTPASS
        lda p_diskx
        lsr a
        lsr a
        lsr a
        lsr a
        sta dtarea+DTSLOT
        lda dtarea+DTDRIVE
        sta p_drive
        cmp #1
        beq dbdrive
        cmp #2
        bne dbnone
dbdrive: jsr dtcheck
        bcc dbdone
dbnone: lda #DTNODRIVE
        jmp dtend
dbdone: rts

; dtcheck: dtctl set for the program's disk slot, with C set when the slot
; has no controller. An IWM is the //c's, by $06 at $FBB3 and $00 at $FBC0,
; or a IIgs's, by the program's check of its ID call; each in slot 6.
dtcheck: lda #CTLNONE
        sta dtctl
        lda #0
        sta dtptr
        lda dtarea+DTSLOT
        ora #$C0
        sta dtptr+1
        ldx #0
        ldy #1
dcsig:  lda (dtptr),y
        cmp dtsig,x
        bne dcnone
        iny
        iny
        inx
        cpx #4
        bne dcsig
        lda $CFFF               ; the slot's $C800 ROM off again
        lda #CTLDISK2
        sta dtctl
        lda dtarea+DTSLOT
        cmp #6
        bne dcfound
        lda p_readyrom+4        ; 1 on a IIgs
        bne dciwm
        lda p_readyrom
        cmp #$06
        bne dcfound
        lda p_readyrom+1
        bne dcfound
dciwm:  lda #CTLIWM
        sta dtctl
dcfound: clc
        rts
dcnone: lda $CFFF
        sec
        rts

; dtend: a test's end, with its status in A. The motor is turned off, the
; processor status dtbegin saved put back, the last packet's send finished
; (dtsettle), and the Status sent, with the error for the status from dterrs
; and the count the test left in the program's index. The stack is emptied,
; as the program's cancel empties it, since a test can end from inside a
; routine.
dtend:  sta dtarea+DTSTATUS
        ldx #$FF
        txs
        tax
        lda dterrs,x
        sta p_err
        jsr p_motoroff
        lda dtpsave
        pha
        plp
        jsr dtsettle
        jsr p_sendstatus
        jmp p_main

; The Status's error for each test status: none while running, complete or
; canceled; write-protected; no address field; and no drive.
dterrs: .byte p_ERRNONE, p_ERRNONE, p_ERRNONE, p_ERRPROTECT, p_ERRNOTFND, p_ERRDRIVE

; ---------------------------------------------------------------------------
; The speed test
; ---------------------------------------------------------------------------

; Speed (CMDDTSPEED), with the drive: the drive's revolutions timed in CPU
; cycles. The arm goes to track 0, and each reading times DSREVS revolutions
; from one pass of sector 0's address field to the next (dswindow). A
; reading is sent as Speed reading (CMDDTSPEEDR): the revolutions, then
; their total cycles, 3 bytes, low byte first. That is about once a second.
;
; The PC acknowledges each reading with the keepalive byte, CMDDTACK, sent
; outside any packet. The link is read between readings (dtpoll): the
; keepalive is taken, and any other byte is the first of a Cancel, since the
; 6551 has room for one byte while the drive is read. The test stops when
; DSIDLEMAX readings go with no keepalive, about 2 seconds with nothing from
; the PC; a Cancel whose bytes came after a keepalive is lost the same way,
; and ends the test then.
;
; With no address field within 2 revolutions the test ends with status 4.
; The Status's count is 0 when no nibble at all came from the drive, as with
; no disk in it, and 1 when nibbles came but no address field, as from an
; unformatted disk.
;
; The test reads the drive with the module's code. The program's sector and
; track routines use buffers in the module area, so they would overwrite
; the module; motoron, seek and motoroff use none.
dtspeed: lda #DTSPEEDID
        jsr dtbegin
        lda #0
        sta p_track
        sta dsidle
        sta dsdn
        sta dsdn+1
        jsr p_motoron
        jsr p_seek
dsloop: jsr dswindow
        bcs dsnone
        lda dsgot
        beq dspoll
        jsr dssend
dspoll: jsr dtpoll
        bcc dsquiet
        cmp #CMDDTACK
        bne dscancel
        lda #0
        sta dsidle
        jmp dsloop
dsquiet: lda dsidle
        cmp #DSIDLEMAX
        bcc dsloop
dscancel: lda #DTCANCELED
        jmp dtend
dsnone: lda dsn
        ora dsn+1
        beq dsempty
        lda #1
dsempty: sta p_index
        lda #DTNODISK
        jmp dtend

; dssend: the reading in dstotal sent, and counted in the results area and
; in dsidle.
dssend: lda #DSREVS
        sta dtpkt
        lda dstotal
        sta dtpkt+1
        lda dstotal+1
        sta dtpkt+2
        lda dstotal+2
        sta dtpkt+3
        lda #CMDDTSPEEDR
        ldx #4
        jsr dtsend
        inc dtarea+DTDONE
        bne dssdone
        inc dtarea+DTDONE+1
dssdone: inc dsidle
        rts

; dswindow: one reading, with interrupts off. dsfind finds sector 0's
; address field, with up to 2 revolutions to find it; C is set when it
; doesn't. Then the revolutions after it are timed. With no delay known
; (dsdn 0), one revolution is timed with the delay DSCALDLY, and its time
; sets the delay, with no reading. Otherwise DSREVS are timed with the
; delay dsdn, their total goes to dstotal for a reading, with dsgot set, and
; the delay is set again from their mean. A timed revolution that doesn't
; find the field within its limit clears the delay, so the next window
; finds it again.
;
; Each timed revolution is the same code: dsacc, the delay (dsdelay), and
; dsfind, which returns with C clear just after the field passes. The first
; pass through dsacc, after the field is found, adds its counts to dssum's
; second set, which no reading uses, so every timed revolution starts the
; same number of cycles after the field passes.
dswindow: php
        sei
        lda #0
        sta dsgot
        ldx #DSDUMMY*2-1
dwclr:  sta dssum,x
        dex
        bpl dwclr
        lda #DSDUMMY
        sta dssel
        lda dsdn
        ora dsdn+1
        bne dwrun
        lda #<DSCALDLY
        sta dsdn
        lda #>DSCALDLY
        sta dsdn+1
        lda #DSCALLIM
        sta dsrunlim
        lda #2                  ; the field's pass, then one timed revolution
        sta dsleft
        lda #0
        sta dskshift
        beq dwsync              ; always
dwrun:  lda #DSRUNLIM
        sta dsrunlim
        lda #DSREVS+1
        sta dsleft
        lda #DSREVSHIFT
        sta dskshift
dwsync: lda #DSSYNCLIM
        sta dslim
        jsr dsfind
        bcs dwnone
        jmp dsacc

; dsacc: a revolution's counts added to dssum, at dssel, then the delay and
; the next search. Every instruction from the read of the field's last nibble
; in dsfind to the first poll of the next search is the same each time, 136
; cycles, and the delay adds 32 a unit and 25 (dsdelay):
;
;   dsfind, from the read through rts      18
;   bcs not taken, jmp dsacc                 5
;   dsacc, through jsr dsfind               80
;   dsfind, from its entry to its first poll 33
;
; With the 8 field nibbles after its D5 and less half a nibble for the
; first nibble a search reads, which is under way when the search starts,
; a revolution is 32 cycles a delay unit, 32 a nibble dsfind counts, and 8
; more for each $FF of the run before the field's D5, a sync byte's two
; more bits, plus DSFIXED,
; 136 + 25 + 8 * 32 - 16 = 401.
dsacc:  ldy dssel               ; 3
        clc                     ; 2
        lda dssum,y             ; 4, dssum is on a page's start: no crossing
        adc dsn                 ; 3
        sta dssum,y             ; 5
        lda dssum+1,y           ; 4
        adc dsn+1               ; 3
        sta dssum+1,y           ; 5
        clc                     ; 2
        lda dssum+2,y           ; 4
        adc dsff                ; 3
        sta dssum+2,y           ; 5
        lda dssum+3,y           ; 4
        adc dsff+1              ; 3
        sta dssum+3,y           ; 5
        lda #0                  ; 2
        sta dssel               ; 3
        lda dsrunlim            ; 4
        sta dslim               ; 3
        dec dsleft              ; 5
        beq dwdone              ; 2, not taken
        jsr dsdelay             ; 32 a unit and 25, its JSR and RTS included
        jsr dsfind              ; 6: 80 from dsacc to here
        bcs dwmiss              ; 2, not taken
        jmp dsacc               ; 3

dwmiss: lda #0                  ; the field wasn't within the limit
        sta dsdn
        sta dsdn+1
        clc
        bcc dwend               ; always
dwnone: sec
dwend:  pla                     ; the processor status, with C as it is
        and #$FE
        adc #0
        pha
        plp
        rts

; The revolutions timed: their total cycles into dstotal, from the delay
; dsdn, DSFIXED and the counts in dssum (dstimed); and the next delay from
; their mean (dsnext). A reading only when DSREVS were timed.
dwdone: jsr dstimed
        jsr dsnext
        lda dskshift
        beq dwcal
        lda #1
        sta dsgot
dwcal:  clc
        bcc dwend               ; always

; dstimed: dstotal = the revolutions times (32 dsdn + DSFIXED), plus 32 for
; each nibble counted and 8 more for each sync byte.
dstimed: lda #0
        sta dstotal+2
        lda dsdn
        sta dsbase
        lda dsdn+1
        sta dsbase+1
        lda #0
        sta dsbase+2
        ldx #5                  ; 32 a unit
dtx32:  asl dsbase
        rol dsbase+1
        rol dsbase+2
        dex
        bne dtx32
        clc
        lda dsbase
        adc #<DSFIXED
        sta dsbase
        lda dsbase+1
        adc #>DSFIXED
        sta dsbase+1
        lda dsbase+2
        adc #0
        sta dsbase+2
        lda #0
        sta dstotal
        sta dstotal+1
        ldx dskshift            ; the revolutions: 1, or DSREVS
        lda dsrevtab,x
        tax
dtrev:  clc
        lda dstotal
        adc dsbase
        sta dstotal
        lda dstotal+1
        adc dsbase+1
        sta dstotal+1
        lda dstotal+2
        adc dsbase+2
        sta dstotal+2
        dex
        bne dtrev
        lda dssum               ; 32 a nibble
        sta dsbase
        lda dssum+1
        sta dsbase+1
        lda #0
        sta dsbase+2
        ldx #5
        jsr dsaddshl
        lda dssum+2             ; and 8 more a sync byte
        sta dsbase
        lda dssum+3
        sta dsbase+1
        lda #0
        sta dsbase+2
        ldx #3
        ; falls into dsaddshl

; dsaddshl: dsbase shifted left X times and added to dstotal.
dsaddshl: asl dsbase
        rol dsbase+1
        rol dsbase+2
        dex
        bne dsaddshl
        clc
        lda dstotal
        adc dsbase
        sta dstotal
        lda dstotal+1
        adc dsbase+1
        sta dstotal+1
        lda dstotal+2
        adc dsbase+2
        sta dstotal+2
        rts

dsrevtab: .byte 1, 0, DSREVS    ; by dskshift: 0 for one revolution, DSREVSHIFT for DSREVS

; dsnext: the next delay, the mean revolution in 32-cycle units less
; DSMARGIN, so the next search starts about 4,096 cycles before the field
; and finds it with up to that much change in the drive's speed. At least 1.
dsnext: lda dstotal
        sta dsbase
        lda dstotal+1
        sta dsbase+1
        lda dstotal+2
        sta dsbase+2
        lda dskshift            ; the mean, then in 32-cycle units
        clc
        adc #5
        tax
dsnshr: lsr dsbase+2
        ror dsbase+1
        ror dsbase
        dex
        bne dsnshr
        sec
        lda dsbase
        sbc #<DSMARGIN
        sta dsdn
        lda dsbase+1
        sbc #>DSMARGIN
        sta dsdn+1
        bcc dsnone1             ; shorter than the margin
        ora dsdn
        bne dsndone
dsnone1: lda #0
        sta dsdn+1
        lda #1
        sta dsdn
dsndone: rts

; dtpoll: C set with the byte in A when the PC sent one, read as the
; program's pollcancel reads it; C clear when none is waiting.
dtpoll:
        ifdef p_NETWORK
        lda p_rxn
        ora p_rxn+1
        bne dpany
        lda #0                  ; the card checked once
        jsr p_SHIMRECV
        bcs dpnone
        jsr p_gbload
        lda p_rxn
        ora p_rxn+1
        beq dpnone
dpany:  jsr p_getbtq
        bcs dpnone
        sec
        rts
        else
        ifdef p_CASSETTE
        clc
        rts
        else
        ifdef p_W5100
        lda p_rxn
        ora p_rxn+1
        bne dpany
        ldy #p_SKRXRSR
        jsr p_wzsock
        lda p_WZDATA,x
        ora p_WZDATA,x
        beq dpnone
dpany:  jsr p_getbtq
        bcs dpnone
        sec
        rts
        else
        bit p_SHIMPAS
        bpl dpacia
        lda #1                  ; input ready
        jsr p_SHIMPSTAT
        bcc dpnone
        jsr p_SHIMPREAD
        sec
        rts
dpacia: ldx p_slotx
        lda p_ACIASTAT,x
        and #p_RDRF
        beq dpnone
        lda p_ACIADATA,x
        sec
        rts
        endif
        endif
        endif
dpnone: clc
        rts

; The timed code, alone on a page, so no branch in it crosses a page and
; adds a cycle.
        .align 256

; dsdelay: dsdn units of 32 cycles, with interrupts off. With its JSR and
; RTS, 32 dsdn + 25 cycles: the JSR's 6, 14 to load the count, 32 a unit
; less 1 for the last BNE, not taken, and the RTS's 6. dsdn is at least 1.
dsdelay: lda dsdn               ; 4
        sta dsdl                ; 3
        lda dsdn+1              ; 4
        sta dsdh                ; 3
ddloop: lda dsdl                ; 3
        sec                     ; 2
        sbc #1                  ; 2
        sta dsdl                ; 3
        lda dsdh                ; 3
        sbc #0                  ; 2
        sta dsdh                ; 3
        ora dsdl                ; 3
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        bne ddloop              ; 3, 2 for the last: 32 a unit
        rts                     ; 6

; dsfind: nibbles read until sector 0's address field passes, D5 AA 96, four
; nibbles of volume and track, and the sector's two, AA AA, returning with C
; clear right after the read of its last nibble. dsn counts every nibble read
; before the field's D5, the D5, and those of a field that wasn't sector 0's;
; dsff the run of $FF just before the D5. C is set when dsany doesn't read a
; nibble, with dsn 0, and when dslim * 256 nibbles pass with no such field.
;
; A nibble is in the latch about 8 cycles, and 4 more for each zero bit after
; it (Sather, Understanding the Apple IIe, table 9.5), and the next comes 32
; cycles after it, so the latch is polled every 7 cycles, and a nibble's
; handling reads the latch again 10 to 30 cycles after the read that found
; it: never the same nibble twice and never past the next. A loop that also
; counted its polls couldn't poll that often, so the time from a search's
; first poll to the field is counted in nibbles, 32 cycles each and 40 for
; a sync byte (dsacc). Only the run of $FF just before the field is taken
; as sync bytes. A $FF elsewhere is often a data nibble or a gap byte
; written with no zero bits after it, 32 cycles.
;
; From its entry to its first poll, in dsany: 33 cycles.
dsfind: ldy #0                  ; 2, and Y is 0 through the search
        sty dsn                 ; 3
        sty dsn+1               ; 3
        sty dsff                ; 3
        sty dsff+1              ; 3
        ldx p_diskx             ; 3
        jsr dsany               ; 6, and 10 in dsany to its first poll
        bcc dfgot
        rts
dfnext: lda p_Q6L,x             ; 4
        bpl dfnext              ; 2 once a nibble is in the latch
dfgot:  inc dsn                 ; 5
        beq dfwrap              ; 2
dfcls:  cmp #$D5                ; 2
        beq dff1                ; 2
        cmp #$FF                ; 2
        beq dfsync              ; 2
        sty dsff                ; 3, only the run of $FF just before
        sty dsff+1              ; 3  the field counts
        bne dfnext              ; 3, always: 30 cycles from read to read
dfsync: inc dsff                ; 5: 30 cycles from read to read
        bne dfnext
        inc dsff+1
        jmp dfnext
dfwrap: inc dsn+1               ; every 256 nibbles, the limit
        dec dslim
        bne dfcls
        sec
        rts

dff1:   lda p_Q6L,x             ; AA
        bpl dff1
        cmp #$AA
        bne dfm1
dff2:   lda p_Q6L,x             ; 96
        bpl dff2
        cmp #$96
        bne dfm2
dff3:   lda p_Q6L,x             ; the volume and the track, any values,
        bpl dff3                ; each read 8 cycles after the last
        nop
        nop
        nop
dff4:   lda p_Q6L,x
        bpl dff4
        nop
        nop
        nop
dff5:   lda p_Q6L,x
        bpl dff5
        nop
        nop
        nop
dff6:   lda p_Q6L,x
        bpl dff6
        nop
        nop
        nop
dff7:   lda p_Q6L,x             ; sector 0: AA AA
        bpl dff7
        cmp #$AA
        bne dfm7
dff8:   lda p_Q6L,x             ; 4, the read of the field's last nibble
        bpl dff8                ; 2
        cmp #$AA                ; 2
        bne dfm8                ; 2
        clc                     ; 2
        rts                     ; 6: 18 from the read

dfm1:   lda #1                  ; a field that isn't sector 0's: its nibbles
        bne dfadd               ; after the D5 counted, then the search goes on
dfm2:   lda #2
        bne dfadd
dfm7:   lda #7
        bne dfadd
dfm8:   lda #8
dfadd:  clc
        adc dsn
        sta dsn
        bcc dfadded
        inc dsn+1
dfadded: jmp dfnext

; dsany: C clear with the first nibble in A, or C set when the drive
; doesn't return a nibble in about 0.1 seconds. 10 cycles from its entry to its first
; poll.
dsany:  lda #0                  ; 2
        sta dstl                ; 3
        lda #DSANYHI            ; 2
        sta dsth                ; 3
dawait: lda p_Q6L,x
        bmi dagot
        dec dstl
        bne dawait
        dec dsth
        bne dawait
        sec
        rts
dagot:  clc
        rts

; dtsend: a packet of the command in A with the X bytes at dtpkt, sent at
; once. It is the only routine of a test that sends to the PC, and it never
; waits for the PC: on a serial link, the program's putb drops a byte the
; 6551 doesn't take in time; on a W5100, the packet is dropped while the
; socket isn't connected or the chip is still sending the last one (dtwzok),
; and the send is started without waiting for it to finish (dtwzsend).
dtsend: sta dtcmd
        stx dtlen
        ifdef p_W5100
        jsr dtwzok
        bcs dsdone
        endif
        lda #$C1
        jsr p_putb
        lda dtlen
        jsr p_putb
        lda #0
        jsr p_putb
        lda dtcmd
        jsr p_putb
        lda #$C1
        eor dtlen
        eor dtcmd
        jsr p_putb
        lda #0
        sta p_peor
        ldx #0
dsbyte: cpx dtlen
        beq dstail
        lda dtpkt,x
        jsr p_putpe
        inx
        bne dsbyte
dstail: lda p_peor
        jsr p_putb
        ifdef p_W5100
        jmp dtwzsend
        else
        ifdef p_BUFFERED
        jmp p_flush
        endif
        endif
dsdone: rts

        ifdef p_W5100
; dtwzok: C clear when socket 0 is connected and the chip finished the last
; send dtwzsend started, whose SEND_OK is then cleared as the program's
; flush clears it.
dtwzok: jsr p_wzstat
        cmp #p_STESTAB
        bne dwno
        lda dtbusy
        beq dwyes
        ldy #p_SKIR
        jsr p_wzsock
        lda p_WZDATA,x
        and #p_IRSENDOK
        beq dwno
        ldy #p_SKIR
        jsr p_wzsock
        lda #p_IRSENDOK
        jsr p_wzput
        lda #0
        sta dtbusy
dwyes:  clc
        rts
dwno:   sec
        rts

; dtwzsend: the bytes put, sent, as the program's flush sends them, but
; without the wait for SEND_OK.
dtwzsend: ldy #p_SKTXWR
        jsr p_wzsock
        lda p_txwr+1
        jsr p_wzput
        lda p_txwr
        jsr p_wzput
        lda #p_CMSEND
        jsr p_wzcmd
        lda #0
        sta p_txn
        lda #1
        sta dtbusy
        rts
        endif

; dtsettle: on a W5100, the wait until the chip finishes the last send
; dtwzsend started, or the socket is no longer connected, before the
; program sends again; the chip takes no SEND while one is under way. With
; the PC gone and no reset from it, the wait lasts until the chip's
; retransmissions run out and it closes the socket.
dtsettle:
        ifdef p_W5100
        lda dtbusy
        beq dssettled
dsswait: jsr dtwzok
        bcc dssettled
        jsr p_wzstat
        cmp #p_STESTAB
        beq dsswait
        lda #0
        sta dtbusy
dssettled:
        endif
        rts

dtsig:   .byte $20, $00, $03, $3C ; a Disk II controller's $Cn01, $Cn03, $Cn05 and $Cn07
dtctl:   .byte CTLNONE          ; dtcheck: the controller in the slot
dtpage:  .byte 0                ; dtres: the page being sent
dtcmd:   .byte 0                ; dtsend: the command
dtlen:   .byte 0                ; and the payload's length
dtbusy:  .byte 0                ; 1 while the W5100 sends dtsend's last packet
dtpkt:   .ds DTPKTMAX           ; dtsend's payload
dtpsave: .byte 0                ; dtbegin: the processor status, for dtend
dsdn:    .word 0                ; dswindow: the delay, in 32-cycle units, 0 for none yet
dsrunlim: .byte 0               ; dslim for each timed revolution
dskshift: .byte 0               ; 0 for the revolution that finds the delay, DSREVSHIFT for a reading
dsgot:   .byte 0                ; 1 when dstotal has a reading
dsidle:  .byte 0                ; readings sent since the PC's last keepalive
dstotal: .ds 3                  ; a reading's cycles
dsbase:  .ds 3                  ; dstimed and dsnext: a value being shifted

; The results area, at a page's start, so each page packet is one page.
         .align 256
dtarea:  .ds DTRESLEN

; dsacc's sums, on the page after the results area, so an indexed read
; doesn't cross a page: the nibbles and the $FFs, low byte first, for the
; reading, then the same at DSDUMMY for the pass that finds the field.
dssum:   .ds DSDUMMY*2

modend:
