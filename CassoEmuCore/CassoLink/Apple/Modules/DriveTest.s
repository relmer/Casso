; ---------------------------------------------------------------------------
; DriveTest: a module of the link program. Tests of a floppy drive for Casso
; Explorer's drive test window: the disk check, speed, and format and
; verify. The position read of the quarter-track scan is in StepTest.s.
;
; The commands are CMDDTCHECK, CMDDTCHECKR, CMDDTGO, CMDDTSPEED,
; CMDDTSPEEDR, CMDDTVERIFY, CMDDTPHASE, CMDDTTRACK, CMDDTRESULTS and
; CMDDTPAGE, and the
; keepalive byte CMDDTACK. They are assigned ahead of this source by
; LinkProgram, from CassoLinkCodec::kCommands. CMDDTGO is not in the command
; table: it is taken only in the disk check's wait (dtawait).
;
; Format and verify writes only after a disk check and its go-ahead, or on a
; disk whose ID sector has the request's disk ID (dtguardid, in
; DiagCommon.s), unless its request is read only.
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
        .byte 'C', 'M', 6, 9    ; drive test, version 9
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
dsff     = $54                  ; and $55: the sync bytes before the field
dsdl     = $56                  ; dsdelay's count, low byte
dsdh     = $57                  ; and high byte
dsleft   = $58                  ; dswindow: the revolutions left to time
dssel    = $59                  ; dsacc: the offset into dssum, 0 or DSDUMMY
dslim    = $5A                  ; dsfind: the nibbles it may read, in 256s
vq       = $5F                  ; and $60: a second pointer, to the failure counts

; Format and verify (dtverify).
DTVERIFYID = 2                  ; its test id
VVOL       = 254                ; the volume written in each address field
VGAP1      = 544                ; self-sync bytes before sector 0: 26 pages - 16 * (363 + VGAP2 + VGAP3)
VGAP2      = 7                  ; and between an address field and its data field
VGAP3      = 12                 ; and after each data field
VNBR       = $80                ; the pattern byte's bit for the neighbor-track check
VRO        = $40                ; and for read only: no write, and no comparison of the data
VPATMASK   = $07                ; and its bits for the pattern, 0 to 4
VALTRUN    = $10                ; the alternating pattern's run: 16 dense values, then 16 sparse
VFLAGOFF   = 5                  ; the request's flags byte
VIDOFF     = 6                  ; and its disk ID, DTIDLEN bytes
VFINPL     = $01                ; the flags: data fields rewritten in place
VFMID      = $02                ; formatted half a sector after the old sector 0
VFDATA     = $04                ; the data from the PC
VFLAGS     = $07                ; every flag
VHLEAD     = 130                ; vmidwr's stream: self-sync bytes before sector 0
VHTAIL     = 88                 ; and after sector 15
VHDELAY    = 18                 ; and the delay after the old sector 0, in 32-cycle units
VIPSYNC    = 4                  ; vrewr's stream: self-sync bytes before the data field
VIPSPAN    = 384                ; and a sector's place in DTSTRM
VTRIES     = 3                  ; vgetdata: the times a sector is asked for
VPHWRITE   = 0                  ; CMDDTPHASE's phases: a track's write starts
VPHREAD    = 1                  ; its read
VPHNBR     = 2                  ; the neighbor-track check's reread
VPHDATA    = 3                  ; and a VFDATA pass's request for a sector
VNTRIES    = 2                  ; the neighbor-track check's retries
VNPASSED   = $80                ; vnerr's bit for a sector that a retry read

        .include "DiagCommon.s"

; The format and verify data, by offset in the results area: the first
; half's results, the counts, the second half's results, the half, and the
; phase and its track.
VCOUNTAT   = DTDATA + VTRACKS * 16
VRES2AT    = DTDATA + 2 * VTRACKS * 16
VHALFAT    = DTDATA + 3 * VTRACKS * 16
VPHASEAT   = VHALFAT + 1
VPTRKAT    = VHALFAT + 2
VKEEPLEN   = VPTRKAT + 1 - DTDATA ; the data copied across dtbegin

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
; keepalive is taken, and any other byte is a Cancel. The 6551 has room for
; one byte while the drive is read. The test stops when DSIDLEMAX readings go
; with no keepalive, about 2 seconds with nothing from the PC; a Cancel sent
; right after a keepalive can be lost, and the test ends then.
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
; more for each sync byte of the gap before the field's D5, its two more
; bits, plus DSFIXED,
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
; the pattern, the flags, and the disk ID: each track from the first to the
; last is written with 16 DOS 3.3 sectors of the pattern (vwrtrk), read back
; (vread), and each sector's result stored (vclass, vstore): 0 pass, 1 no
; address field, 2 a bad address checksum, 3 a bad data checksum, 4 data
; that differs from the pattern, 5 neighbor damage, 6 no data field after the
; address field, 7 misread after the neighbor's write. 5 and 7 have the kind
; of read failure in bits 4 to 6 (vnbrchk). Each failure adds 1 to the sector's count, up to 255. For a request whose pass
; is 2 or more, after a verify, the results area's data is copied across
; dtbegin, so the counts are added to and the other half's results remain.
; CMDDTTRACK goes out after each track: the track, its 16 results, then the
; count of address fields of another track that its reads passed (vother).
; CMDDTPHASE goes out when a track's write, its read, and its neighbor
; reread start (vphase). Cancel is taken between tracks.
;
; The flags byte (VFLAGOFF) is 0 when the request ends before it:
;   VFINPL  each sector's data field rewritten in place after its address
;           field (vbinpl, vrewr), so a sector stays at its place on the disk
;   VFMID   each track formatted again, its sector 0 half a sector after the
;           old sector 0 (vmidwr): the run's second half starts
;   VFDATA  the data comes from the PC (vgetdata), and is rewritten in place
; A pass's results go to the half's array, the first until a VFMID pass and
; the second from it on. A VFDATA pass's results are sent and not stored.
;
; The disk ID (VIDOFF) is DTIDLEN bytes. With one, sector DTIDSEC of track
; 0 is written as the ID sector in place of the pattern, by every format and
; every rewrite, and compared as written.
;
; Write protection is checked after the motor starts and before any write;
; a protected disk ends the test with status 3 and ERRPROTECT. A first pass
; that writes takes the arm to track 0's stop before its first track, and
; every track of a pass that writes is reached by steps alone (vstep).
;
; The pattern byte's bit 7 turns on the neighbor-track check: after track N
; is read, N + 1 is written, and N is read again. A sector that passed the
; first read and fails the second is read again, and is result 5 or 7
; (vnbrchk). A VFDATA pass has no
; neighbor-track check. Its bit 6 is read only: no write protection check,
; no write, and no comparison with the pattern, so the sectors on the disk
; are classified as missing, bad address checksum, bad data checksum, no
; data field, or pass.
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
; go-ahead armed it, or when the disk's ID sector has the request's disk ID
; (dtguardid); any other ends with status 7 and nothing is written. A
; read-only request writes nothing, so it runs without a check.
dtverify: lda p_PKTBUF+4
        and #VRO
        bne dvarmed             ; read only
        ldx #VIDOFF
        jsr dtguardid
        bcc dvarmed
        lda #DTVERIFYID
        jsr dtbegin
        lda #DTNOCHECK
        jmp dtend
dvarmed: jsr vopts
        lda #0
        sta vkeep
        lda dtarea+DTTEST
        cmp #DTVERIFYID
        bne dvbegin
        lda p_PKTBUF+3
        cmp #2
        bcc dvbegin
        inc vkeep               ; a later pass: the data is copied out
        lda #<(dtarea+DTDATA)
        sta vp
        lda #>(dtarea+DTDATA)
        sta vp+1
        lda #<DTSTRM
        sta vq
        lda #>DTSTRM
        sta vq+1
        jsr vcopy
dvbegin: lda #DTVERIFYID
        jsr dtbegin
        lda vkeep
        beq dvfresh
        lda #<DTSTRM            ; and back
        sta vp
        lda #>DTSTRM
        sta vp+1
        lda #<(dtarea+DTDATA)
        sta vq
        lda #>(dtarea+DTDATA)
        sta vq+1
        jsr vcopy
        jmp dvhalf
dvfresh: lda #1                 ; every result of both halves $FF, not tested
        jsr vffill
        lda #2
        jsr vffill
dvhalf: lda #1
        ldx vkeep
        beq dvhmid
        lda dtarea+VHALFAT      ; the half of the pass before
        bne dvhmid
        lda #1
dvhmid: ldx vmidp
        beq dvhset
        lda #2
dvhset: sta vhalf
        sta dtarea+VHALFAT
        lda vkeep
        beq dvpass1
        lda vnost
        bne dvpass1
        lda vhalf               ; the half's results $FF for this pass
        jsr vffill
dvpass1: lda p_PKTBUF+3
        bne dvpass
        lda #1
dvpass: sta dtarea+DTPASS
        lda p_PKTBUF+4
        sta dtarea+DTPATTERN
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
        bcc dvrecal
        lda #DTPROT
        jmp dtend
dvrecal: lda vkeep
        bne dvloop
        ldx p_drive             ; the first pass: the arm's position is unknown, so
        lda #$FF                ; vstep takes it to track 0's stop first
        sta p_curhalf-1,x
dvloop: lda vlast
        cmp vtrack
        bcs dvtrack
        jmp dvdone
dvtrack: lda #0
        sta vother
        lda vro
        beq dvwrite
        lda vtrack
        jsr vseek
        jmp dvread
dvwrite: lda #VPHWRITE
        ldx vtrack
        jsr vphase
        lda vtrack
        jsr vwrtrk
dvread: lda #VPHREAD
        ldx vtrack
        jsr vphase
        lda vtrack
        jsr vread
        jsr vclass
        lda vnbr
        beq dvstore
        lda vro
        bne dvstore
        lda vtrack
        cmp vlast
        bcs dvstore
        jsr vnbrchk
dvstore: jsr vstore
        jsr dtpoll
        bcs dvcancel
        inc vtrack
        jmp dvloop
dvdone: lda #DTOK
        jmp dtend
dvcancel: lda #DTCANCELED
        jmp dtend

; vnbrchk: the neighbor-track check of track vtrack, after its first read:
; the next track written, then vtrack read again. A sector that passed the
; first read and fails this one is read up to VNTRIES more times with the arm
; where it is, so one bad read isn't taken for damage. Its result in vres is
; 5 when every read fails, or 7 when a retry reads it, with the result of the
; read after the neighbor's write in bits 4 to 6. A sector that failed the
; first read has the result of that read.
vnbrchk: ldx #15
vnsave: lda vres,x
        sta vfirst,x
        dex
        bpl vnsave
        lda #VPHWRITE
        ldx vtrack
        inx
        jsr vphase
        lda vtrack
        clc
        adc #1
        jsr vwrtrk
        lda vtrack
        jsr vstep
        jsr vnread
        ldx #15
vnnew:  lda #0
        ldy vfirst,x
        bne vnnew1
        lda vres,x
vnnew1: sta vnerr,x
        dex
        bpl vnnew
        lda #VNTRIES
        sta vntry
vnretry: ldx #15
vnfind: lda vnerr,x
        beq vnfnext
        bpl vnagain             ; no read has passed
vnfnext: dex
        bpl vnfind
        bmi vnmerge             ; always
vnagain: lda vntry
        beq vnmerge
        dec vntry
        jsr vnread
        ldx #15
vnmark: lda vnerr,x
        beq vnmnext
        lda vres,x
        bne vnmnext
        lda vnerr,x
        ora #VNPASSED
        sta vnerr,x
vnmnext: dex
        bpl vnmark
        bmi vnretry             ; always
vnmerge: ldx #15
vnm1:   lda vfirst,x
        bne vnmset              ; the first read's failure is the result
        lda vnerr,x
        beq vnmset
        tay
        asl a
        asl a
        asl a
        asl a
        ora #5
        cpy #VNPASSED
        bcc vnmset
        ora #2                  ; 7
vnmset: sta vres,x
        dex
        bpl vnm1
        rts

; vnread: track vtrack read under the head as it is, for the neighbor-track
; check, and its sectors' results in vres.
vnread: lda #VPHNBR
        ldx vtrack
        jsr vphase
        lda vtrack
        jsr vread
        jmp vclass

; ckgo: the disk check's go-ahead, with its command in A: format and
; verify runs, and any other command ends the check with status 2.
ckgo:   cmp #CMDDTVERIFY
        bne ckgono
        jmp dtverify
ckgono: lda #DTCANCELED
        jmp dtend

; vstep: the arm to track A by steps alone (the program's seekto). The
; program's seek also reads an address field and, when its track byte isn't
; A, takes that byte as the arm's track and steps again. A disk under test
; can have fields with any track byte, such as the stepper test's, whose
; track bytes are quarter-track positions up to 139, so a write never
; follows a seek.
vstep:  sta p_track
        jmp p_seekto

; vopts: the request's options: the pattern, read only and the
; neighbor-track check from the pattern byte; the flags, 0 when the request
; ends before them, into vmidp, vnost and vflags; and the disk ID, copied to
; vid, with vhasid 1 when the request has one that isn't all zeros. A VFDATA
; pass is rewritten in place and has no neighbor-track check.
vopts:  lda p_PKTBUF+4
        and #VPATMASK
        sta vpat
        lda p_PKTBUF+4
        and #VRO
        sta vro
        lda p_PKTBUF+4
        and #VNBR
        sta vnbr
        lda #0
        sta vflags
        sta vhasid
        lda p_lenlo
        cmp #VFLAGOFF+1
        bcc vonoflag
        lda p_PKTBUF+VFLAGOFF
        and #VFLAGS
        sta vflags
vonoflag: lda vflags
        and #VFMID
        sta vmidp
        lda vflags
        and #VFDATA
        sta vnost
        beq vonodata
        lda #0
        sta vnbr
        lda vflags
        ora #VFINPL
        sta vflags
vonodata: lda p_lenlo
        cmp #VIDOFF+DTIDLEN
        bcc vonoid
        ldx #DTIDLEN-1
        lda #0
vocopy: ora p_PKTBUF+VIDOFF,x
        pha
        lda p_PKTBUF+VIDOFF,x
        sta vid,x
        pla
        dex
        bpl vocopy
        cmp #0
        beq vonoid
        lda #1
        sta vhasid
vonoid: rts

; vffill: the results of half A, 1 or 2, set to $FF, not tested.
vffill: jsr vhbase
        ldx #2
        ldy #0
        lda #$FF
vff1:   sta (vp),y
        iny
        bne vff1
        inc vp+1
        dex
        bne vff1
vff2:   sta (vp),y
        iny
        cpy #VTRACKS*16-512
        bne vff2
        rts

; vhbase: vp at the results of half A, 1 or 2.
vhbase: cmp #2
        beq vhb2
        lda #<(dtarea+DTDATA)
        sta vp
        lda #>(dtarea+DTDATA)
        sta vp+1
        rts
vhb2:   lda #<(dtarea+VRES2AT)
        sta vp
        lda #>(dtarea+VRES2AT)
        sta vp+1
        rts

; vcopy: the VKEEPLEN bytes of the results area's data copied from vp to vq.
vcopy:  ldx #>VKEEPLEN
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
        cpy #<VKEEPLEN
        bne vctail
        rts

; vphase: CMDDTPHASE, track X and phase A, sent and stored in the results
; area: VPHWRITE a write starts, VPHREAD a read, VPHNBR the neighbor-track
; check's reread.
vphase: sta dtarea+VPHASEAT
        sta dtpkt+1
        stx dtarea+VPTRKAT
        stx dtpkt
        txa
        jsr dttrack
        lda #CMDDTPHASE
        ldx #2
        jmp dtsend

; vwrtrk: track A written as the flags specify: its data from the PC, or the
; pattern rewritten in place, or formatted half a sector on, or formatted.
vwrtrk: sta vwtrk
        jsr vstep
        lda vflags
        and #VFDATA
        bne vwdata
        lda vflags
        and #VFINPL
        bne vwinpl
        lda vmidp
        bne vwmid
        jsr vbuild
        jmp vplay
vwmid:  jsr vbuild
        jmp vmidwr
vwinpl: jsr vbinpl
        jmp vrewr
vwdata: jsr vgetdata
        jmp vrewr

; vbuild: DTSTRM, the stream vplay writes, as the program's buildformat
; builds one: VGAP1 self-sync bytes, then for each sector 0 to 15 its address
; field, VGAP2 self-sync bytes, its data field, and VGAP3 self-sync bytes,
; then the end mark. 0 in the stream is a self-sync byte. A sector with its
; gaps is 382 bytes, so the stream is 26 pages. A sector takes 12,376 cycles
; to write and all 16 about 198,000, under a revolution up to about 309 RPM,
; and the rest of the stream wraps into the first gap.
;
; With vmidp set, for vmidwr, the stream starts with VHLEAD self-sync bytes
; and ends with VHTAIL more after the sectors.
vbuild: lda #<DTSTRM
        sta vp
        lda #>DTSTRM
        sta vp+1
        lda #0
        ldx vmidp
        beq vbfull
        ldx #VHLEAD
        jsr vputn
        jmp vbsecs
vbfull: tax
        jsr vputn               ; 256
        jsr vputn               ; 256, with X 0 again
        ldx #VGAP1-512
        jsr vputn
vbsecs: lda #0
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
        lda vwtrk
        sta vgtrk
        jsr vgen
        jsr vbdata
        lda #0
        ldx #VGAP3
        jsr vputn
        inc vsec
        lda vsec
        cmp #16
        beq vbend
        jmp vbsec
vbend:  lda vmidp
        beq vbmark
        lda #0
        ldx #VHTAIL
        jsr vputn
vbmark: lda #p_PEND
        jmp vput

; vbdata: a data field into the stream: its prologue, DTTGT's 342 values,
; the checksum, and the epilogue.
vbdata: lda #$D5
        jsr vput
        lda #$AA
        jsr vput
        lda #$AD
        jsr vput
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
        jmp vepi

; vputv: the six-bit value in A into the stream as its disk byte, and
; into vx's XOR.
vputv:  tay
        eor vx
        sta vx
        lda p_wrtab,y
        jmp vput

; vbinpl: each sector's stream for vrewr at its place (vipslo, vipshi):
; VIPSYNC self-sync bytes, the data field of the pattern for track vwtrk,
; and the end mark.
vbinpl: lda #0
        sta vsec
vbiloop: lda vwtrk
        sta vgtrk
        jsr vgen
        jsr vbsecs1
        inc vsec
        lda vsec
        cmp #16
        bne vbiloop
        rts

; vbsecs1: sector vsec's stream for vrewr from DTTGT.
vbsecs1: ldy vsec
        lda vipslo,y
        sta vp
        lda vipshi,y
        sta vp+1
        lda #0
        ldx #VIPSYNC
        jsr vputn
        jsr vbdata
        lda #p_PEND
        jmp vput

; vgetdata: each sector's stream for vrewr from the PC's data: for each
; sector, CMDDTPHASE with VPHDATA, the track and the sector, and the PC's
; Sector data, or a sector of one value, read into p_SECBUF as the
; program's getsector reads it. Its CRC is kept (vsbcrc), and it is encoded
; (vfromenc) into its stream. A sector that doesn't come is asked for again,
; VTRIES times in all, and then the test ends with status 2, as it does for
; Cancel.
vgetdata: lda #0
        sta vsec
vgdsec: lda #VTRIES
        sta vtries
vgdask: lda vwtrk
        sta dtpkt
        lda #VPHDATA
        sta dtpkt+1
        lda vsec
        sta dtpkt+2
        sta p_sector
        lda #CMDDTPHASE
        ldx #3
        jsr dtsend
        jsr dtsettle
        ifdef p_CASSETTE
        jsr p_getenvt
        bcs vgdretry
        cmp #CMDCANCEL
        beq vgdcancel
        else
        jsr vgdwait
        bcs vgdretry
        cmp #DTCANCEL
        beq vgdcancel
        jsr p_gestart           ; the rest of its envelope, as getenvt reads it
        endif
        jsr p_gsdatacmd
        bcs vgdretry
        jsr vsbcrc
        jsr vfromenc
        jsr vbsecs1
        inc vsec
        lda vsec
        cmp #16
        bne vgdsec
        rts
vgdretry:
        ifdef p_CASSETTE
        jsr p_drain
        endif
        dec vtries
        bne vgdask
vgdcancel: lda #DTCANCELED
        jmp dtend

        ifndef p_CASSETTE
; vgdwait: the first byte of the PC's packet, or a Cancel, in A with C clear;
; C set after about 4 seconds with neither. Any other byte is dropped. The
; program's getenvt has no end to its wait, and drops a Cancel, as p_op is 0
; during a test.
vgdwait: lda #0
        sta dtwl
        sta dtwm
vgdpoll: jsr dtpoll
        bcs vgdbyte
        dec dtwl
        bne vgdpoll
        dec dtwm
        bne vgdpoll
        sec
        rts
vgdbyte: cmp #DTCANCEL
        beq vgdhave
        cmp #$C1
        bne vgdpoll
        sta p_inpkt             ; a wait inside a packet is not one at main
vgdhave: clc
        rts
        endif

; vsbcrc: the CRC-16/XMODEM of p_SECBUF kept for sector vsec.
vsbcrc: lda #<p_SECBUF
        sta vp
        lda #>p_SECBUF
        sta vp+1
        jsr vcrc
        ldy vsec
        lda p_crclo
        sta vcrclo,y
        lda p_crchi
        sta vcrchi,y
        rts

; vcrc: the CRC-16/XMODEM of the page at vp into p_crclo and p_crchi, with
; the program's table.
vcrc:   ldy #0
        sty p_crclo
        sty p_crchi
vcrcl:  lda (vp),y
        jsr p_crcupd
        iny
        bne vcrcl
        rts

; vgen: DTTGT, the 342 values of sector vsec on track vgtrk for the pass
; and the pattern (vgnext), or of the ID sector (vidgen) for sector DTIDSEC
; of track 0 when the request has a disk ID.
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
        lda vgtrk               ; the track, the sector, and the pass come
        sta DTTGT               ; first in every pattern, so the values of a
        lda vsec                ; write that never happened don't match
        sta DTTGT+1
        lda dtarea+DTPASS
        and #$3F
        sta DTTGT+2
        lda vhasid
        beq vgret
        lda vgtrk
        bne vgret
        lda vsec
        cmp #DTIDSEC
        beq vidgen
vgret:  rts

; vidgen: DTTGT, the values of the ID sector: the signature, the disk ID,
; and zeros, encoded (vfromenc).
vidgen: ldx #0
        txa
vizero: sta p_SECBUF,x
        inx
        bne vizero
        ldx #DTSIGLEN-1
visig:  lda dtidsig,x
        sta p_SECBUF,x
        dex
        bpl visig
        ldx #DTIDLEN-1
viid:   lda vid,x
        sta p_SECBUF+DTSIGLEN,x
        dex
        bpl viid
        ; falls into vfromenc

; vfromenc: DTTGT, the values on the disk of the sector in p_SECBUF: the
; program's encode lays out its 86 two-bit groups and then its 256 six-bit
; values, and each value on the disk is the XOR of one of them with the one
; before.
vfromenc: jsr p_encode
        lda #0
        sta vtmp
        tax
vfe1:   lda p_WRAUX,x
        tay
        eor vtmp
        sta DTTGT,x
        sty vtmp
        inx
        cpx #86
        bne vfe1
        ldx #0
vfe2:   lda p_WRPRI,x
        tay
        eor vtmp
        sta DTTGT+86,x
        sty vtmp
        inx
        bne vfe2
        rts

; vgnext: the next value in A, by the pattern. X is preserved.
;   0 track identity: the value's index plus the track and the pass
;   1 dense: $3F, disk byte $FF, the most flux changes
;   2 sparse: the values of $96, $9A, $B2 and $A6, the fewest flux changes
;   3 random: a 16-bit Galois LFSR, taps $B400, seeded by the track, the
;     sector and the pass, its low 6 bits
;   4 alternating: VALTRUN dense values, then VALTRUN sparse, in turn
vgnext: lda vpat
        beq vgid
        cmp #1
        beq vgdense
        cmp #2
        beq vgsparse
        cmp #4
        beq vgalt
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
vgalt:  lda vgi
        and #VALTRUN
        beq vgdense
vgsparse: lda vgi
        and #3
        tay
        lda vsparse,y
        rts
vgdense: lda #$3F
        rts

vsparse: .byte 0, 2, 14, 7      ; the values written as $96, $9A, $B2 and $A6

; vclass: vres, each sector's result from vread's states. A data field read
; is decoded: a byte not in the read table, or a checksum that isn't 0, is a
; bad data checksum; a value that differs from vgen's is a data mismatch.
; For a VFDATA pass, the data field is decoded (ckdec) and its CRC compared
; with the PC's sector's.
vclass: lda #0
        sta vsec
vcsec:  ldy vsec
        lda vstate,y
        cmp #2
        beq vcdata
        tax
        lda vcmap,x
        jmp vcset
vcdata: lda vnost
        beq vcpat
        jmp vcpc
vcpat:  lda vsec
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
vcmis:  lda #4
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
vcpc:   jsr ckdec
        bcs vcbad
        lda #<p_PAGEBUF
        sta vp
        lda #>p_PAGEBUF
        sta vp+1
        jsr vcrc
        ldy vsec
        lda p_crclo
        cmp vcrclo,y
        bne vcmis
        lda p_crchi
        cmp vcrchi,y
        bne vcmis
        beq vcpass              ; always

vcmap:  .byte 1, 2, 0, 6        ; vstate to result, for the states with no data read

; vstore: vres sent as CMDDTTRACK, the track, its 16 results, and the count
; of address fields of another track, and except for a VFDATA pass, stored for vtrack in the half's results, each failure
; counted.
vstore: lda vtrack
        sta dtpkt
        lsr a
        lsr a
        lsr a
        lsr a
        sta vt16+1
        lda vtrack
        asl a
        asl a
        asl a
        asl a
        sta vt16
        lda vhalf
        jsr vhbase
        clc
        lda vp
        adc vt16
        sta vp
        lda vp+1
        adc vt16+1
        sta vp+1
        clc
        lda #<(dtarea+VCOUNTAT)
        adc vt16
        sta vq
        lda #>(dtarea+VCOUNTAT)
        adc vt16+1
        sta vq+1
        ldy #0
vstsec: lda vres,y
        sta dtpkt+1,y
        ldx vnost
        bne vstnext             ; results sent only
        sta (vp),y
        cmp #0
        beq vstnext
        lda (vq),y
        cmp #255
        beq vstnext
        adc #1                  ; C is clear: below 255
        sta (vq),y
vstnext: iny
        cpy #16
        bne vstsec
        lda vother
        sta dtpkt+17
        lda #CMDDTTRACK
        ldx #18
        jsr dtsend
        inc dtarea+DTDONE
        bne vstdone
        inc dtarea+DTDONE+1
vstdone: rts

; vipslo, vipshi: each sector's stream for vrewr, VIPSPAN bytes apart in
; DTSTRM.
vipslo: .byte <(DTSTRM+0*VIPSPAN), <(DTSTRM+1*VIPSPAN), <(DTSTRM+2*VIPSPAN), <(DTSTRM+3*VIPSPAN)
        .byte <(DTSTRM+4*VIPSPAN), <(DTSTRM+5*VIPSPAN), <(DTSTRM+6*VIPSPAN), <(DTSTRM+7*VIPSPAN)
        .byte <(DTSTRM+8*VIPSPAN), <(DTSTRM+9*VIPSPAN), <(DTSTRM+10*VIPSPAN), <(DTSTRM+11*VIPSPAN)
        .byte <(DTSTRM+12*VIPSPAN), <(DTSTRM+13*VIPSPAN), <(DTSTRM+14*VIPSPAN), <(DTSTRM+15*VIPSPAN)
vipshi: .byte >(DTSTRM+0*VIPSPAN), >(DTSTRM+1*VIPSPAN), >(DTSTRM+2*VIPSPAN), >(DTSTRM+3*VIPSPAN)
        .byte >(DTSTRM+4*VIPSPAN), >(DTSTRM+5*VIPSPAN), >(DTSTRM+6*VIPSPAN), >(DTSTRM+7*VIPSPAN)
        .byte >(DTSTRM+8*VIPSPAN), >(DTSTRM+9*VIPSPAN), >(DTSTRM+10*VIPSPAN), >(DTSTRM+11*VIPSPAN)
        .byte >(DTSTRM+12*VIPSPAN), >(DTSTRM+13*VIPSPAN), >(DTSTRM+14*VIPSPAN), >(DTSTRM+15*VIPSPAN)

; vrewr: each sector's data field on the track under the head rewritten in
; place from its stream (vipslo, vipshi), with interrupts off. After an
; address field of track vwtrk with a good checksum and the epilogue's DE
; AA, its sector's stream is written at once, so the data field is where
; the format put it. Each sector is written once, until all 16 are or
; VREADLIM * 256 nibbles pass, about 2 revolutions, counted as vread counts
; them. No nibble from the drive in about 0.1 seconds (dsany) ends it.
;
; From the read of the epilogue's AA, about 416 cycles after the address
; field's D5, to the first store is 105 cycles. That is in the old gap's
; second self-sync byte. vplayat's self-sync byte and the stream's VIPSYNC, 5
; in all, take 192 cycles, 40 each and 32 for the last, so the data field's
; D5 is about 713 cycles after the address field's D5; the format put it 728
; cycles after. A read that starts on a leftover bit of the old byte needs 4
; self-sync bytes to be in step again before the D5.
;
; The epilogue's last nibble is stored about 11,850 cycles after the address
; field's D5, and write mode ends 92 cycles later (vplay). The next address
; field is 12,376 cycles after this one, so about 435 of the 480 cycles of
; the format's gap are left, 10 self-sync bytes.
vrewr:  lda #0
        sta vdone
        sta vrl
        ldx #15
vwclr:  sta vstate,x
        dex
        bpl vwclr
        lda #VREADLIM
        sta vrh
        php
        sei
        ldx p_diskx
        jsr dsany
        bcc vwc                 ; with the first nibble
        jmp vrend
vwscan: dec vrl
        bne vww
        dec vrh
        bne vww
        jmp vrend
vww:    lda p_Q6L,x
        bpl vww
vwc:    cmp #$D5
        bne vwscan
vw2:    lda p_Q6L,x
        bpl vw2
        cmp #$AA
        bne vwc
vw3:    lda p_Q6L,x
        bpl vw3
        cmp #$96
        bne vwc
        ldy #0
vwa1:   lda p_Q6L,x             ; volume, track, sector and checksum, 4 and 4
        bpl vwa1
        sec
        rol a
        sta vtmp
vwa2:   lda p_Q6L,x
        bpl vwa2
        and vtmp
        sta vaddr,y
        iny
        cpy #4
        bne vwa1
vwe1:   lda p_Q6L,x             ; the epilogue's DE
        bpl vwe1
        cmp #$DE
        bne vwskip
vwe2:   lda p_Q6L,x             ; 4, and its AA
        bpl vwe2                ; 2
        cmp #$AA                ; 2
        bne vwskip              ; 2
        lda vaddr               ; 4
        eor vaddr+1             ; 4
        eor vaddr+2             ; 4
        eor vaddr+3             ; 4
        bne vwskip              ; 2
        ldy vaddr+2             ; 4
        cpy #16                 ; 2
        bcs vwskip              ; 2
        lda vaddr+1             ; 4
        cmp vwtrk               ; 4
        bne vwskip              ; 2
        lda vstate,y            ; 4
        bne vwskip              ; 2
        lda #1                  ; 2
        sta vstate,y            ; 5
        lda vipshi,y            ; 4
        pha                     ; 3
        lda vipslo,y            ; 4
        tay                     ; 2
        pla                     ; 4
        jsr vplayat             ; 33 to the store: 105 from the read
        ldx p_diskx
        lda #<349               ; the field's nibbles, written
        jsr vrcount
        lda #>349
        jsr vrcounthi
        inc vdone
        lda vdone
        cmp #16
        beq vwfull
        jmp vww
vwfull: jmp vrend
vwskip: lda #13                 ; an address field's nibbles
        jsr vrcount
        jmp vwscan

; vmidwr: DTSTRM, built by vbuild with vmidp set, written to the track under
; the head so its sector 0 starts half a sector, 6,188 cycles, after the old
; sector 0's: dsfind finds the old sector 0's address field and returns
; just after the read of its 9th nibble, about 288 cycles after its D5, and
; the write starts after VHDELAY units (dsdelay). From that read to the
; first store:
;
;   dsfind, from the read through rts     18
;   bcs, not taken                         2
;   the delay set                         12
;   dsdelay, its JSR and RTS included     32 * VHDELAY + 25
;   jsr vplay, to the store               37
;
; 670 for VHDELAY 18. The first store's self-sync byte and the stream's
; VHLEAD take 5,232 more, 40 each and 32 for the last, so the new sector 0's
; D5 is about 6,190 cycles after the old one's. With no sector 0 found, the
; track is formatted from where the head is.
;
; The write is about 206,830 cycles long, from the first store to the end of
; write mode: it covers the old sector 0's address field, about 958 cycles
; before the first store, and stops short of the new sector 0, from about 296
; to 304 RPM at 1.0227 MHz.
vmidwr: lda #DSSYNCLIM
        sta dslim
        php
        sei
        jsr dsfind
        bcs vmplay
        lda #<VHDELAY           ; 2
        sta dsdn                ; 4
        lda #>VHDELAY           ; 2
        sta dsdn+1              ; 4
        jsr dsdelay
vmplay: jsr vplay
        lda #0                  ; no speed test delay known
        sta dsdn
        sta dsdn+1
        plp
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
; dsff the $FFs after the last $AA before the D5, at most 255. C is set when
; dsany doesn't read a nibble, with dsn 0, and when dslim * 256 nibbles pass
; with no such field.
;
; A nibble is in the latch about 8 cycles, and 4 more for each zero bit after
; it (Sather, Understanding the Apple IIe, table 9.5), and the next comes 32
; cycles after it, so the latch is polled every 7 cycles, and a nibble's
; handling reads the latch again 10 to 31 cycles after the read that found
; it: never the same nibble twice and never past the next. A loop that also
; counted its polls couldn't poll that often, so the time from a search's
; first poll to the field is counted in nibbles, 32 cycles each and 40 for
; a sync byte (dsacc). A $FF in a data field is 32 cycles, so the count starts
; again at each $AA: every field's epilogue has one, and no data nibble is
; $AA. The place where a format's write ended can be in the gap before sector
; 0. The first nibbles read after it aren't $FF, and the sync bytes before it
; count too.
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
dfcls:  cmp #$FF                ; 2
        beq dfsync              ; 2
        cmp #$D5                ; 2
        beq dff1                ; 2
        cmp #$AA                ; 2
        bne dfnext              ; 3: 26 cycles from read to read
        sty dsff                ; 3, only the sync bytes after an epilogue count
        beq dfnext              ; 3, always: 31 cycles from read to read
dfsync: inc dsff                ; 5
        bne dfnext              ; 3: 26 cycles from read to read
        dec dsff                ; 255 at most, more than a timed revolution reads
        bne dfnext              ; always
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
vkeep:   .byte 0                ; dtverify: 1 when the data is copied across dtbegin
vpat:    .byte 0                ; the pattern, 0 to 4
vflags:  .byte 0                ; the request's flags
vmidp:   .byte 0                ; VFMID for the format half a sector on
vnost:   .byte 0                ; VFDATA for the PC's data: results sent and not stored
vhasid:  .byte 0                ; 1 when the request has a disk ID
vid:     .ds DTIDLEN            ; and the ID
vhalf:   .byte 0                ; the half the pass's results go to, 1 or 2
vtries:  .byte 0                ; vgetdata: the times left to ask for the sector
vt16:    .word 0                ; vstore: the track times 16
vcrclo:  .ds 16                 ; vgetdata: each sector's CRC, low byte
vcrchi:  .ds 16                 ; and high byte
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
vnerr:   .ds 16                 ; vnbrchk: each sector's failure after the neighbor's write, 0 for none
vntry:   .byte 0                ; and the retries left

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
;   DTSTRM  the track's write stream, 26 pages and the end mark, or each
;           sector's stream for vrewr, VIPSPAN bytes apart; after the
;           write, each sector's raw nibbles at SECSPAN bytes apart; and the
;           results area's data across dtbegin
;   DTRTAB  the read table, a page
;   DTTGT   a sector's 342 values, from vgen
DTSTRM = (modend + $FF) & $FF00
DTRTAB = DTSTRM + 27 * 256
DTTGT  = DTRTAB + 256
DTEND  = DTTGT + 342
