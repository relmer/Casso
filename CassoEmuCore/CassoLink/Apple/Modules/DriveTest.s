; ---------------------------------------------------------------------------
; DriveTest: a module of the link program. Tests of a floppy drive for Casso
; Explorer's drive test window: the disk check, speed, and format and
; verify. The position read of the quarter-track scan is in StepTest.s.
;
; The commands are CMDDTCHECK, CMDDTCHECKR, CMDDTGO, CMDDTSPEED,
; CMDDTSPEEDR, CMDDTVERIFY, CMDDTTRACK, CMDDTRESULTS and CMDDTPAGE, and the
; keepalive byte CMDDTACK. They are assigned ahead of this source by
; LinkProgram, from CassoLinkCodec::kCommands. CMDDTGO is not in the command
; table: it is taken only in the disk check's wait (dtawait).
;
; Format and verify writes only after a disk check and its go-ahead (dtguard,
; in DiagCommon.s), unless its request is read only.
;
; The results area, its header, Send results, the controller check and the
; disk check are in DiagCommon.s.
; ---------------------------------------------------------------------------

; The results area: 8 bytes, then 35 tracks of 16 results and of 16 counts,
; in eight pages, as every diagnostics module's.
DTRESPAGES = 8
DTRESLEN   = DTRESPAGES * 256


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
DSIDLEMAX  = 2                  ; readings sent with no keepalive before the test stops
DSDUMMY    = 4                  ; dssum's offset of the sums a sync pass adds to

        .org $5000
        .byte 'C', 'M', 6, 1    ; drive test, version 1
        .word PROGVER
        .word modend - $5000
        .word 0                 ; the CRC, which the PC fills in
        .byte 4
        .byte CMDDTRESULTS
        .word dtres
        .byte CMDDTSPEED
        .word dtspeed
        .byte CMDDTVERIFY
        .word dtverify
        .byte CMDDTCHECK
        .word ckrun

; Zero page the program doesn't use, after DiagCommon.s's dtptr.
dsn      = $52                  ; and $53: dsfind's nibbles read
dsff     = $54                  ; and $55: of them, those that are $FF
dsdl     = $56                  ; dsdelay's count, low byte
dsdh     = $57                  ; and high byte
dsleft   = $58                  ; dswindow: the revolutions left to time
dssel    = $59                  ; dsacc: the offset into dssum, 0 or DSDUMMY
dslim    = $5A                  ; dsfind: the nibbles it may read, in 256s
vq       = $5F                  ; and $60: a second pointer, to the failure counts

; Format and verify (dtverify).
DTVERIFYID = 2                  ; its test id
VVOL       = 254                ; the volume written in each address field
VGAP1      = 608                ; self-sync bytes before sector 0: 768 - 16 * VGAP3
VGAP2      = 5                  ; and between an address field and its data field
VGAP3      = 10                 ; and after each data field
VNBR       = $80                ; the pattern byte's bit for the neighbor-track check
VRO        = $40                ; and for read only: no write, and no comparison of the data

        .include "DiagCommon.s"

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

; ---------------------------------------------------------------------------
; Format and verify
; ---------------------------------------------------------------------------

; Verify (CMDDTVERIFY), with the drive, the first and last track, the pass,
; and the pattern: each track from the first to the last is formatted with
; 16 DOS 3.3 sectors of the pattern (vwrite), read back (vread), and each
; sector's result stored (vclass, vstore): 0 pass, 1 no address field, 2 a
; bad address checksum, 3 a bad data checksum or no data field, 4 data that
; differs from the pattern, 5 neighbor damage. Each failure adds 1 to the
; sector's count, up to 255. For a request whose pass is 2 or more, after a
; verify, the counts in the results area are copied across dtbegin and added
; to.
; CMDDTTRACK goes out after each track: the track, then its 16 results.
; Cancel is taken between tracks.
;
; Write protection is checked after the motor starts and before any write;
; a protected disk ends the test with status 3 and ERRPROTECT.
;
; The pattern byte's bit 7 turns on the neighbor-track check: after track N
; is read, N + 1 is written, and N is read again. A sector that passed the
; first read and fails the second is result 5. Its bit 6 is read only: no
; write protection check, no write, and no comparison with the pattern, so
; the sectors on the disk are classified as missing, bad address checksum,
; bad data checksum, or pass.
;
; The pattern is the 342 six-bit values on the disk, before translation to
; disk bytes (vgen), not the sector's data bytes. A data field's nibble i is
; the translation of value i, and its checksum nibble the translation of
; the XOR of all 342. Decoding takes the running XOR of the values, which is
; the data values, so the sector decodes like any other; the 256 data
; bytes are the running XOR of the values, packed as Apple's RWTS packs them
; (Apple, DOS 3.3 manual; Sather, Understanding the Apple IIe, chapter 9).
;
; A request that isn't read only runs only when a disk check and its
; go-ahead armed it (dtguard); any other ends with status 7 before the motor
; starts, and nothing is written. A read-only request writes nothing, so it
; runs without a check.
dtverify: lda p_PKTBUF+4
        and #VRO
        bne dvarmed             ; read only
        jsr dtguard
        bcc dvarmed
        lda #DTVERIFYID
        jsr dtbegin
        lda #DTNOCHECK
        jmp dtend
dvarmed: lda #0
        sta vkeep
        lda dtarea+DTTEST
        cmp #DTVERIFYID
        bne dvbegin
        lda p_PKTBUF+3
        cmp #2
        bcc dvbegin
        inc vkeep               ; a later pass: the counts are copied out
        jsr vcntp
        lda #<DTSTRM
        sta vq
        lda #>DTSTRM
        sta vq+1
        jsr vcopy
dvbegin: lda #DTVERIFYID
        jsr dtbegin
        lda vkeep
        beq dvfresh
        jsr vcntp               ; and back
        lda vp
        sta vq
        lda vp+1
        sta vq+1
        lda #<DTSTRM
        sta vp
        lda #>DTSTRM
        sta vp+1
        jsr vcopy
dvfresh: lda #<(dtarea+DTDATA)  ; every result $FF, not tested
        sta vp
        lda #>(dtarea+DTDATA)
        sta vp+1
        ldx #2
        ldy #0
        lda #$FF
dvff1:  sta (vp),y
        iny
        bne dvff1
        inc vp+1
        dex
        bne dvff1
dvff2:  sta (vp),y
        iny
        cpy #VTRACKS*16-512
        bne dvff2
        lda p_PKTBUF+3
        bne dvpass
        lda #1
dvpass: sta dtarea+DTPASS
        lda p_PKTBUF+4
        sta dtarea+DTPATTERN
        and #3
        sta vpat
        lda p_PKTBUF+4
        and #VRO
        sta vro
        lda p_PKTBUF+4
        and #VNBR
        sta vnbr
        lda p_PKTBUF+1
        sta vtrack
        lda p_PKTBUF+2
        cmp #VTRACKS
        bcc dvlast
        lda #VTRACKS-1
dvlast: sta vlast
        jsr vrtab
        jsr vsinit
        jsr p_motoron
        lda vro
        bne dvloop
        jsr p_wpsense
        bcc dvloop
        lda #DTPROT
        jmp dtend
dvloop: lda vlast
        cmp vtrack
        bcc dvdone
        lda vro
        beq dvwrite
        lda vtrack
        jsr vseek
        jmp dvread
dvwrite: lda vtrack
        jsr vwrite
dvread: lda vtrack
        jsr vread
        jsr vclass
        lda vnbr
        beq dvstore
        lda vro
        bne dvstore
        lda vtrack
        cmp vlast
        bcs dvstore
        ldx #15
dvsave: lda vres,x
        sta vfirst,x
        dex
        bpl dvsave
        lda vtrack
        clc
        adc #1
        jsr vwrite
        lda vtrack
        jsr vseek
        lda vtrack
        jsr vread
        jsr vclass
        ldx #15
dvmerge: lda vfirst,x
        bne dvfirst             ; the first read's failure is the result
        lda vres,x
        beq dvmnext
        lda #5                  ; failed only after the neighbor's write
dvfirst: sta vres,x
dvmnext: dex
        bpl dvmerge
dvstore: jsr vstore
        jsr dtpoll
        bcs dvcancel
        inc vtrack
        jmp dvloop
dvdone: lda #DTOK
        jmp dtend
dvcancel: lda #DTCANCELED
        jmp dtend

; ckgo: the disk check's go-ahead, with its command in A: format and
; verify runs, and any other command ends the check with status 2.
ckgo:   cmp #CMDDTVERIFY
        bne ckgono
        jmp dtverify
ckgono: lda #DTCANCELED
        jmp dtend

; vcntp: vp at the failure counts.
vcntp:  lda #<(dtarea+DTDATA+VTRACKS*16)
        sta vp
        lda #>(dtarea+DTDATA+VTRACKS*16)
        sta vp+1
        rts

; vcopy: the 560 counts copied from vp to vq.
vcopy:  ldx #2
        ldy #0
vcpage: lda (vp),y
        sta (vq),y
        iny
        bne vcpage
        inc vp+1
        inc vq+1
        dex
        bne vcpage
vctail: lda (vp),y
        sta (vq),y
        iny
        cpy #VTRACKS*16-512
        bne vctail
        rts

; vwrite: track A formatted with the pattern: the arm moved there, the
; track's stream built (vbuild) and written (vplay).
vwrite: sta vwtrk
        jsr vseek
        jsr vbuild
        jmp vplay

; vbuild: DTSTRM, the stream vplay writes, as the program's buildformat
; builds one: VGAP1 self-sync bytes, then for each sector 0 to 15 its address
; field, VGAP2 self-sync bytes, its data field, and VGAP3 self-sync bytes,
; then the end mark. 0 in the stream is a self-sync byte. A sector with its
; gaps is 378 bytes, so the stream is 26 pages. Its sectors take about
; 195,500 cycles to write, under a revolution up to about 313 RPM, and the
; rest of the stream wraps into the first gap.
vbuild: lda #<DTSTRM
        sta vp
        lda #>DTSTRM
        sta vp+1
        lda #0
        tax
        jsr vputn               ; 256
        jsr vputn               ; 256, with X 0 again
        ldx #VGAP1-512
        jsr vputn
        lda #0
        sta vsec
vbsec:  lda #$D5
        jsr vput
        lda #$AA
        jsr vput
        lda #$96
        jsr vput
        lda #VVOL
        jsr vput44
        lda vwtrk
        jsr vput44
        lda vsec
        jsr vput44
        lda #VVOL
        eor vwtrk
        eor vsec
        jsr vput44
        jsr vepi
        lda #0
        ldx #VGAP2
        jsr vputn
        lda #$D5
        jsr vput
        lda #$AA
        jsr vput
        lda #$AD
        jsr vput
        lda vwtrk
        sta vgtrk
        jsr vgen
        lda #0
        sta vx
        tax
vbd1:   lda DTTGT,x
        jsr vputv
        inx
        bne vbd1
vbd2:   lda DTTGT+256,x
        jsr vputv
        inx
        cpx #86
        bne vbd2
        ldy vx                  ; the checksum: the XOR of the 342 values
        lda p_wrtab,y
        jsr vput
        jsr vepi
        lda #0
        ldx #VGAP3
        jsr vputn
        inc vsec
        lda vsec
        cmp #16
        beq vbend
        jmp vbsec
vbend:  lda #p_PEND
        jmp vput

; vputv: the six-bit value in A into the stream as its disk byte, and
; into vx's XOR.
vputv:  tay
        eor vx
        sta vx
        lda p_wrtab,y
        jmp vput

; vgen: DTTGT, the 342 values of sector vsec on track vgtrk for the pass
; and the pattern (vgnext).
vgen:   lda vgtrk
        eor #$AC
        sta vlfsr+1
        lda vsec
        asl a
        asl a
        asl a
        asl a
        sta vtmp
        lda dtarea+DTPASS
        and #$0F
        ora vtmp
        eor #$E1                ; never 0 with the high byte: the seed
        sta vlfsr
        lda vgtrk
        clc
        adc dtarea+DTPASS
        sta vgbase
        lda #0
        sta vgi
        tax
vg1:    jsr vgnext
        sta DTTGT,x
        inc vgi
        inx
        bne vg1
vg2:    jsr vgnext
        sta DTTGT+256,x
        inc vgi
        inx
        cpx #86
        bne vg2
        lda vpat
        bne vgdone
        lda vgtrk               ; track identity: the track, the sector and
        sta DTTGT               ; the pass first
        lda vsec
        sta DTTGT+1
        lda dtarea+DTPASS
        and #$3F
        sta DTTGT+2
vgdone: rts

; vgnext: the next value in A, by the pattern. X is preserved.
;   0 track identity: the value's index plus the track and the pass
;   1 dense: $3F, disk byte $FF, the most flux changes
;   2 sparse: the values of $96, $9A, $B2 and $A6, the fewest flux changes
;   3 random: a 16-bit Galois LFSR, taps $B400, seeded by the track, the
;     sector and the pass, its low 6 bits
vgnext: lda vpat
        beq vgid
        cmp #1
        beq vgdense
        cmp #2
        beq vgsparse
        lsr vlfsr+1
        ror vlfsr
        bcc vgrand
        lda vlfsr+1
        eor #$B4
        sta vlfsr+1
vgrand: lda vlfsr
        and #$3F
        rts
vgid:   lda vgi
        clc
        adc vgbase
        and #$3F
        rts
vgdense: lda #$3F
        rts
vgsparse: lda vgi
        and #3
        tay
        lda vsparse,y
        rts

vsparse: .byte 0, 2, 14, 7      ; the values written as $96, $9A, $B2 and $A6

; vclass: vres, each sector's result from vread's states. A data field read
; is decoded: a byte not in the read table, or a checksum that isn't 0, is a
; bad data checksum; a value that differs from vgen's is a data mismatch.
vclass: lda #0
        sta vsec
vcsec:  ldy vsec
        lda vstate,y
        cmp #2
        beq vcdata
        tax
        lda vcmap,x
        jmp vcset
vcdata: lda vsec
        jsr vslot
        lda vro
        bne vcnogen
        lda vrtrk
        sta vgtrk
        jsr vgen
vcnogen: lda #0
        sta vx
        sta vmis
        tay
vcd1:   lda (vp),y
        tax
        lda DTRTAB,x
        bmi vcbad
        sta vtmp
        eor vx
        sta vx
        lda vtmp
        cmp DTTGT,y
        beq vcn1
        lda #1
        sta vmis
vcn1:   iny
        bne vcd1
        inc vp+1
vcd2:   lda (vp),y
        tax
        lda DTRTAB,x
        bmi vcbad
        sta vtmp
        eor vx
        sta vx
        cpy #86                 ; the checksum nibble, the 343rd
        beq vcsum
        lda vtmp
        cmp DTTGT+256,y
        beq vcn2
        lda #1
        sta vmis
vcn2:   iny
        bne vcd2                ; always
vcsum:  lda vx
        bne vcbad
        lda vro
        bne vcpass
        lda vmis
        beq vcpass
        lda #4
        bne vcset               ; always
vcpass: lda #0
        beq vcset               ; always
vcbad:  lda #3
vcset:  ldy vsec
        sta vres,y
        inc vsec
        lda vsec
        cmp #16
        beq vcend
        jmp vcsec
vcend:  rts

vcmap:  .byte 1, 2, 0, 3        ; vstate to result, for the states with no data read

; vstore: vres stored for vtrack, each failure counted, and sent as
; CMDDTTRACK, the track and its 16 results.
vstore: lda vtrack
        sta dtpkt
        lsr a
        lsr a
        lsr a
        lsr a
        sta vp+1
        lda vtrack
        asl a
        asl a
        asl a
        asl a
        clc
        adc #<(dtarea+DTDATA)
        sta vp
        lda vp+1
        adc #>(dtarea+DTDATA)
        sta vp+1
        clc
        lda vp
        adc #<(VTRACKS*16)
        sta vq
        lda vp+1
        adc #>(VTRACKS*16)
        sta vq+1
        ldy #0
vstsec: lda vres,y
        sta dtpkt+1,y
        sta (vp),y
        beq vstnext
        lda (vq),y
        cmp #255
        beq vstnext
        adc #1                  ; C is clear: below 255
        sta (vq),y
vstnext: iny
        cpy #16
        bne vstsec
        lda #CMDDTTRACK
        ldx #17
        jsr dtsend
        inc dtarea+DTDONE
        bne vstdone
        inc dtarea+DTDONE+1
vstdone: rts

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

dsdn:    .word 0                ; dswindow: the delay, in 32-cycle units, 0 for none yet
dsrunlim: .byte 0               ; dslim for each timed revolution
dskshift: .byte 0               ; 0 for the revolution that finds the delay, DSREVSHIFT for a reading
dsgot:   .byte 0                ; 1 when dstotal has a reading
dsidle:  .byte 0                ; readings sent since the PC's last keepalive
dstotal: .ds 3                  ; a reading's cycles
dsbase:  .ds 3                  ; dstimed and dsnext: a value being shifted
vkeep:   .byte 0                ; dtverify: 1 when the counts are copied across dtbegin
vpat:    .byte 0                ; the pattern, 0 to 3
vro:     .byte 0                ; VRO for read only
vnbr:    .byte 0                ; VNBR for the neighbor-track check
vlast:   .byte 0                ; and the last
vwtrk:   .byte 0                ; vwrite: the track written
vgtrk:   .byte 0                ; vgen: the track
vgi:     .byte 0                ; vgen: the value's index, low byte
vgbase:  .byte 0                ; and the track plus the pass
vlfsr:   .word 0                ; and the random pattern's LFSR
vmis:    .byte 0                ; vclass: 1 when a value differs from the pattern
vres:    .ds 16                 ; vclass: each sector's result
vfirst:  .ds 16                 ; the results of a track's first read, for the neighbor check

; The results area, at a page's start, so each page packet is one page.
         .align 256
dtarea:  .ds DTRESLEN

; dsacc's sums, on the page after the results area, so an indexed read
; doesn't cross a page: the nibbles and the $FFs, low byte first, for the
; reading, then the same at DSDUMMY for the pass that finds the field.
dssum:   .ds DSDUMMY*2

modend:

; The verify's buffers, after the module's bytes and not part of them, below
; the module area's end at $9000:
;
;   DTSTRM  the track's write stream, 26 pages and the end mark; after the
;           write, each sector's raw nibbles at SECSPAN bytes apart; and the
;           failure counts across dtbegin
;   DTRTAB  the read table, a page
;   DTTGT   a sector's 342 values, from vgen
DTSTRM = (modend + $FF) & $FF00
DTRTAB = DTSTRM + 27 * 256
DTTGT  = DTRTAB + 256
DTEND  = DTTGT + 342
