; ---------------------------------------------------------------------------
; DriveTest: a module of the link program. Tests of a floppy drive for Casso
; Explorer's drive test page: speed, format and verify, and a quarter-track
; scan.
;
; The commands are CMDDTSPEED, CMDDTSPEEDR, CMDDTVERIFY, CMDDTTRACK,
; CMDDTSCAN, CMDDTSCANR, CMDDTRESULTS and CMDDTPAGE. They are assigned ahead
; of this source by LinkProgram, from CassoLinkCodec::kCommands.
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

        .org $5000
        .byte 'C', 'M', 6, 1    ; drive test, version 1
        .word PROGVER
        .word modend - $5000
        .word 0                 ; the CRC, which the PC fills in
        .byte 1
        .byte CMDDTRESULTS
        .word dtres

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
; without one ends the test with status 5, through dtend.
dtbegin: pha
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
        jsr dtcheck
        bcc dbdone
        lda #DTNODRIVE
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
; last packet's send finished (dtsettle), and the Status sent. The stack is
; emptied, as the program's cancel empties it, since a test can end from
; inside a routine.
dtend:  sta dtarea+DTSTATUS
        ldx #$FF
        txs
        jsr p_motoroff
        jsr dtsettle
        lda #p_ERRNONE
        sta p_err
        jsr p_sendstatus
        jmp p_main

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

; The results area, at a page's start, so each page packet is one page.
         .align 256
dtarea:  .ds DTRESLEN

modend:
