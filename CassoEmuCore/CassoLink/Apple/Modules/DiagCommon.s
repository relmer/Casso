; ---------------------------------------------------------------------------
; DiagCommon: the code every diagnostics module has, DriveTest.s, StepTest.s
; and DiskScan.s, each of which includes it after its command table. A module
; that includes it sets DTRESPAGES, the results area's pages, before its
; .org, and has the results area at dtarea, on a page's start.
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
; PC's go-ahead, in one motor-on session: the check ends in dtawait, whose
; go-ahead packet has the writing command, and the command calls dtguard
; before anything else. dtarmed is set in one place, dtawait, just before
; the command runs, and cleared by dtguard, by each test's start (dtbegin
; and dtopen) and end (dtend), and by the module's load, since it is 0 in
; the module's bytes. dtguard also requires the request's drive to be the
; drive checked and its motor to have run since. Any other writing command
; ends with status 7 and a Status with the error ERRPROTECT, and writes
; nothing.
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

DTPKTMAX   = 72                 ; the longest payload dtsend sends: the disk check's reply is 71 bytes

; dtawait's polls: about 45 cycles each on a serial card, DTWAITHI * 65,536
; of them, about 60 seconds at 1.02 MHz.
DTWAITHI   = 21

; Zero page the program doesn't use.
dtptr    = $50                  ; and $51: a page of the results area, or a slot's page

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

; dtawait: a disk check's wait, motor on, for the PC's go-ahead: the link
; polled as dtpoll polls it, DTWAITHI * 65,536 times, about 60 seconds on a
; serial card. The go-ahead is the packet CMDDTGO, whose payload is a
; writing command and then its request. With it, the request is moved to the
; start of p_PKTBUF, where the command's code reads it, dtarmed is set to the
; drive checked, and the command returns in A. A byte other than a packet's
; first, a damaged packet, a packet other than CMDDTGO, one with no command,
; or the end of the wait ends the test with status 2 through dtend, which
; turns the motor off.
;
; While the drive was read, the 6551 had room for only one byte, so a Cancel
; sent then is its first byte alone, which ends the wait here.
dtawait: lda #0
        sta dtwl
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
dawbyte: cmp #$C1               ; a packet's first byte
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
        lda p_drive
        sta dtarmed
        lda dtgocmd
        rts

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
dtwl:    .byte 0                ; and its polls left, low byte
dtwm:    .byte 0                ; middle byte
dtwh:    .byte 0                ; and high byte
