; ---------------------------------------------------------------------------
; Capture: a module of the link program. Raw capture of one quarter-track
; position of a 5.25" disk, for a WOZ of a copy-protected disk.
;
; Request (CMDCAPTURE): the percentages at the request's start and end, the
; drive, the quarter-track position, 0 to 139, and the delay of the second
; read of each byte: 0 for 8 cycles, 1 for 12, 2 for 10 and 3 for 11,
; with $80 added to take the arm
; to track 0 first (cpknown); then the position to wait on,
; $FF for none, the marker's length, up to CMARKMAX, and its bytes. The arm
; goes to the position: to the half track with cpstep, and for
; an odd position, to the quarter between it and the next half track, with
; both their phases on while the read runs.
;
; A read that starts the motor waits another 750 ms, as a disk coming up to
; speed would make the read's bytes and the wait's timing wrong.
;
; With a position to wait on, the arm goes there first and the latch is read
; until the marker passes (cpfind), and the arm then steps to the position and
; the read starts. Every instruction from the marker's last byte to the read's
; first is the same each time, so the read starts a fixed number of cycles
; after the marker passes, and the PC can place the track's data relative to
; the track the marker is on, as a nibble copier's synchronized tracks are
; placed. Interrupts are off from before the wait to the end of the read.
;
; The read fills CAPBUF to CAPEND with the bytes as the data latch has them,
; with no gap between bytes: a little over two revolutions of a 16-sector
; track. By Sather's Table 9.5, a finished byte is about 8 cycles in the latch,
; and 4 more for each zero bit after it, so the loop reads the latch again
; 8 or 12 cycles after it finds a byte; when the latch has the same byte
; then, the byte is followed by zero bits, as a sync byte is, and it is
; stored with its top bit clear. A disk byte always has its top bit set, so
; the bit is free. The read that finds a byte is up to 7 cycles after the
; byte is finished, so one read at 8 marks a byte followed by one zero bit
; about four times in seven, and one at 12 marks one followed by two zero
; bits as often: the PC counts the zero bits from the marks of several reads.
;
; The loop is one copy per page, made by capbuild, so that no page crossing
; adds cycles to a byte.
;
; Reply: the bytes encoded (encode), in Capture data packets (CMDCAPDATA) of
; a sequence number, 256 bytes of the encoding and their CRC-16/XMODEM, low
; byte first; then a Status, whose count of sectors done is 1 when the disk
; is write-protected. The last packet is padded with zeros.
;
; The encoding begins with the revolution's length in bytes, low byte first,
; 0 when findrev doesn't find one. Then the bytes' values, each with its top
; bit set, so none is 0: each value is itself, and 0 begins a token, until
; every byte is given:
;
;   0 n      n of 1 to 127: n + 2 values the same as those a revolution earlier
;   0 $80+n  n of 0 to 127: the next value, repeated n + 3 times
;   0 0 d    the byte a revolution earlier moves by d, a signed byte, from
;            here to the read's end
;
; A track's second revolution is now and then a byte longer or shorter than
; the first in a gap, and the copies stop there. At each of the MOVETRY values
; after a copy ends, a move of 1, -1, 2 and -2 is compared (tokmove), and the
; first of them with MOVELEN values the same is sent; a copy starts there.
;
; Then the marks: a byte of 1, then eight bytes' marks to a byte of the
; encoding, the first byte's in the top bit: 1 for a byte stored with its top
; bit set, 0 for one stored with it clear. Or a byte of 0, then the marks as
; runs (emruns), when they fit in RUNBUF: a read at 10 cycles marks few bytes
; outside the sync runs, and its runs take about a tenth of the bits. A read
; at 8 cycles marks about one byte in four at random, so a revolution's marks
; differ from the one before every few bytes, where its values don't; the
; marks apart from the values let the copies run on. Its runs are several
; times RUNBUF, so its marks are sent as bits with no runs built first.
;
; The build with CARD defined is version 28, for a machine whose language
; card is free. The program reports one (Program.s, lccheck), and the PC then
; loads this build. Its read is shorter, and the card's bank 2 has the stored
; turn: STPAGES pages of an earlier read of the position, each byte with its
; top bit set. The delay byte has two more bits: REQCMP to compare the read
; with the stored turn, and REQSTORE to store this read once it is sent,
; when it has a revolution. After the revolution's length, the encoding has
; the place in the stored turn of the read's first byte, low byte first,
; $FFFF for none (search). A byte's predecessor, for copies and moves, is the
; stored turn's byte at the place plus the byte's offset, on a page before
; evpage whose 256 predecessors are all in the stored turn; and from evpage
; on, the byte a revolution earlier, the move cleared to 0 there. A copy in
; the stored turn ends at its page's end.
;
; The card is read only in the search and the encoding, from LCRAM. Around
; each packet sent the ROM is selected (emitb), and it is selected when the
; request ends. The store writes the card with the ROM read (LCWRITE), so no
; vector is read from the card while it changes, and it writes the card's
; vectors with stubs that select the ROM and jump through the ROM's vector:
; a reset of a ][ Plus, whose card a reset doesn't change, goes through the
; stub to the ROM's reset and from there to the program's exitlink.
;
; The stored turn starts at $D100, not $D000. tokcopy's operands are a page
; below the predecessor, and an NMOS 6502 whose indexed read crosses a page
; first reads the same offset on the page before. With the turn at $D000 that
; read could be $CFFF, which switches off a slot card's $C800 ROM; from $D100
; the lowest address any compare reads is $D000.
; ---------------------------------------------------------------------------

; CMDCAPTURE and CMDCAPDATA are assigned ahead of this source by
; LinkProgram, from CassoLinkCodec::kCommands.
        ifdef CARD
CAPBUF     = $5C00              ; 52 pages, 13,312 bytes
CAPCODE    = $5710              ; the loop, a copy of up to 23 bytes for each page and an RTS, up to CAPBUF
DELAYMASK  = $1F                ; the delay byte's bits for the delay
        else
CAPBUF     = $5B00              ; 53 pages, 13,568 bytes
CAPCODE    = $5590              ; the loop, a copy of up to 23 bytes for each page and an RTS, up to CAPBUF
DELAYMASK  = $7F
        endif
CAPEND     = $9000
CAPPAGES   = (CAPEND - CAPBUF) / 256
RUNBUF     = CAPCODE            ; the marks as runs, over the loop once the read ends
RUNEND     = CAPBUF

; The range of revolution lengths for findrev, and its second sample's offset.
LMIN       = 4800
LMAX       = 7000
SAMPLE     = 1024
SAMPLEN    = 32

RUNMAX     = 129                ; the most bytes in a repeat or a copy
MOVETRY    = 32                 ; the values after a copy at which moves are compared
MOVELEN    = 12                 ; the values a move must match
CMARKMAX   = 16                 ; the longest marker
CMARK      = p_PAGEBUF          ; the marker, where sendpage's bytes go after the read
CFMAX      = 20000              ; the bytes cpfind reads before giving up, about 3 revolutions
CAPPAGE1   = CAPBUF / 256 + 1   ; the page after CAPBUF's first

        ifdef CARD
REQCMP     = $40                ; the delay byte's bit to compare with the stored turn
REQSTORE   = $20                ; and to store this read
STORED     = $D100              ; the stored turn, from the card's bank 2's second page
STPAGES    = 46
STLAST     = STORED + (STPAGES - 1) * 256 ; the last page of it
FINDAT     = 256                ; the read's bytes search finds in the stored turn
FINDLEN    = 32
CONFIRM    = 1280               ; and those that confirm the place
SCENDPG    = >(STORED + FINDAT + LMAX) + 1 ; the page search ends at
LCRAM      = $C080              ; the card's bank 2 read, not written
LCWRITE    = $C081              ; read twice: the ROM read, and bank 2 written
LCROM      = $C082              ; the ROM read, the card not written
        endif

        .org $5000
        ifdef CARD
        .byte 'C', 'M', 1, 28   ; capture for a language card, version 28
        else
        .byte 'C', 'M', 1, 27   ; capture, version 27
        endif
        .word PROGVER
        .word modend - $5000
        .word 0                 ; the CRC, which the PC fills in
        .byte 1
        .byte CMDCAPTURE
        .word capture

; Zero page the program doesn't use.
cpos     = $40                  ; the position
cpage    = $41                  ; capbuild's page
ctempl   = $42                  ; and $43: capbuild's copy of the loop
clen     = $44                  ; its length
ccmp     = $45                  ; the offset of its second read's address
csta     = $46                  ; the offset of its store's page
esrc     = $47                  ; and $48: the next byte to encode
epred    = $49                  ; and $4A: the byte a revolution before it
elen     = $4B                  ; and $4C: the revolution's length, or 0
emoves   = $4D                  ; the values left at which a move is compared
edelta   = $4E                  ; tokmove: the move being compared
emp      = $4F                  ; and $50: tokmove: etq moved by it
ecount   = $51                  ; the bytes in PAGEBUF not yet sent
esavy    = $52                  ; emitb: Y as it came
eseq     = $53                  ; the next packet's sequence number
ecap     = $54                  ; the most bytes a token can have here
en       = $55                  ; a token's count
etp      = $56                  ; and $57: a token's first byte
etq      = $58                  ; and $59: the byte a revolution before it
eyy      = $5A                  ; esrc's offset of the byte being encoded
ebyte    = $5B                  ; that byte
evalid   = $5C                  ; $80 once copies are allowed
evpage   = $5E                  ; the page copies are allowed from
eend     = $5F                  ; nonzero once every byte is given
csync    = $60                  ; the position to wait on, $FF for none
cmlen    = $61                  ; the marker's length
cfcnt    = $62                  ; and $63: the bytes cpfind may still read
cspun    = $64                  ; the drive whose motor ran before the request
crecal   = $65                  ; $80 when the arm is taken to track 0 first
cdelay   = $66                  ; the second read's delay: 0 for 8 cycles
cphase   = $5D                  ; cpphases: on or off
        ifdef CARD
creq     = $67                  ; the request's REQCMP and REQSTORE
ecsel    = $68                  ; LCRAM's offset after each packet: 0 for the card, 2 for the ROM
eplace   = $69                  ; and $6A: the read's place in the stored turn, $FFFF for none
ebase    = $6B                  ; incard: the low byte of the page's address
        endif

capture: lda #p_OPCAPT
        sta p_op
        lda p_PKTBUF
        sta p_plo
        lda p_PKTBUF+1
        sta p_phi
        lda p_PKTBUF+2
        sta p_drive
        lda p_PKTBUF+4          ; the second read's delay, and in its top
        and #$80                ; bit the arm taken to track 0 first
        sta crecal
        ifdef CARD
        lda p_PKTBUF+4
        and #REQCMP+REQSTORE
        sta creq
        endif
        lda p_PKTBUF+4
        and #DELAYMASK
        sta cdelay
        jsr cpdelay
        lda p_PKTBUF+3
        sta cpos
        and #3
        sta p_sector            ; the bar's quarter
        lda cpos
        lsr a
        lsr a
        sta p_track
        lda #0
        sta p_err
        sta p_misses
        sta p_index
        sta cphase              ; for cpstep
        lda p_drive             ; drive 1 or 2
        beq cpbaddrive
        cmp #3
        bcc cpdrive
cpbaddrive: lda #p_ERRDRIVE
cperr:  sta p_err
        jmp p_opdone
cpdrive: lda cpos
        cmp #140
        bcs cpbaddrive
        lda p_PKTBUF+5          ; the position to wait on and the marker
        sta csync
        lda p_PKTBUF+6
        cmp #CMARKMAX+1
        bcc cpmlen
        lda #CMARKMAX
cpmlen: sta cmlen
        ldy #0
cpmark: cpy cmlen
        beq cpshow
        lda p_PKTBUF+7,y
        sta CMARK,y
        iny
        bne cpmark
cpshow: jsr p_showop
        jsr capbuild
        lda p_spinning          ; whether the motor runs already
        sta cspun
        jsr p_motoron
        lda cspun               ; a read just after the motor starts would
        cmp p_drive             ; read the disk below speed, so it waits
        beq cpsafe              ; another 750 ms
        ldx #3
cpwait: lda #250
        jsr p_delayms
        dex
        bne cpwait
cpsafe: jsr cpknown
        jsr p_anynib            ; an empty drive, before the reads that wait
        bcc cpany               ; on its latch with no limit
        lda #p_ERRNOTFND
        bne cperr               ; always
cpany:  php                     ; no interrupt from here to the read's end:
        sei                     ; one costs bytes, and the wait's timing
        jsr p_slow
        lda csync
        cmp #$FF
        beq cpgo
        lsr a
        sta p_target
        jsr p_stepto
        jsr cpfind
        bcc cpgo
        plp
        lda #p_ERRNOTFND
        bne cperr               ; always
cpgo:   lda cpos
        lsr a
        sta p_target
        jsr cpstep
        lda cpos
        and #1
        beq cpread
        jsr cpquarter
cpread: ldx p_diskx
        lda p_Q6L,x
        lda p_Q7L,x
        ldy #0
        jsr CAPCODE
        jsr p_fast
        plp
        ldx p_diskx
        lda p_Q6H,x             ; the write-protect sense, as the program's
        lda p_Q7L,x             ; protected reads it: 1 in the Status's count
        asl a                   ; of sectors done when the disk is protected
        lda p_Q6L,x
        lda #0
        rol a
        sta p_index
        lda cpos                ; the quarter's two phases off
        and #1
        beq cpsend
        jsr cpoff
cpsend: jsr encode
        ifdef CARD
        jsr cpstore
        endif
        jmp p_opdone

; cpfind: the latch read until the cmlen bytes of CMARK pass in a row,
; returning with C clear right after the last; with C set after CFMAX bytes
; without them. From the read that finds a byte to the next poll is 26 cycles
; on each path, so the same byte is never read twice and the next is never
; missed.
cpfind: ldx p_diskx
        lda p_Q6L,x
        lda p_Q7L,x
        lda #<CFMAX
        sta cfcnt
        lda #>CFMAX
        sta cfcnt+1
        ldy #0
cfpoll: lda p_Q6L,x
        bpl cfpoll
        cmp CMARK,y
        bne cfmiss
        iny
        cpy cmlen
        beq cffound
        bne cfnext
cfmiss: ldy #0                  ; the byte may start the marker again
        cmp CMARK
        bne cfnext
        iny
cfnext: dec cfcnt
        bne cfpoll
        dec cfcnt+1
        bne cfpoll
        sec
        rts
cffound: clc
        rts

; cpknown: the arm taken to track 0 when the request has $80 in its delay, as
; a capture's first read has, or when its place is $FF, as after the program
; is loaded. A step from a wrong place in curhalf ends at the stop or on
; another track, and curhalf is then wrong too.
cpknown: ldx p_drive
        lda crecal
        bne ckzero
        lda p_curhalf-1,x
        cmp #$FF
        bne ckdone
ckzero: lda #80
        sta p_curhalf-1,x
        lda #0
        sta p_target
        jmp p_stepto
ckdone: rts

; cpquarter: the half track's phase and the next one's on, and a pause
; while the arm settles between them.
cpquarter: lda #p_PHASEON-p_PHASEOFF
        jsr cpphases
        lda #25
        jmp cpms

; cpstep: the step from the marker's track to the read's, a half track at a
; time as the program's stepto, with every cycle counted. It is part of the
; time from the marker to the read, which the PC has as constants
; (CassoLinkCapture's s_kSelfSyncCycles and s_kSyncCycles), so it takes the
; same time at 1 MHz on every Apple and in every build: 25,636 cycles with no
; half track to go, and 12,353 more for each one up. The program's delayms
; isn't exact enough: its time changes with the machine and the program. No
; branch from here to cpphase's end may cross a page. cphase is 0 here and
; after each step. A unit test counts the cycles.
cpstep: ldx p_drive
        lda p_curhalf-1,x
        cmp p_target
        beq csthere
        pha                     ; the phase that is on
        bcc csup
        sbc #1                  ; the carry is set
        bcs csmove              ; always
csup:   adc #1
csmove: sta p_curhalf-1,x
        inc cphase              ; on
        jsr cpphase
        nop
        ldy #196                ; 33 cycles less than cpms, for the code around it
        lda #12
        jsr cminner
        dec cphase              ; off
        pla
        jsr cpphase
        bcc cpstep              ; always, as cpphase's ASL clears it
csthere: lda #25
        jsr cpms
        lda p_curhalf-1,x
        bcs cpphase             ; always, as cpms ends with it set

; cpms: A times 1,023 cycles. X isn't used.
cpms:   ldy #203
cminner: dey
        bne cminner
        sec
        sbc #1
        bne cpms
        rts

; cpoff: both of the quarter's phases off, the upper one first. The arm then
; ends on or just above the half track in curhalf, and the next step down
; pulls it from there. With the lower one off first, the arm can go on to the
; half track above, and the next step down is then two half tracks away, which
; pulls neither way.
cpoff:  lda #0

; cpphases: the phase of the half track above and then the half track's, each
; at PHASEOFF plus A: off for 0, on for PHASEON less PHASEOFF.
cpphases: sta cphase
        ldx p_drive
        lda p_curhalf-1,x
        clc
        adc #1
        jsr cpphase
        ldx p_drive
        lda p_curhalf-1,x
cpphase: and #3
        asl a
        ora p_diskx
        ora cphase
        tax
        lda p_PHASEOFF,x
        rts
cphasend:

; cpdelay: the copy of the loop for the delay in A into ctempl, clen, ccmp
; and csta: 0 for 8 cycles, 1 for 12, 2 for 10 and 3 for 11. The copy for 12
; has three NOPs before its second read; for 10 the first is a BIT with the
; other two as its address, and for 11 the second is a BIT of the third's
; place in the zero page, so the three bytes take 4 cycles or 5.
cpdelay: tax
        beq cpdset
        lda cdpad0-1,x
        sta cpad12
        lda cdpad1-1,x
        sta cpad12+1
        ldx #5
cpdset: ldy #4                  ; a record is csta's value first, ctempl's last
cpdrec: lda cdrec,x
        sta ctempl,y
        inx
        dey
        bpl cpdrec
        rts

cdrec:  .byte sta8+2-copy8, cmp8+1-copy8, copy8end-copy8, >copy8, <copy8
        .byte sta12+2-copy12, cmp12+1-copy12, copy12end-copy12, >copy12, <copy12
cdpad0: .byte $EA, $2C, $EA     ; 12, 10 and 11 cycles
cdpad1: .byte $EA, $EA, $24

; capbuild: the loop's copy for each page at CAPCODE, each storing to its
; page, then an RTS. The latch's address is the slot's. A branch taken to
; another page of memory takes a cycle more, and a copy across two pages
; has up to two of them in each byte's loop: at 12 cycles that is 33 cycles
; a byte against the disk's 32, and the read misses bytes all through that
; copy's page of CAPBUF. So a copy that would end in the page's last two
; bytes or past them starts at the next page instead, after a JMP there.
; The two bytes are the room for a JMP or the RTS after the copy, and they
; put the address after the copy's last branch in the copy's page.
capbuild: lda #<CAPCODE
        sta p_ptr
        lda #>CAPCODE
        sta p_ptr+1
        lda #>CAPBUF
        sta cpage
cbpage: lda p_ptr
        clc
        adc clen
        bcs cbskip
        cmp #254
        bcc cbfits
cbskip: ldy #0
        lda #$4C                ; JMP
        sta (p_ptr),y
        iny
        lda #0
        sta (p_ptr),y
        iny
        lda p_ptr+1
        clc
        adc #1
        sta (p_ptr),y
        sta p_ptr+1
        lda #0
        sta p_ptr
cbfits: ldy #0
cbbyte: lda (ctempl),y
        sta (p_ptr),y
        iny
        cpy clen
        bne cbbyte
        ldy #1                  ; the latch's address in the slot, twice
        lda p_diskx
        clc
        adc #<p_Q6L
        sta (p_ptr),y
        ldy ccmp
        sta (p_ptr),y
        ldy csta                ; the page this copy stores to
        lda cpage
        sta (p_ptr),y
        lda p_ptr
        clc
        adc clen
        sta p_ptr
        bcc cbnext
        inc p_ptr+1
cbnext: inc cpage
        lda cpage
        cmp #>CAPEND
        bne cbpage
        ldy #0
        lda #$60                ; RTS
        sta (p_ptr),y
        rts

; The loop, with the second read 8 cycles after the first: the BPL not
; taken, a NOP and the CMP's four. The marked and unmarked paths after the
; second read are kept the same length, 5 cycles each, so a read's next
; poll is the same time after a byte either way. With paths of different
; lengths, a mark shifts the poll against the next bytes and the reads of a
; track catch a byte at the same moment, instead of at moments spread over
; the poll.
copy8:
cpoll8: lda $C000               ; patched: the slot's latch
        bpl cpoll8
        nop
cmp8:   cmp $C000               ; patched: the slot's latch
        beq cmark8              ; marked: 3 and 2 for the AND, as long as not marked
        bne cplain8             ; not marked: 2 and 3 for the BNE, as long as marked
cmark8: and #$7F                ; zero bits followed it
cplain8:
sta8:   sta CAPBUF,y            ; patched: the copy's page
        iny
        bne cpoll8
copy8end:

; And 12 cycles after it, with three NOPs. From the read that finds a byte
; to the next poll is 27 cycles, under the 32 of the next byte. The marked
; and unmarked paths are kept the same length, as in the loop for 8 cycles.
copy12:
cpoll12: lda $C000              ; patched: the slot's latch
        bpl cpoll12
cpad12: nop                     ; patched: the delay's three bytes (cpdelay)
        nop
        nop
cmp12:  cmp $C000               ; patched: the slot's latch
        beq cmark12             ; marked: 3 and 2 for the AND, as long as not marked
        bne cplain12            ; not marked: 2 and 3 for the BNE, as long as marked
cmark12: and #$7F               ; zero bits followed it
cplain12:
sta12:  sta CAPBUF,y            ; patched: the copy's page
        iny
        bne cpoll12
copy12end:

; encode: CAPBUF's bytes in the encoding above: at each byte, a copy of
; the revolution before when the next 3 values match it, else a move
; (tokmove) at the first MOVETRY values after a copy, else a repeat when
; the next 3 values are the same, else the value as it is; then the marks
; (emarks). Values are compared with the top bit shifted out, or set. Copies
; start only from the page after the one with the first byte a revolution in,
; so the check costs a BIT. The encoding is sent a page at a time (emitb).
encode: lda #0
        sta ecount
        sta eseq
        sta evalid
        sta eend
        sta emoves
        jsr findrev
        lda elen
        jsr emitb
        lda elen+1
        jsr emitb
        ifdef CARD
        jsr search
        lda eplace
        jsr emitb
        lda eplace+1
        jsr emitb
        endif
        lda #$FF                ; no copies without a revolution
        sta evpage
        lda elen
        ora elen+1
        beq ensrc
        lda elen+1
        clc
        adc #CAPPAGE1
        sta evpage
ensrc:  lda #<CAPBUF
        sta esrc
        sec
        sbc elen
        sta epred
        lda #>CAPBUF
        sta esrc+1
        sbc elen+1
        sta epred+1
        ifdef CARD
        lda eplace              ; before evpage, the stored turn's byte at the place
        clc
        adc #<STORED
        sta epred
        lda eplace+1
        adc #>STORED
        sta epred+1
        jsr cardok
        endif
        ldy #0
enloop: bit evalid
        bpl enrun
        lda (esrc),y            ; a copy may start here
        eor (epred),y
        asl a
        bne enmove
        sty eyy
        jsr tokcopy
        bcs ennext
        ldy eyy
enmove: lda emoves              ; a move may start here, MOVETRY values after a copy
        beq enrun
        dec emoves
        sty eyy
        jsr tokmove
        ldy eyy
        bcs enloop              ; and a copy then starts here
enrun:  sty eyy                ; a repeat may start here; at a page's end
        lda (esrc),y            ; the check is skipped
        ora #$80
        sta ebyte
        iny
        beq enlit
        lda (esrc),y
        ora #$80
        cmp ebyte
        bne enlit
        iny
        beq enlit
        lda (esrc),y
        ora #$80
        cmp ebyte
        bne enlit
        ldy eyy
        jsr tokrun
        bcs ennext
enlit:  ldy eyy
        lda ebyte               ; the value as it is
        jsr emitb
        iny
        bne enloop
        jsr newpage
        beq envals
        jmp enloop
ennext: lda eend
        beq enloop
envals: jsr emarks
enpad:  lda ecount              ; zeros to the end of the last packet
        beq endone
        lda #0
        jsr emitb
        jmp enpad
endone:
        ifdef CARD
        bit LCROM
        endif
        rts

; tokcopy: from esrc+eyy, a copy token when 3 or more values match those a
; revolution before, returning with C set and Y past them; else C clear.
; The loop's operands are etp and etq less 256 less ecap, and Y counts from
; 256 less ecap to 0, so the loop ends at ecap values with no compare: 17
; cycles a value, and one more for each operand past a page from its base.
tokcopy:
        ifdef CARD
        jsr setcopy
        else
        jsr setptrs
        endif
        lda etp
        clc
        adc ecap
        sta tcsrc+1
        lda etp+1
        adc #$FF
        sta tcsrc+2
        lda etq
        clc
        adc ecap
        sta tcprd+1
        lda etq+1
        adc #$FF
        sta tcprd+2
        lda #0
        sec
        sbc ecap
        tay
tcsrc:  lda $FFFF,y             ; patched: etp less 256 less ecap
tcprd:  eor $FFFF,y             ; patched: etq less 256 less ecap
        asl a
        bne tcend
        iny
        bne tcsrc
tcend:  tya                     ; the values matched: Y plus ecap, less 256
        clc
        adc ecap
        cmp #3
        bcc tcnone
        sta en
        lda #0
        jsr emitb
        lda en
        sec
        sbc #2
        jsr emitb
        lda #MOVETRY            ; moves compared again after this copy
        sta emoves
        jmp advance
tcnone: clc
        rts

; tokmove: from esrc+eyy, a move token for the first of 1, -1, 2 and -2
; by which the predecessor moved matches the next MOVELEN values, staying at
; or above CAPBUF and below the byte; epred moved by it, returning with C
; set; else C clear. No move is compared where fewer than MOVELEN values are
; left on the read's last page.
tokmove:
        ifdef CARD
        jsr setcopy
        else
        jsr setptrs
        endif
        lda ecap
        cmp #MOVELEN
        bcc tmnone
        ldx #0
tmtry:  lda tmdist,x
        sta edelta
        clc
        adc etq
        sta emp
        lda #0
        bit edelta
        bpl tmhigh
        lda #$FF                ; a move back
tmhigh: adc etq+1
        sta emp+1
        ifdef CARD
        ldy esrc+1              ; before evpage, a move in the stored turn
        cpy evpage
        bcs tmread
        jsr tmcard
        bcs tmnext
        bcc tmcmp0              ; always
tmread:
        endif
        cmp #>CAPBUF
        bcc tmnext
        lda emp                 ; and below the byte
        cmp etp
        lda emp+1
        sbc etp+1
        bcs tmnext
tmcmp0: ldy #MOVELEN-1
tmcmp:  lda (etp),y
        eor (emp),y
        asl a
        bne tmnext
        dey
        bpl tmcmp
        lda #0
        jsr emitb
        lda #0
        jsr emitb
        lda edelta
        jsr emitb
        lda edelta
        clc
        adc epred
        sta epred
        lda #0
        bit edelta
        bpl tmpred
        lda #$FF
tmpred: adc epred+1
        sta epred+1
        sec
        rts
tmnext: inx
        cpx #4
        bne tmtry
tmnone: clc
        rts

tmdist: .byte 1, $FF, 2, $FE    ; the moves, in the order compared

; tokrun: from esrc+eyy, a repeat token when 3 or more values are ebyte,
; returning with C set and Y past them; else C clear.
tokrun: jsr setptrs
        ldy #1
trloop: cpy ecap
        beq trend
        lda (etp),y
        ora #$80
        cmp ebyte
        bne trend
        iny
        bne trloop
trend:  cpy #3
        bcc trnone
        sty en
        lda #0
        jsr emitb
        lda en
        sec
        sbc #3
        ora #$80
        jsr emitb
        lda ebyte
        jsr emitb
        jmp advance
trnone: clc
        rts

; setptrs: etp at esrc+eyy, etq at epred+eyy, and ecap the most a token can
; have here: RUNMAX, or the bytes left.
setptrs: lda esrc
        clc
        adc eyy
        sta etp
        lda esrc+1
        adc #0
        sta etp+1
        lda epred
        clc
        adc eyy
        sta etq
        lda epred+1
        adc #0
        sta etq+1
        lda esrc+1
        cmp #>CAPEND-1
        bcc spmax
        lda #0                  ; the last page: 256 less eyy
        sec
        sbc eyy
        beq spmax
        cmp #RUNMAX
        bcc spset
spmax:  lda #RUNMAX
spset:  sta ecap
        rts

; advance: Y at eyy plus en, onto the next page when it passes one,
; returning with C set.
advance: lda eyy
        clc
        adc en
        tay
        bcc avdone
        jsr newpage
        bne avdone
        lda #1
        sta eend
avdone: sec
        rts

; newpage: esrc and epred on a page, copies allowed from evpage, and Z set
; at CAPEND. Only A is changed. In the card's build, a page before evpage
; allows copies when its predecessors are in the stored turn (cardok), and
; at evpage epred is the byte a revolution earlier, with no move.
newpage: inc esrc+1
        inc epred+1
        lda esrc+1
        cmp evpage
        ifdef CARD
        bcc npcard
        bne npread
        lda #0                  ; esrc less elen
        sec
        sbc elen
        sta epred
        lda esrc+1
        sbc elen+1
        sta epred+1
npread: lda #$80
        sta evalid
        bne npend               ; always
npcard: jsr cardok
        else
        bcc npend
        lda #$80
        sta evalid
        endif
npend:  lda esrc+1
        cmp #>CAPEND
        rts

        ifdef CARD
; setcopy: setptrs, and before evpage, ecap no more than the bytes left on
; the page, so a copy or a move in the stored turn ends on its page.
setcopy: jsr setptrs
        lda esrc+1
        cmp evpage
        bcs scpdone
        lda #0                  ; 256 less eyy
        sec
        sbc eyy
        beq scpdone
        cmp ecap
        bcs scpdone
        sta ecap
scpdone: rts

; cardok: evalid $80 when the read has a place in the stored turn and the
; page at epred is in it, else 0. Only A is changed.
cardok: lda #0
        sta evalid
        lda eplace+1
        cmp #$FF
        beq ckout
        lda epred
        sta ebase
        lda epred+1
        jsr incard
        bcs ckout
        lda #$80
        sta evalid
ckout:  rts

; tmcard: C clear when the page at epred moved by edelta is in the stored
; turn (incard).
tmcard: lda edelta
        clc
        adc epred
        sta ebase
        lda #0
        bit edelta
        bpl tmcup
        lda #$FF
tmcup:  adc epred+1

; incard: C clear when the 256 bytes from A, the high byte, and ebase, the
; low byte, are in the stored turn: the address from STORED to STLAST.
incard: cmp #>STORED
        bcc icout
        cmp #>STLAST
        bcc icin
        bne icout
        lda ebase
        bne icout
icin:   clc
        rts
icout:  sec
        rts

; search: in eplace, the place in the stored turn of CAPBUF's first byte,
; when the request has REQCMP: the first place from FINDAT on at which the
; stored turn has the read's FINDLEN bytes at FINDAT, and those at CONFIRM
; as well, top bits ignored; $FFFF for none, or without REQCMP. With a
; place, the card is read from here to the encoding's end, and ecsel selects
; it again after each packet; else the ROM. A wrong place makes the encoding
; longer, not wrong.
search: lda #$FF
        sta eplace
        sta eplace+1
        ldx #LCROM-LCRAM
        bit creq
        bvc scdone
        bit LCRAM
        lda #<(STORED+FINDAT)
        sta etp
        lda #>(STORED+FINDAT)
        sta etp+1
        lda CAPBUF+FINDAT
        ora #$80
        sta ebyte
        ldy #0
scloop: lda (etp),y
        cmp ebyte
        beq scfirst
scnext: inc etp
        bne scloop
        inc etp+1
        lda etp+1
        cmp #SCENDPG
        bne scloop
        beq scdone              ; always
scfirst: ldy #FINDLEN-1         ; the first byte matches: the others
sc1:    lda CAPBUF+FINDAT,y
        ora #$80
        cmp (etp),y
        bne scmiss
        dey
        bne sc1
        lda etp                 ; and those at CONFIRM
        sta emp
        lda etp+1
        clc
        adc #>(CONFIRM-FINDAT)
        sta emp+1
        ldy #FINDLEN-1
sc2:    lda CAPBUF+CONFIRM,y
        ora #$80
        cmp (emp),y
        bne scmiss
        dey
        bpl sc2
        lda etp                 ; the place: etp less STORED less FINDAT
        sec
        sbc #<(STORED+FINDAT)
        sta eplace
        lda etp+1
        sbc #>(STORED+FINDAT)
        sta eplace+1
        ldx #0
scdone: stx ecsel
        lda LCRAM,x
        rts
scmiss: ldy #0
        beq scnext              ; always

; cpstore: CAPBUF's first STPAGES pages, each byte with its top bit set, as
; the stored turn, when the request has REQSTORE and the read a revolution;
; then the card's vectors, the stubs' addresses. The card is written with
; the ROM read, so no vector is read from the card while it changes. The ROM
; is selected at the end.
cpstore: lda creq
        and #REQSTORE
        beq csdone
        lda elen
        ora elen+1
        beq csdone
        bit LCWRITE
        bit LCWRITE
        lda #<CAPBUF
        sta etp
        lda #>CAPBUF
        sta etp+1
        lda #<STORED
        sta emp
        lda #>STORED
        sta emp+1
        ldx #STPAGES
        ldy #0
csloop: lda (etp),y
        ora #$80
        sta (emp),y
        iny
        bne csloop
        inc etp+1
        inc emp+1
        dex
        bne csloop
        ldx #5
csvec:  lda cvecs,x
        sta $FFFA,x
        dex
        bpl csvec
csdone: bit LCROM
        rts

; The card's vectors: each selects the ROM and jumps through the ROM's.
cnmi:   bit LCROM
        jmp ($FFFA)
creset: bit LCROM
        jmp ($FFFC)
cirq:   bit LCROM
        jmp ($FFFE)
cvecs:  .word cnmi, creset, cirq
        endif

; emarks: CAPBUF's marks, as runs (emruns) when they fit in RUNBUF, after a
; byte of 0, or else eight to a byte (embits), after a byte of 1. The runs
; that fit are shorter than the bits. For a read at 8 cycles the runs
; aren't built: they never fit, and building them takes a quarter second.
emarks: sec
        lda cdelay
        beq emkind
        jsr emruns
emkind: lda #0
        rol a                   ; 1 when the runs don't fit
        pha
        jsr emitb
        pla
        bne embits
        lda #<RUNBUF
        sta etp
        lda #>RUNBUF
        sta etp+1
        ldy #0
emsend: lda etp                 ; RUNBUF's bytes up to etq
        cmp etq
        bne emnext
        lda etp+1
        cmp etq+1
        beq emdone
emnext: lda (etp),y
        jsr emitb
        inc etp
        bne emsend
        inc etp+1
        bne emsend              ; always
emdone: rts

; embits: CAPBUF's marks, each byte's top bit shifted into ebyte, eight to a
; byte of the encoding. A page is a whole number of eights, so a byte of
; marks never spans two pages. emitb uses X, which is set again for each.
embits: jsr atcap
emloop: ldx #8
embit:  lda (esrc),y
        asl a
        rol ebyte
        iny
        dex
        bne embit
        lda ebyte
        jsr emitb
        tya
        bne emloop
        jsr newpage
        bne emloop
        rts

; emruns: CAPBUF's marks as runs, from RUNBUF to etq, returning with C clear;
; with C set when they don't fit. A byte of 0 to 254 is a run of that
; many bytes, and the next run is of the other kind; 255 is a run of 255, and
; the next run is of the same kind. The first run is of bytes stored with
; their top bit set. The loop takes 16 cycles for a byte of a run.
emruns: lda #<RUNBUF
        sta etq
        lda #>RUNBUF
        sta etq+1
        lda #$10                ; BPL: the first run is of unmarked bytes
        sta erbr
        jsr atcap
        ldx #255                ; 255 less the run's length so far
erloop: lda (esrc),y
erbr:   bpl erflip              ; patched: BPL in a run of unmarked bytes, BMI in a marked one
        dex
        beq erfull
ernext: iny
        bne erloop
        jsr newpage
        bne erloop
        txa                     ; the last run
        eor #$FF
        jmp erput
erfull: lda #255
        jsr erput
        bcs erdone
        ldx #255
        bne ernext              ; always
erflip: txa                     ; the run's length
        eor #$FF
        jsr erput
        bcs erdone
        lda erbr                ; the other kind: BPL and BMI differ in bit 5
        eor #$20
        sta erbr
        ldx #255
        bne erloop              ; always
erdone: rts

; erput: A at etq, and etq moved on, returning with C clear; with C set
; and A not stored when RUNBUF is full. X is changed.
erput:  ldx etq+1
        cpx #>RUNEND
        bcs epfull
        ldx #0
        sta (etq,x)
        inc etq
        bne epdone
        inc etq+1
epdone: clc
epfull: rts

; atcap: esrc at CAPBUF, and Y 0.
atcap:  lda #<CAPBUF
        sta esrc
        lda #>CAPBUF
        sta esrc+1
        ldy #0
        rts
; findrev: in elen, the first length from LMIN to LMAX at which CAPBUF's
; first SAMPLEN bytes repeat, and those from SAMPLE too, with the marks
; ignored; 0 when none does. A wrong length makes the encoding longer, not
; wrong.
findrev: lda #<LMIN
        sta elen
        lda #>LMIN
        sta elen+1
frloop: lda elen                ; CAPBUF is on a page's start
        sta etp
        lda #>CAPBUF
        clc
        adc elen+1
        sta etp+1
        ldy #0
fr1:    lda CAPBUF,y
        eor (etp),y
        and #$7F
        bne frnext
        iny
        cpy #SAMPLEN
        bne fr1
        lda etp+1
        clc
        adc #>SAMPLE
        sta etp+1
        ldy #0
fr2:    lda CAPBUF+SAMPLE,y
        eor (etp),y
        and #$7F
        bne frnext
        iny
        cpy #SAMPLEN
        bne fr2
        rts
frnext: inc elen
        bne fr3
        inc elen+1
fr3:    lda elen
        cmp #<(LMAX+1)
        bne frloop
        lda elen+1
        cmp #>(LMAX+1)
        bne frloop
        lda #0
        sta elen
        sta elen+1
        rts

; emitb: A as the encoding's next byte, in the program's PAGEBUF; once it
; has 256, they are sent as a Capture data packet, at the line's rate, by
; the program's sendpage. Y is saved; X is changed. In the card's build, the
; ROM is selected for sendpage, and ecsel's selection after it.
emitb:  ldx ecount
        sta p_PAGEBUF,x
        inx
        stx ecount
        bne ebdone
        sty esavy
        ifdef CARD
        bit LCROM
        endif
        lda #CMDCAPDATA
        ldx eseq
        jsr p_sendpage
        ifdef CARD
        ldx ecsel
        lda LCRAM,x
        endif
        inc eseq
        ldy esavy
ebdone: rts

modend:
