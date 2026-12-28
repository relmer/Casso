; ---------------------------------------------------------------------------
; DiskScan: a module of the link program. The read-only scan of a disk for
; Casso Explorer's drive test window: each sector read, with retries, and
; sent to the PC. Nothing is written to the disk.
;
; The commands are CMDDSREAD, CMDDSTRACK, CMDDTRESULTS and CMDDTPAGE. They
; are assigned ahead of this source by LinkProgram, from
; CassoLinkCodec::kCommands.
;
; The results area, its header, Send results and the controller check are
; in DiagCommon.s.
; ---------------------------------------------------------------------------

; The results area: 8 bytes, then the test's data. Eight pages, as
; DriveTest.s's, so Send results is the same for every diagnostics module.
DTRESPAGES = 8
DTRESLEN   = DTRESPAGES * 256

; The sector scan (dsread).
DSREADID   = 7                  ; its test id
DSFIRST    = 1                  ; the pass that reads every sector once
DSRETRY    = 2                  ; and the one that reads the failed sectors again
DSROWLEN   = 32                 ; a track's row in the results area: 16 results, then 16 counts of retries
DSOK       = 0                  ; a sector's results: it read and decoded,
DSNOADDR   = 1                  ; no address field,
DSBADADDR  = 2                  ; only address fields with a bad checksum,
DSBADDATA  = 3                  ; a data field that doesn't decode,
DSNODATA   = 4                  ; an address field with no data field after it
DSUNREAD   = $FF                ; and not read yet
DSREPLY    = 22                 ; CMDDSTRACK's payload: the track, 16 results, the retry and the angle
DSANGLIM   = 25                 ; dsfield's nibbles, in 256s: 6,400, about a revolution
DSNOANG    = $FF                ; an angle's first sector when the angle wasn't timed
DSPTRIES   = 34                 ; dspitch's address fields: two revolutions, and two more

; Zero page the program doesn't use, besides DiagCommon.s's.
dsrow    = $52                  ; and $53: a track's row

        .org $5000
        .byte 'C', 'M', 8, 8    ; disk scan, version 8
        .word PROGVER
        .word modend - $5000
        .word 0                 ; the CRC, which the PC fills in
        .byte 2
        .byte CMDDTRESULTS
        .word dtres
        .byte CMDDSREAD
        .word dsread

        .include "DiagCommon.s"

; ---------------------------------------------------------------------------
; The sector scan
; ---------------------------------------------------------------------------

; Sector scan (CMDDSREAD): drive, first track, last track and retries. Two
; passes. The first reads each track of the range once (vread, up to 2
; revolutions) and sends each sector that decodes, so the good sectors are
; on the PC before any track is read again. The second reads each track with
; a failed sector again, up to `retries` times, until every sector has been
; read, and sends only the sectors that had failed and now decode. A track
; with no failed sector isn't read in the second pass.
;
; Nothing here writes, and the module has no command that does, so the scan
; runs without a disk check.
;
; After each read of a track: a CMDDTPAGE for each sector sent, its sequence
; number the track's low four bits times 16 plus the address field's sector,
; then CMDDSTRACK, DSREPLY bytes: the track, its 16 results so far, the
; retry, 0 for the first pass, and the angle from the track before it, 4 bytes
; (dsangle). The first track has the sector spacing there (dspitch). The pages are first, as a sector's result is known only
; once it is decoded, which takes about as long as sending it.
;
; The results area has a row of DSROWLEN bytes for each track, from track 0:
; the 16 results, DSUNREAD for a sector not read yet, then the retries of
; each sector. The header's pass is the scan's pass, and its count the
; tracks the first pass has read.
;
; The arm goes to the first track, and to each track of the second pass,
; with the program's seek, which checks the track against an address field.
; The first pass steps to the rest with dsangle, which uses seekto alone, so
; a track with no address fields takes one revolution at most. Cancel is taken after each
; read of a track.
;
; The scan ends with status 4 when the drive doesn't return a nibble at the
; first track (dsany), and when the first pass doesn't find an address field
; on any track of the range: an empty drive can return noise, which is no different here
; from an unformatted disk. One track without them doesn't end it, as a
; failing disk can have such a track.
dsread: lda p_PKTBUF+1
        sta vtrack
        sta dsfrom
        lda p_PKTBUF+2
        cmp #VTRACKS
        bcc dslastok
        lda #VTRACKS-1
dslastok: sta dslast
        lda p_PKTBUF+3
        sta dstries
        lda #0
        sta dsseen
        lda #DSNOANG
        sta dsang
        lda #DSREADID
        jsr dtbegin
        jsr dsclear
        lda dslast
        cmp vtrack
        bcs dsrange
        jmp dsend               ; no track in the range
dsrange: jsr vrtab
        jsr vsinit
        jsr p_motoron
        lda vtrack
        jsr vseek
        ldx p_diskx
        jsr dsany
        bcc dsfirst
dsnodisk: lda #0
        sta p_index
        lda #DTNODISK
        jmp dtend

; The first pass.
dsfirst: jsr dspitch
dsread1: lda #0
        sta dstry
        jsr dstrack
        jsr dtpoll
        bcs dscancel
        inc dtarea+DTDONE
        lda vtrack
        cmp dslast
        bcs dspass2
        jsr dsangle
        jmp dsread1
dscancel: lda #DTCANCELED
        jmp dtend

; The second pass.
dspass2: lda dsseen
        beq dsnodisk
        lda #DSRETRY
        sta dtarea+DTPASS
        lda dstries
        beq dsend
        lda dsfrom
        sta vtrack
dsagain: jsr dsfailed
        bcc dsnext              ; every sector of the track has been read
        lda #0
        sta dstry
        lda vtrack
        jsr vseek
dsretry: inc dstry
        jsr dstrack
        jsr dtpoll
        bcs dscancel
        jsr dsfailed
        bcc dsnext
        lda dstry
        cmp dstries
        bcc dsretry
dsnext: lda vtrack
        cmp dslast
        bcs dsend
        inc vtrack
        jmp dsagain
dsend:  lda #DTOK
        jmp dtend

; dstrack: track vtrack read, each sector whose result isn't DSOK decoded,
; and each of those that decodes sent. The results are stored in the track's
; row, with 1 added to the retries of each sector read again when dstry isn't 0,
; and sent as CMDDSTRACK.
dstrack: lda vtrack
        jsr dttrack
        lda vtrack
        jsr vread
        jsr dtsettle            ; the last CMDDSTRACK sent, before more packets
        jsr dssetrow
        lda #0
        sta vsec
dssector: ldy vsec
        lda (dsrow),y
        beq dssnext             ; already sent
        lda dstry
        beq dsclass
        tya
        ora #16
        tay
        lda (dsrow),y
        clc
        adc #1
        sta (dsrow),y
dsclass: ldy vsec
        lda vstate,y
        tax
        ora dsseen
        sta dsseen
        lda dsclasses,x
        cpx #2
        bne dsstore             ; no data field was read
        jsr ckdec
        lda #DSBADDATA
        bcs dsstore
        lda vtrack
        asl a
        asl a
        asl a
        asl a
        ora vsec
        tax
        lda #CMDDTPAGE
        jsr p_sendpage
        lda #DSOK
dsstore: ldy vsec
        sta (dsrow),y
dssnext: inc vsec
        lda vsec
        cmp #16
        bne dssector
        ldy #15
dscopy: lda (dsrow),y
        sta dtpkt+1,y
        dey
        bpl dscopy
        lda vtrack
        sta dtpkt
        lda dstry
        sta dtpkt+17
        ldx #3
dsangcp: lda dsang,x
        sta dtpkt+18,x
        dex
        bpl dsangcp
        lda #DSNOANG
        sta dsang               ; the angle is sent once
        lda #CMDDSTRACK
        ldx #DSREPLY
        jmp dtsend

; dsangle: the arm from track vtrack to the next, vtrack with it, and the
; angle between the two tracks timed on the way. With interrupts off, the
; next address field with a good checksum is read, the arm is stepped, which
; takes the same time for every track, and the nibbles counted up to the end
; of the first address field with a good checksum on the new track. The time
; between the two fields is the step's plus 32 cycles a nibble, from which
; the PC computes the angle between the two sectors.
;
; dsang has the sector on the old track, or DSNOANG when either field wasn't
; found in about a revolution, then the sector on the new track, and the
; count, low byte first.
dsangle: php
        sei
        jsr dsfield
        ldy vaddr+2
        bcc dsaold
        ldy #DSNOANG
dsaold: sty dsang
        inc vtrack
        lda vtrack
        sta p_track
        jsr p_seekto
        lda dsang
        cmp #DSNOANG
        beq dsadone
        jsr dsfield
        bcs dsalost
        lda vaddr+2
        sta dsang+1
        lda vtmp2
        sta dsang+2
        lda vrh
        sta dsang+3
dsadone: plp
        rts
dsalost: lda #DSNOANG
        sta dsang
        plp
        rts

; dspitch: how far apart the sectors of track vtrack are, in dsang. On a
; formatted track the gap between the last sector and the first is of another
; size, so a sector isn't a sixteenth of a turn. With interrupts off, the nibbles
; are counted from sector 0's address field to sector 8's, and on to sector
; 0's again, which is a whole turn. dsang has the first count and then the
; second, high byte first. Its first byte is DSNOANG when a field wasn't
; found, as the caller set it.
;
; Each field costs a few nibbles that pass while its checksum is taken. They
; are lost from both counts alike, so the ratio of the two is right.
dspitch: php
        sei
        lda #DSPTRIES
        sta dsptry
dspzero: jsr dsfield
        bcs dspdone
        lda vaddr+2
        beq dspstart
        dec dsptry
        bne dspzero
        beq dspdone
dspstart: sta dspsum
        sta dspsum+1
dspnext: jsr dsfield
        bcs dsplost
        lda dspsum
        adc vtmp2
        sta dspsum
        lda dspsum+1
        adc vrh
        sta dspsum+1
        lda vaddr+2
        beq dspturn
        cmp #8
        bne dspmore
        lda dspsum+1
        sta dsang
        lda dspsum
        sta dsang+1
dspmore: dec dsptry
        bne dspnext
dsplost: lda #DSNOANG
        sta dsang
        bne dspdone
dspturn: lda dspsum+1
        sta dsang+2
        lda dspsum
        sta dsang+3
dspdone: plp
        rts

; dsfield: the next address field of track vtrack with a good checksum and
; a sector below 16, in vaddr, with the nibbles read up to its last one in
; vtmp2 and vrh, low byte first. C is set when no field is in DSANGLIM * 256
; nibbles, or no nibble from the drive.
dsfield: lda #0
        sta vtmp2
        sta vrh
        ldx p_diskx
        jsr dsany
        bcc dsfc
        rts
dsfscan: lda p_Q6L,x
        bpl dsfscan
dsfc:   inc vtmp2
        bne dsfcmp
        inc vrh
        ldy vrh
        cpy #DSANGLIM
        bcs dsfnone
dsfcmp: cmp #$D5
        bne dsfscan
dsf2:   lda p_Q6L,x
        bpl dsf2
        cmp #$AA
        bne dsfc
dsf3:   lda p_Q6L,x
        bpl dsf3
        cmp #$96
        bne dsfc
        ldy #0
        jsr dtmark
dsf4:   lda p_Q6L,x             ; volume, track, sector and checksum, 4 and 4
        bpl dsf4
        sec
        rol a
        sta vtmp
        nop
        nop
        nop
dsf5:   lda p_Q6L,x
        bpl dsf5
        and vtmp
        sta vaddr,y
        iny
        cpy #4
        bne dsf4
        clc
        lda vtmp2
        adc #10                 ; the field's nibbles after the D5
        sta vtmp2
        bcc dsfsum
        inc vrh
dsfsum: lda vaddr
        eor vaddr+1
        eor vaddr+2
        eor vaddr+3
        bne dsfscan
        lda vaddr+1
        cmp vtrack
        bne dsfscan
        lda vaddr+2
        cmp #16
        bcs dsfscan
        rts
dsfnone: sec
        rts

; vread's states as results: 0 no address field, 1 only address fields with
; a bad checksum, 2 a data field read, which dstrack decodes, and 3 no data
; field after its address field.
dsclasses: .byte DSNOADDR, DSBADADDR, DSOK, DSNODATA

; dsfailed: C set when track vtrack has a sector whose result isn't DSOK.
dsfailed: jsr dssetrow
        ldy #15
dsfloop: lda (dsrow),y
        bne dsfbad
        dey
        bpl dsfloop
        clc
        rts
dsfbad: sec
        rts

; dssetrow: dsrow at track vtrack's row, 32 bytes a track. A shift of the
; track's six bits by 5 puts its top three in the high byte.
dssetrow: lda vtrack
        lsr a
        lsr a
        lsr a
        sta dsrow+1
        lda vtrack
        asl a
        asl a
        asl a
        asl a
        asl a
        clc
        adc #<(dtarea+DTDATA)
        sta dsrow
        lda dsrow+1
        adc #>(dtarea+DTDATA)
        sta dsrow+1
        rts

; dsclear: every sector's result DSUNREAD. dtbegin has cleared the retries.
; vtrack is preserved.
dsclear: lda vtrack
        pha
        lda #VTRACKS-1
        sta vtrack
dsctrack: jsr dssetrow
        ldy #15
        lda #DSUNREAD
dscbyte: sta (dsrow),y
        dey
        bpl dscbyte
        dec vtrack
        bpl dsctrack
        pla
        sta vtrack
        rts

; ckgo: the module has no writing command, and doesn't list the disk check,
; so a go-ahead ends with status 2.
ckgo:   lda #DTCANCELED
        jmp dtend

dsfrom:  .byte 0                ; dsread: the first track
dslast:  .byte 0                ; and the last
dstries: .byte 0                ; and the most retries of a track
dstry:   .byte 0                ; dstrack: the retry, 0 in the first pass
dsang:   .ds 4                  ; dsangle: the angle, for the next CMDDSTRACK
dsptry:  .byte 0                ; dspitch: the address fields left to read
dspsum:  .word 0                ; and the nibbles since sector 0
dsseen:  .byte 0                ; and not 0 once a track has had an address field

; The results area, at a page's start, so each page packet is one page.
         .align 256
dtarea:  .ds DTRESLEN

modend:

; The buffers of DiagCommon.s's track reads, after the module's bytes and
; not part of them, below the module area's end at $9000.
DTSTRM = (modend + $FF) & $FF00
DTRTAB = DTSTRM + 27 * 256
DTTGT  = DTRTAB + 256
DTEND  = DTTGT + 342
