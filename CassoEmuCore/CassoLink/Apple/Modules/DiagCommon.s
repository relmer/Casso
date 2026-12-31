; ---------------------------------------------------------------------------
; DiagCommon: the code every diagnostics module has, DriveTest.s, StepTest.s
; and DiskScan.s, each of which includes it after its command table. A module
; that includes it sets DTRESPAGES, the results area's pages, before its
; .org, and has the results area at dtarea, on a page's start. It also has
; ckgo, which runs the writing command a disk check's go-ahead specifies,
; and after its bytes the buffers of a track's reads and writes: DTSTRM, 27
; pages; DTRTAB, the read table, a page; and DTTGT, 342 bytes.
;
; The disk check (ckrun) is here, with the track reads and the write it
; uses, so each module that has a writing command answers CMDDTCHECK, and
; the go-ahead reaches a writing command in the module that checked.
;
; Each test writes what it finds to the results area, after the module's
; code, and sends it to the PC through dtsend alone. dtsend returns at once
; whether or not the PC is there, so a test goes on to its end when the link
; drops, and the PC requests the results area again when it connects.
;
; The results area, DTRESPAGES pages, zeros when the module is loaded:
;
;    0      the test: 0 none yet, 1 speed, 2 format and verify, 3 the
;           quarter-track scan, 4 disk check, 5 stepper test, 6 alignment,
;           7 sector scan
;    1      its status: 0 running, 1 complete, 2 canceled,
;           3 write-protected, 4 no disk, 5 no drive, 6 not supported,
;           7 not checked: a command that writes arrived without a disk
;           check and its go-ahead, and wrote nothing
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
;
; A command a module lists but doesn't run yet ends with status 6 through
; dtnotsup, and a Status with the error ERRLINK.
;
; A command that writes to the disk runs only after a disk check and the
; PC's go-ahead: the check ends in dtawait, whose
; go-ahead packet has the writing command, and the command calls dtguard
; before anything else. dtarmed is set in one place, dtawait, just before
; the command runs, and cleared by dtguard, by each test's start (dtbegin
; and dtopen) and end (dtend), and by the module's load, since it is 0 in
; the module's bytes. dtguard also requires the request's drive to be the
; drive checked and its motor to be on since dtawait. A writing command whose
; request has a disk ID also runs when the disk's ID sector has the same ID
; (dtguardid, dtidchk), which a format of the same run wrote; that sets no
; flag, and lets only the request with the ID run. Any other writing command
; ends with status 7 and a Status with the error ERRPROTECT, and writes
; nothing.
;
; The ID sector is physical sector DTIDSEC of track 0, the second half of
; ProDOS block 1, which ProDOS on an Apple II doesn't read and a DOS 3.3 data
; disk doesn't use. Its bytes are the signature dtidsig, DTSIGLEN bytes, then
; the ID, DTIDLEN bytes, then zeros.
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

; A test's status.
DTRUN      = 0
DTOK       = 1
DTCANCELED = 2
DTPROT     = 3
DTNODISK   = 4
DTNODRIVE  = 5
DTNOTSUP   = 6
DTNOCHECK  = 7

; dtctl: the controller found.
CTLNONE    = 0
CTLDISK2   = 1
CTLIWM     = 2

DTSPINUP   = 3                  ; and the 250 ms waits for the disk's speed after it
DTPKTMAX   = 72                 ; the longest payload dtsend sends: the disk check's reply is 71 bytes

; dtawait's polls: about 45 cycles each on a serial card, DTWAITHI * 65,536
; of them, about 60 seconds at 1.02 MHz.
DTWAITHI   = 21

; The disk check (ckrun), and the reads and writes of a track.
DSANYHI    = 32                 ; dsany's wait: 32 rounds of 256 polls, about 0.1 seconds
VTRACKS    = 35                 ; the tracks of a disk
VREADLIM   = 52                 ; vread's nibbles, in 256s: 13,312, about 2 revolutions
VDATALIM   = 32                 ; the nibbles after an address field that the data field must start within
SECSPAN    = 344                ; a sector's raw nibbles in DTSTRM, 343 rounded up
CKFLAGWP   = 1                  ; the flags byte's bit for a write-protected disk
CKLIM      = 25                 ; ckcount's nibbles, in 256s: 6,400, about a revolution at 300 RPM
CKTRKS     = 5                  ; the tracks read as sectors, in cktrks
CKREPLY    = 1 + 2 * VTRACKS    ; CMDDTCHECKR's payload: the flags, then two counts a track

; The disk ID sector.
DTIDSEC    = 6                  ; its physical sector on track 0
DTSIGLEN   = 8                  ; the signature's bytes, at its start
DTIDLEN    = 16                 ; the ID's bytes, after the signature

; Zero page the program doesn't use.
dtptr    = $50                  ; and $51: a page of the results area, or a slot's page
dstl     = $5B                  ; dsany: its wait, low byte
dsth     = $5C                  ; and high byte
vp       = $5D                  ; and $5E: a write's stream, a sector's raw nibbles, or results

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
;
; dtopen is the same start without the results area cleared or its test,
; pass, and pattern set, for the disk check, so a format and verify's counts
; remain for its next pass.
dtbegin: pha
        php
        pla
        sta dtpsave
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
        lda #1
        sta dtarea+DTPASS
        jmp dbdrv
dtopen: php
        pla
        sta dtpsave
dbdrv:  lda #0
        sta dtarmed
        lda #p_OPIDLE
        sta p_op
        lda #0
        sta p_index
        sta p_wpbit
        sta p_saw13
        sta p_saw16
        lda p_PKTBUF
        and #$7F
        sta dtarea+DTDRIVE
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

; dtend: a test's end, with its status in A. dtarmed is cleared, the motor
; is turned off, the processor status dtbegin saved put back, the last
; packet's send finished (dtsettle), and the Status sent, with the error for
; the status from dterrs and the count the test left in the program's index.
; The stack is emptied, as the program's cancel empties it, since a test can
; end from inside a routine.
dtend:  sta dtarea+DTSTATUS
        ldx #$FF
        txs
        tax
        lda #0
        sta dtarmed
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
; canceled; write-protected; no address field; no drive; for a command not
; run yet, ERRLINK; and for a writing command with no disk check,
; ERRPROTECT, as for a disk the drive won't write.
dterrs: .byte p_ERRNONE, p_ERRNONE, p_ERRNONE, p_ERRPROTECT, p_ERRNOTFND, p_ERRDRIVE, p_ERRLINK, p_ERRPROTECT

; dtguard: C clear when a command that writes may run: a disk check and its
; go-ahead set dtarmed (dtawait) to the request's drive, 1 or 2, and that
; drive's motor is still on (p_spinning, which the program's motoroff sets
; to 0 and its motoron to the drive it starts). dtarmed is cleared either
; way, so each check and go-ahead arm one writing command. With C set, the
; caller ends with status 7 before anything is written.
dtguard: lda p_PKTBUF
        and #$7F
        beq dgno                ; drive 0 is no drive, and dtarmed's 0
        cmp dtarmed
        bne dgno
        cmp p_spinning
        bne dgno
        lda #0
        sta dtarmed
        clc
        rts
dgno:   lda #0
        sta dtarmed
        sec
        rts

; dtguardid: dtguard, with the request's disk ID at offset X: C clear when
; dtguard lets the command run, or when it doesn't and dtidchk finds the
; same ID on the disk.
dtguardid: stx dtidoff
        jsr dtguard
        bcs dtidchk
        rts

; dtidchk: C clear when the request has DTIDLEN bytes at dtidoff, not all
; zeros, and sector DTIDSEC of track 0 on the request's drive reads, decodes
; (ckdec), and has the signature and then those bytes. C is set for anything
; else. Nothing is written. The drive is set up as dtopen sets it, which
; ends the test with status 5 for no drive, the motor is turned on, and the
; arm moved to track 0.
dtidchk: lda dtidoff
        clc
        adc #DTIDLEN
        bcs dinone
        cmp p_lenlo
        beq diwhole             ; the ID ends at the request's end
        bcs dinone              ; past it
diwhole: ldx dtidoff
        ldy #DTIDLEN
        lda #0
dizero: ora p_PKTBUF,x
        inx
        dey
        bne dizero
        cmp #0
        beq dinone              ; no ID
        jsr dtopen
        jsr vrtab
        jsr vsinit
        jsr p_motoron
        lda #0
        jsr vseek
        lda #0
        jsr vread
        lda #DTIDSEC
        sta vsec
        tay
        lda vstate,y
        cmp #2
        bne dinone              ; its data field wasn't read
        jsr ckdec
        bcs dinone
        ldx #DTSIGLEN-1
disig:  lda p_PAGEBUF,x
        cmp dtidsig,x
        bne dinone
        dex
        bpl disig
        ldx dtidoff
        ldy #0
diid:   lda p_PKTBUF,x
        cmp p_PAGEBUF+DTSIGLEN,y
        bne dinone
        inx
        iny
        cpy #DTIDLEN
        bne diid
        clc
        rts
dinone: sec
        rts

; dtawait: a disk check's wait, motor off, for the PC's go-ahead: the link
; polled as dtpoll polls it, DTWAITHI * 65,536 times, about 60 seconds on a
; serial card. The go-ahead is the packet CMDDTGO, whose payload is a
; writing command and then its request. With it, the request is moved to the
; start of p_PKTBUF, where the command's code reads it, p_lenlo is set to the
; request's length, as for a request sent alone, dtarmed is set to the
; drive checked, the motor is turned on and brought up to speed, and the
; command returns in A. The keepalive byte, CMDDTACK,
; starts the wait again, so the PC keeps the Apple waiting while the user
; decides. A byte other than a packet's first or the keepalive, a damaged packet, a packet other than CMDDTGO, one with no command,
; or the end of the wait ends the test with status 2 through dtend.
;
; While the drive was read, the 6551 had room for only one byte, so a Cancel
; sent then is its first byte alone, which ends the wait here.
dtawait: jsr p_motoroff
        lda #0
dawagain: sta dtwl
        sta dtwm
        lda #DTWAITHI
        sta dtwh
dawpoll: jsr dtpoll             ; 33 on a serial card, its JSR included
        bcs dawbyte             ; 2
        dec dtwl                ; 6
        bne dawpoll             ; 3: about 45 a poll
        dec dtwm
        bne dawpoll
        dec dtwh
        bne dawpoll
dawstop: lda #DTCANCELED
        jmp dtend
dawbyte: cmp #CMDDTACK
        bne dawpkt
        lda #0
        beq dawagain            ; always
dawpkt: cmp #$C1                ; a packet's first byte
        bne dawstop
        jsr p_gestart           ; the rest of its envelope, as getenvt reads it
        bcs dawstop
        cmp #CMDDTGO
        bne dawstop
        jsr p_getpayload
        bcs dawstop
        lda p_lenlo
        beq dawstop             ; no command
        lda p_PKTBUF
        sta dtgocmd
        ldx #0
dawmove: lda p_PKTBUF+1,x
        sta p_PKTBUF,x
        inx
        cpx p_lenlo
        bne dawmove
        dec p_lenlo             ; the request without the command
        jsr p_motoron
        ldx #DTSPINUP           ; another 750 ms for the disk's speed
dawspin: lda #250
        jsr p_delayms
        dex
        bne dawspin
        lda p_drive
        sta dtarmed
        lda dtgocmd
        rts

; dtrow: the screen's row for the drive's bar cleared, for a test's status line.
; Y is 0. A drive other than 1 or 2 has no row, and C is set.
dtrow:  ldx p_drive
        dex
        cpx #2
        bcs dtrdone
        lda #0
        sta p_barcells          ; no inverse text
        lda p_barrowhi,x
        pha
        lda p_barrowlo,x
        tax
        pla
        jsr p_fullrow
        clc
dtrdone: rts

; dtsay: the message at offset X of dtmsgs as the status line. C is set when
; the drive has no row.
dtsay:  stx dtshown
        jsr dtrow
        bcs dtrdone
dsychar: ldx dtshown
        lda dtmsgs,x
        beq dsyend
        jsr p_putch
        inc dtshown
        bne dsychar             ; always
dsyend: clc
        rts

; dttrack: the status line for track A.
dttrack: asl a
        asl a

; dtquart: the status line for quarter-track position A: TRACK, the track, and
; .25, .50 or .75 between two whole tracks. Drawing it takes a few thousandths
; of a second, so a test draws it only where it sends to the PC or moves the
; arm. The program's scr, tmp and tmp2 are overwritten, and A, X and Y.
dtquart: sta dtshowq
        ldx #DTMTRACK
        jsr dtsay
        bcs dtrdone
        lda dtshowq
        lsr a
        lsr a
        jsr p_putdec2
        lda dtshowq
        and #3
        beq dtqdone
        sta dtshown
        lda #'.'
        jsr p_putch
        ldx dtshown
        lda p_qtens-1,x
        jsr p_putch
        lda dtshown
        lsr a                   ; 5 after .25 and .75, 0 after .50
        lda #'0'
        bcc dtqlast
        lda #'5'
dtqlast: jsr p_putch
dtqdone: rts

dtmsgs:  .text "Checking the disk"
         .byte 0
dtmwait1: .text "Waiting for Casso Drive Test"
         .byte 0
dtmtrk1: .text "Track "
         .byte 0
DTMCHECK = 0
DTMWAIT  = dtmwait1 - dtmsgs
DTMTRACK = dtmtrk1 - dtmsgs
dtshown: .byte 0
dtshowq: .byte 0

; dtnotsup: a command the module lists but doesn't run yet, with its test id
; in A. The results area's header is set as for a test, and the test ends at
; once with status 6.
dtnotsup: jsr dtbegin
        lda #DTNOTSUP
        jmp dtend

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


; dtsend: a packet of the command in A with the X bytes at dtpkt, sent at
; once. It is the only routine of a test that sends to the PC, and it never
; waits for the PC: on a serial link, the program's putb drops a byte the
; 6551 doesn't take in time; on a W5100, the packet is dropped while the
; socket isn't connected or the chip is sending the last one (dtwzok),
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
; program sends again; the chip doesn't take a SEND while one is under way. With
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

; vrtab: DTRTAB, the 6-and-2 read table: each disk byte's six-bit value, from
; the program's write table, and $FF for a byte that isn't one.
vrtab:  ldx #0
        lda #$FF
vrtff:  sta DTRTAB,x
        inx
        bne vrtff
        ldx #63
vrtset: lda p_wrtab,x
        tay
        txa
        sta DTRTAB,y
        dex
        bpl vrtset
        rts

; vseek: the arm to track A.
vseek:  sta p_track
        jmp p_seek

; vepi: an epilogue, DE AA EB, into the stream.
vepi:   lda #$DE
        jsr vput
        lda #$AA
        jsr vput
        lda #$EB
        jmp vput

; vput44: A as two 4-and-4 nibbles: the odd bits, then the even.
vput44: sta vtmp
        lsr a
        ora #$AA
        jsr vput
        lda vtmp
        ora #$AA
        jmp vput

; vputn: A into the stream X times, 256 for X 0. A is preserved, and X is 0
; at the end.
vputn:  jsr vput
        dex
        bne vputn
        rts

; vput: A at vp, and vp on. A and X are preserved; Y is 0.
vput:   ldy #0
        sta (vp),y
        inc vp
        bne vputok
        inc vp+1
vputok: rts

; dtmark: 12 cycles, for the first nibble after a field's marks. The drive
; returns a nibble until the next one starts, and on some commercial disks
; the first nibble of a field is two bits late, so the last mark can be read
; for 16 cycles. The read after it is about 24 cycles on. A and the flags are
; preserved.
dtmark: rts

; vread: track A read, with interrupts off, for up to VREADLIM * 256
; nibbles, about 2 revolutions, or until every sector's data field is read.
; Each sector's state goes to vstate: 0 no address field, 1 only address
; fields with a bad checksum, 2 its data field's 343 nibbles in its place in
; DTSTRM (vslot), 3 no data field after its address field. An address field
; of another track is passed over. No nibble from the drive in about 0.1
; seconds (dsany) ends the read with every state 0.
;
; Nibbles are counted only while a prologue is looked for; each field read
; is counted by its length, so the limit is a count of the track's nibbles.
vread:  sta vrtrk
        lda #0
        sta vdone
        sta vrl
        ldx #15
vrclr:  sta vstate,x
        dex
        bpl vrclr
        lda #VREADLIM
        sta vrh
        php
        sei
        ldx p_diskx
        jsr dsany
        bcc vrc                 ; with the first nibble
vrend:  plp
        rts
vrscan: dec vrl
        bne vrw
        dec vrh
        beq vrend
vrw:    lda p_Q6L,x
        bpl vrw
vrc:    cmp #$D5
        bne vrscan
vr2:    lda p_Q6L,x
        bpl vr2
        cmp #$AA
        bne vrc
vr3:    lda p_Q6L,x
        bpl vr3
        cmp #$96
        bne vrc
        ldy #0
        jsr dtmark
vra1:   lda p_Q6L,x             ; volume, track, sector and checksum, 4 and 4
        bpl vra1
        sec
        rol a
        sta vtmp
        nop
        nop
        nop
vra2:   lda p_Q6L,x
        bpl vra2
        and vtmp
        sta vaddr,y
        iny
        cpy #4
        bne vra1
        lda #11
        jsr vrcount
        lda vaddr
        eor vaddr+1
        eor vaddr+2
        eor vaddr+3
        beq vrgood
        jmp vrbad
vrgood: ldy vaddr+2
        cpy #16
        bcs vrscan
        lda vaddr+1
        cmp vrtrk
        bne vrothr
        lda vstate,y
        cmp #2
        beq vrscan
        sty vsec
        tya
        jsr vslot
        lda #VDATALIM
        sta vtmp
vd1:    dec vtmp
        beq vdmiss
vdw:    lda p_Q6L,x
        bpl vdw
vdc:    cmp #$D5
        bne vd1
vd2:    lda p_Q6L,x
        bpl vd2
        cmp #$AA
        bne vdc
vd3:    lda p_Q6L,x
        bpl vd3
        cmp #$AD
        bne vdc
        ldy #0
        jsr dtmark
vdr1:   lda p_Q6L,x             ; 4, the 343 nibbles as they are,
        bpl vdr1                ; 2  23 cycles from read to read
        sta (vp),y              ; 6
        nop                     ; 6
        nop
        nop
        iny                     ; 2
        bne vdr1                ; 3
        inc vp+1
vdr2:   lda p_Q6L,x
        bpl vdr2
        sta (vp),y
        nop
        nop
        iny
        cpy #87
        bne vdr2
        ldy vsec
        lda #2
        sta vstate,y
        lda #<349
        jsr vrcount
        lda #>349
        jsr vrcounthi
        inc vdone
        lda vdone
        cmp #16
        beq vrfull
vrmore: jmp vrscan
vrothr: inc vother              ; another track's address field: counted, up to 255
        bne vrmore
        dec vother
        bne vrmore              ; always
vrfull: jmp vrend
vdmiss: ldy vsec
        lda #3
        sta vstate,y
        jmp vrscan
vrbad:  ldy vaddr+2
        cpy #16
        bcs vrnext
        lda vstate,y
        bne vrnext
        lda #1
        sta vstate,y
vrnext: jmp vrscan

; vrcount: A nibbles taken from vread's count; vrcounthi takes A * 256. At
; the limit the read ends, from inside vread: the return address is dropped.
vrcount: sta vtmp2
        sec
        lda vrl
        sbc vtmp2
        sta vrl
        bcs vrcdone
        lda #1
vrcounthi: sta vtmp2
        sec
        lda vrh
        sbc vtmp2
        sta vrh
        beq vrcover
        bcs vrcdone
vrcover: pla
        pla
        jmp vrend
vrcdone: rts

; vslot: vp at sector A's place in DTSTRM, A * SECSPAN, from the table
; vsinit builds, quickly enough to be between an address field and its
; data field. X is preserved.
vslot:  tay
        lda vslo,y
        sta vp
        lda vshi,y
        sta vp+1
        rts

; vsinit: vslo and vshi, each sector's place in DTSTRM.
vsinit: lda #<DTSTRM
        sta vp
        lda #>DTSTRM
        sta vp+1
        ldy #0
vsiset: lda vp
        sta vslo,y
        lda vp+1
        sta vshi,y
        clc
        lda vp
        adc #<SECSPAN
        sta vp
        lda vp+1
        adc #>SECSPAN
        sta vp+1
        iny
        cpy #16
        bne vsiset
        rts

; ---------------------------------------------------------------------------
; The disk check
; ---------------------------------------------------------------------------

; Disk check (CMDDTCHECK), with the drive: what is on the disk, from which
; the PC determines whether a test may write to it. The write-protect switch is
; sensed with the motor on. Each of the 35 tracks is read for about a
; revolution, and its address fields with a good checksum counted: those
; with the 16-sector prologue, D5 AA 96, and those with the 13-sector
; prologue, D5 AA B5 (ckcount). Tracks 0, 1, 2, 3, and 17 are also read as
; 16-sector sectors (vread), and each sector that decodes is sent as a
; CMDDTPAGE (cksend). Then CMDDTCHECKR, CKREPLY bytes: the flags, bit 0 set
; for a write-protected disk, then for each track its 16-sector count and
; its 13-sector count. Cancel is taken between tracks.
;
; The arm moves to a track read as sectors with the program's seek, which
; checks the track against an address field, and to any other track with
; seekto alone, which doesn't spend revolutions on a track with no address
; fields.
;
; The results area isn't cleared (dtopen), so a format and verify's
; counts remain for the pass after the check. The motor is off during the
; wait for the go-ahead (dtawait) and on again after it, and the go-ahead's
; command runs through the module's ckgo,
; which runs the module's writing command for that command's code and ends
; the check with status 2 for any other.
ckrun:  lda p_PKTBUF            ; the drive, for the status line
        and #$7F
        sta p_drive
        ldx #DTMCHECK
        jsr dtsay
        jsr dtopen
        jsr vrtab
        jsr vsinit
        jsr p_motoron
        lda #0
        sta dtpkt
        jsr p_wpsense
        bcc ckunprot
        lda #CKFLAGWP
        sta dtpkt
ckunprot: lda #0
        sta vtrack
cktrack: jsr ckfind
        bcs ckarm
        lda vtrack
        jsr vseek               ; a track read as sectors
        jmp ckcnt
ckarm:  lda vtrack
        sta p_track
        jsr p_seekto
ckcnt:  jsr ckcount
        lda vtrack
        asl a
        tax
        lda ck16
        sta dtpkt+1,x
        lda ck13
        sta dtpkt+2,x
        jsr ckfind
        bcs cknext
        stx ckslot
        lda vtrack
        jsr vread
        jsr cksend
cknext: jsr dtpoll
        bcs ckcancel
        inc vtrack
        lda vtrack
        cmp #VTRACKS
        bne cktrack
        ldx #DTMWAIT            ; drawn before the reply, as the go-ahead can follow
        jsr dtsay               ; the reply at once and the link isn't read here
        lda #CMDDTCHECKR
        ldx #CKREPLY
        jsr dtsend
        jsr dtawait             ; returns only with the go-ahead's command in A
        jmp ckgo
ckcancel: lda #DTCANCELED
        jmp dtend

; ckfind: C clear with X vtrack's place in cktrks, or C set for a track not
; read as sectors.
ckfind: ldx #CKTRKS-1
ckfloop: lda cktrks,x
        cmp vtrack
        beq ckfound
        dex
        bpl ckfloop
        sec
        rts
ckfound: clc
        rts

cktrks: .byte 0, 1, 2, 3, 17    ; the tracks read as sectors, by their place

; ckcount: about a revolution of the track under the head, CKLIM * 256
; nibbles, with interrupts off: its address fields with a good checksum, D5
; AA 96 counted in ck16 and D5 AA B5 in ck13. Nibbles are counted while a
; prologue is looked for, and an address field by its 11 nibbles, as in
; vread; at the limit vrcount ends ckcount through vrend, which puts the
; processor status back and returns. No nibble from the drive in about 0.1
; seconds (dsany) ends it with both counts 0.
ckcount: lda #0
        sta ck16
        sta ck13
        sta vrl
        lda #CKLIM
        sta vrh
        php
        sei
        ldx p_diskx
        jsr dsany
        bcc ckc                 ; with the first nibble
ckend:  plp
        rts
ckscan: dec vrl
        bne ckw
        dec vrh
        beq ckend
ckw:    lda p_Q6L,x
        bpl ckw
ckc:    cmp #$D5
        bne ckscan
ck2:    lda p_Q6L,x
        bpl ck2
        cmp #$AA
        bne ckc
ck3:    lda p_Q6L,x
        bpl ck3
        cmp #$96
        beq ckfield
        cmp #$B5
        bne ckc
ckfield: sta ckkind
        ldy #0
        jsr dtmark
cka1:   lda p_Q6L,x             ; volume, track, sector and checksum, 4 and 4
        bpl cka1
        sec
        rol a
        sta vtmp
        nop
        nop
        nop
cka2:   lda p_Q6L,x
        bpl cka2
        and vtmp
        sta vaddr,y
        iny
        cpy #4
        bne cka1
        lda #11
        jsr vrcount
        lda vaddr
        eor vaddr+1
        eor vaddr+2
        eor vaddr+3
        bne ckscan              ; a bad checksum isn't counted
        lda ckkind
        cmp #$96
        bne ck13up
        inc ck16
        jmp ckscan
ck13up: inc ck13
        jmp ckscan

; cksend: each sector of the track at ckslot's place in cktrks whose data
; field vread read, decoded (ckdec), and each that decodes sent as a
; CMDDTPAGE: its sequence number is the place times 16 plus the sector, and
; its 256 bytes the sector's data. The sector is the address field's, the
; physical sector.
cksend: lda #0
        sta vsec
cksloop: ldy vsec
        lda vstate,y
        cmp #2
        bne cksnext
        jsr ckdec
        bcs cksnext
        lda ckslot
        asl a
        asl a
        asl a
        asl a
        ora vsec
        tax
        lda #CMDDTPAGE
        jsr p_sendpage
cksnext: inc vsec
        lda vsec
        cmp #16
        bne cksloop
        rts

; ckdec: sector vsec's data field, its 343 nibbles in DTSTRM as vread
; stored them, decoded into p_PAGEBUF with C clear. Each nibble's six-bit
; value is XORed into the running value, and the running value is the value
; stored in DTTGT: the first 86 are the two-bit groups and the next 256 each
; byte's top six bits, as the program's encode lays them out. C is set when
; a nibble isn't a disk byte or the checksum isn't 0.
ckdec:  lda vsec
        jsr vslot
        lda #0
        sta vx
        tay
ckd1:   lda (vp),y
        tax
        lda DTRTAB,x
        bmi ckdbad
        eor vx
        sta vx
        sta DTTGT,y
        iny
        bne ckd1
        inc vp+1
ckd2:   lda (vp),y
        tax
        lda DTRTAB,x
        bmi ckdbad
        eor vx
        sta vx
        cpy #86                 ; the checksum nibble, the 343rd
        beq ckdsum
        sta DTTGT+256,y
        iny
        bne ckd2                ; always
ckdsum: lda vx
        bne ckdbad
        jmp ckpack
ckdbad: sec
        rts

; ckpack: p_PAGEBUF from DTTGT's 342 values, with C clear. Byte i is its
; six-bit value, at DTTGT+86+i, shifted left 2, and its low two bits from
; group i mod 86: the group's bits 0 and 1 for bytes 0 to 85, 2 and 3 for 86
; to 171, and 4 and 5 for 172 to 255, swapped as written. Each pass takes a
; group's two low bits and shifts it right 2 for the next. The third pass
; ends at byte 256, where the addition sets C.
ckpack: lda #0
        sta ckbase
ckppass: ldx #0
ckpbyte: txa
        clc
        adc ckbase
        bcs ckpdone             ; past byte 255, in the third pass
        tay
        lda DTTGT+86,y
        asl a
        asl a
        sta vtmp
        lda DTTGT,x
        lsr a                   ; bit 0 into C, bit 1 into bit 0
        and #1
        bcc ckpnolo
        ora #2
ckpnolo: ora vtmp
        sta p_PAGEBUF,y
        lsr DTTGT,x
        lsr DTTGT,x
        inx
        cpx #86
        bne ckpbyte
        lda ckbase
        clc
        adc #86
        sta ckbase
        jmp ckppass
ckpdone: clc
        rts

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

; The write of DTSTRM, alone at a page's start, so no branch in it crosses a
; page and adds a cycle.
        .align 256

; vplay: DTSTRM written to the track under the head, from its start to the
; end mark, with interrupts off. A 0 in the stream is a self-sync byte.
; vplayat writes a stream that starts at offset Y of page A instead. From
; the JSR to the first store, a self-sync byte, is 37 cycles through vplay
; and 33 through vplayat.
;
; The stores are indexed, as in Apple's RWTS: an indexed store reads its
; address in the cycle before it writes it, and the first access starts the
; controller's write loop, so the second is taken as data (Sather,
; Understanding the Apple IIe, chapter 9). Cycles from one store to the
; next are whole 4-cycle bit cells: data to data 32, so a disk byte is 8
; bits; data to sync and sync to sync 40, a self-sync byte's 8 bits and two
; zeros; sync to data 32. Every path from a store back to vplda is 21
; cycles, the one that steps the page included.
;
;   data:  sta 5, ora 4, iny 2, beq 2, 5 nop 10, jmp 3, lda 4, bpl 2     32
;   sync:  sta 5, ora 4, iny 2, beq 2, 5 nop 10, jmp 3, lda 4, bpl 3,
;          bne 2, bit 3, lda 2                                           40
;   page:  sta 5, ora 4, iny 2, beq 3, inc 6, bit 3, jmp 3, lda 4, bpl 2  32
;
; One self-sync byte follows the end, 40 cycles after the last store, and
; write mode is turned off 92 cycles after that store. The //c's IWM has a
; one-byte buffer, so the stream's last byte can start up to a byte time
; late and is out about 72 cycles after its store. A write turned off just
; after the store would lose the epilogue. The self-sync byte may be cut
; short. A longer tail would overwrite more of the gap before the next
; address field, and a read needs self-sync bytes there after the partial
; byte where the write ends.
vplay:  lda #>DTSTRM            ; 2
        ldy #0                  ; 2
vplayat: php                    ; 3
        sei                     ; 2
        sta vplda+2             ; 4
        ldx p_diskx             ; 3
        lda p_Q6H,x             ; 4
        lda p_Q7L,x             ; 4
        lda #$FF                ; 2
        sta p_Q7H,x             ; 5: write mode, a self-sync byte loaded
        ora p_Q6L,x             ; 4
        jsr vdly12              ; 12
        nop                     ; 2
        jmp vplda               ; 3: 21 from the store
vplda:  lda DTSTRM,y            ; 4, the page set above
        bpl vpspec              ; 2 / 3
        sta p_Q6H,x             ; 5: a data byte 11 after vplda
        ora p_Q6L,x             ; 4, at once, or the latch loads twice
        iny                     ; 2
        beq vpcross             ; 2 / 3
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        jmp vplda               ; 3: 21 from the store
vpspec: bne vpdone              ; 2 / 3, the end mark
        bit $00                 ; 3
        lda #$FF                ; 2
        sta p_Q6H,x             ; 5: a self-sync byte 19 after vplda
        ora p_Q6L,x             ; 4
        iny                     ; 2
        beq vpcross             ; 2 / 3
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        jmp vplda               ; 3: 21 from the store
vpcross: inc vplda+2            ; 6
        bit $00                 ; 3
        jmp vplda               ; 3: 21 from the store
vpdone: nop                     ; 31 cycles to here from the last store
        lda #$FF                ; 2
        sta p_Q6H,x             ; 5: 40 after the last store
        ora p_Q6L,x             ; 4
        jsr vdly12              ; 12
        jsr vdly12              ; 12
        jsr vdly12              ; 12
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        lda p_Q7L,x             ; 4: read mode, 92 after the last store
        lda p_Q6L,x
        plp
        rts
vdly12: rts                     ; jsr and rts: 12 cycles


dtsig:   .byte $20, $00, $03, $3C ; a Disk II controller's $Cn01, $Cn03, $Cn05 and $Cn07
dtctl:   .byte CTLNONE          ; dtcheck: the controller in the slot
dtpage:  .byte 0                ; dtres: the page being sent
dtcmd:   .byte 0                ; dtsend: the command
dtlen:   .byte 0                ; and the payload's length
dtbusy:  .byte 0                ; 1 while the W5100 sends dtsend's last packet
dtpkt:   .ds DTPKTMAX           ; dtsend's payload
dtpsave: .byte 0                ; dtbegin: the processor status, for dtend
dtarmed: .byte 0                ; the drive a disk check and its go-ahead armed, 0 for none
dtgocmd: .byte 0                ; dtawait: the go-ahead's command
dtidoff: .byte 0                ; dtguardid: the disk ID's offset in the request
dtidsig: .byte 'C', 'A', 'S', 'S', 'O', ' ', 'I', 'D' ; the ID sector's signature
dtwl:    .byte 0                ; and its polls left, low byte
dtwm:    .byte 0                ; middle byte
dtwh:    .byte 0                ; and high byte
vtrack:  .byte 0                ; the track being verified
vrtrk:   .byte 0                ; vread and vclass: the track read
vsec:    .byte 0                ; vbuild, vread and vclass: the sector; vgen's
vx:      .byte 0                ; the running XOR of a data field's values
vtmp:    .byte 0                ; a byte for the moment
vtmp2:   .byte 0                ; vrcount: the count taken
vother:  .byte 0                ; vread: the address fields read with another track, 255 for more
vdone:   .byte 0                ; vread: the sectors whose data field is read
vrl:     .byte 0                ; and the nibbles left, low byte
vrh:     .byte 0                ; and high byte
vaddr:   .ds 4                  ; an address field's volume, track, sector and checksum
vstate:  .ds 16                 ; vread: each sector's state
vslo:    .ds 16                 ; vslot: each sector's place in DTSTRM, low byte
vshi:    .ds 16                 ; and high byte
ck16:    .byte 0                ; ckcount: the address fields with the 16-sector prologue
ck13:    .byte 0                ; and with the 13-sector prologue
ckkind:  .byte 0                ; and the third prologue byte of the field being read
ckslot:  .byte 0                ; cksend: the track's place in cktrks
ckbase:  .byte 0                ; ckpack: the first byte of the pass, 0, 86 or 172
