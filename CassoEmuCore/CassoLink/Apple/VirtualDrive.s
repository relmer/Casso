; ---------------------------------------------------------------------------
; Casso's CassoLink: the virtual drives' block driver and its installer
; (R44, FR-200).
;
; The CassoLink ProDOS disk's STARTUP runs CASSOLINK, this installer and the
; driver after it, from $2000. BASIC.SYSTEM has started by then, so its
; GETBUFR allocates six pages below HIMEM for the driver: the driver in the
; first four and its CRC tables in the others. The driver is assembled at DRVORG
; = $9200, and each byte that has its high byte is in the relocation list
; after it, which the PC makes by assembling it at two pages; the installer
; adds GETBUFR's page less DRVPAGE to each.
;
; The serial port is the first slot from 7 down with the Super Serial
; Card's identification bytes, set to SPEED's 6551 control byte, as the
; connection's speed. A //c has a cable on port 1 or port 2, so both are
; set up, and the driver switches to the other port after each request
; with no reply, so it stays on the port with the cable. The drives are drive 1 and 2 of the first
; slot from 7 down, other than the serial port's, whose two entries in
; ProDOS's device table are both the no-device entry, slot 0's.
;
; Each call sends Virtual block (CMDVBLOCK) with the drive, the operation,
; the block and for a write the block's bytes and their CRC, and waits about
; three seconds for the PC's reply: ProDOS's error, then for a status the
; drive's blocks and for a read the block and its CRC. A reply that doesn't
; arrive or arrives damaged is requested again, 4 times in all, then the
; call returns ProDOS's I/O error. When no byte came back for any of them,
; CASSOLINK ISN'T CONNECTED is also written straight to the text screen's
; bottom line, since ProDOS banks its memory over the ROM's COUT while a
; driver runs. Each status request has the ROM's identification bytes after
; the block, for the PC's page. The installer calls the driver once for
; drive 1's status,
; sent once on each port and the screen message off, and prints the
; same message when no reply arrives. Interrupts are off for the call. The
; driver doesn't use the zero page except ProDOS's request, at $42 to $47.
;
; A build for a Wi-Fi modem on the 6551 has DIALLEN, the length of the dial
; command at dvdial with its 0. Before a request with no modem connection,
; the command and a return are sent and the modem's lines are read. A blank
; line and the modem's echo of the command are skipped. CONNECT marks the
; connection open. Any other line, NO CARRIER for one, ends that attempt as
; a failure. After an attempt with no byte from the line, the next attempt
; dials again.
;
; A build for an Uthernet II has W5100, SLOT, the card's slot, and NETPORT,
; the TCP port. The installer resets the card's W5100, writes the address,
; mask, gateway and MAC address at netcfg to it, opens socket 0 for TCP on
; NETPORT in listen mode, and polls for about ten seconds for the PC's
; connection. Before each request, the socket's state is read. On a new
; connection the chip's pointers are read, and a socket neither connected
; nor listening is set to listen again. A request's bytes are written to
; the transmit memory and sent every 128 bytes and at the request's end.
; ---------------------------------------------------------------------------

ACIADATA = $C088
ACIASTAT = $C089
ACIACMD  = $C08A
ACIACTL  = $C08B
RDRF     = $08
TDRE     = $10

        ifdef W5100
WZMR     = $C084                ; the W5100's mode register, + slot * 16
WZHI     = $C085                ; its pointer, high byte
WZLO     = $C086                ; and low byte
WZDATA   = $C087                ; the byte at the pointer, which then advances
SKREG    = $04                  ; socket 0's registers' page
SKMR     = $00                  ; its mode
SKCR     = $01                  ; its command
SKIR     = $02                  ; its interrupts
SKSR     = $03                  ; its state
SKPORT   = $04                  ; its port
SKTXWR   = $24                  ; where the next byte to send goes
SKRXRSR  = $26                  ; bytes received
SKRXRD   = $28                  ; the next byte to read
TXMEM    = $40                  ; socket 0's transmit memory's page, for 4 KB
RXMEM    = $60                  ; the receive memory's
CMOPEN   = $01
CMLISTEN = $02
CMCLOSE  = $10
CMSEND   = $20
CMRECV   = $40
STLISTEN = $14
STSYNRCV = $16
STESTAB  = $17
IRSENDOK = $10
NETCFGLEN = 18                  ; the gateway, mask, MAC address and address
        endif

PDCMD    = $42                 ; ProDOS's request: the command
PDUNIT   = $43                  ; the unit, bit 7 set for drive 2
PDBUF    = $44                  ; and $45: the buffer
PDBLK    = $46                  ; and $47: the block

ERRIO    = $27
TRIES    = 4
STARTB   = $C1                  ; a packet's first byte
WRLEN    = 4 + 512 + 2          ; a write's payload
IDLEN    = 5                    ; the ROM's identification bytes

DRVPAGE  = $92

RD80VID  = $C01F                ; bit 7 set in 80 columns
RD80STOR = $C018
CLR80STOR = $C000
SET80STOR = $C001
PAGE2OFF = $C054
PAGE2ON  = $C055
BOTLINE  = $07D0                ; the text screen's line 24

        ifdef DRIVER

        .org DRVORG

CRCLO    = DRVORG + $400
CRCHI    = DRVORG + $500

driver: php
        sei
        ifdef W5100
        lda sltx                ; each write of the data is absolute, as an
        ora #<WZDATA            ; indexed store reads it first, which would
        sta wzput+1             ; advance the pointer
        endif
        lda PDBUF+1
        sta dvbufh
        lda PDCMD               ; status, read and write; FORMAT isn't served
        cmp #3
        bcc dvok
        lda #ERRIO
        bne dvend               ; always
dvok:   sta dvop
        cmp #2
        bne dvtries
        jsr bcrc
dvtries: lda dvmax
        sta dvtry
        lda #0
        sta dvhear
dvagain:
        ifndef W5100
        lda sltx                ; each byte sent is an absolute store to the
        ora #<ACIADATA          ; port in use, as an indexed store reads the
        sta pbsta+1             ; 6551 first, which would drop a byte received
        endif
        ifdef DIALLEN
        lda dvlink
        bne dvreq
        jsr dial
        bcs dvfail
dvreq:
        endif
        jsr request
        jsr reply
        bcc dvend
dvfail: jsr drain
        ifdef DIALLEN
        lda dvhear              ; nothing from the line: dial again
        bne dvport
        sta dvlink
dvport:
        endif
        lda sltx                ; a //c's other port next
        eor altx
        sta sltx
        dec dvtry
        bne dvagain
        lda dvhear              ; nothing from the PC at all
        ora dvquiet
        bne dvio
        jsr shownc
dvio:   lda #ERRIO
dvend:  sta dverr
        lda dvbufh
        sta PDBUF+1
        plp
        ldx dvcnt
        ldy dvcnt+1
        lda dverr
        cmp #1                  ; C set for an error
        rts

; request: Virtual block, with the block for a write. The header's EOR is
; sent through putp, so peor is 0 after it, for the payload's.
request:
        ifdef W5100
        jsr wzready
        endif
        lda dvbufh
        sta PDBUF+1
        ldx sltx
        lda #0
        sta peor
        lda #STARTB
        jsr putp
        ldy dvop
        lda rqlens,y
        ldy dvop                ; a status has the ROM's bytes
        bne rqlen
        clc
        adc #IDLEN
rqlen:  ldy dvop
        jsr putp
        lda rqlenh,y
        jsr putp
        lda #CMDVBLOCK
        jsr putp
        lda peor
        jsr putp
        lda PDUNIT              ; drive 1, or 2 with bit 7 set
        asl a
        lda #0
        rol a                   ; C clear after
        adc #1
        jsr putp
        lda dvop
        jsr putp
        lda PDBLK
        jsr putp
        lda PDBLK+1
        jsr putp
        lda dvop
        bne rqwrite
        ldy #0
rqid:   lda dvid,y
        jsr putp
        iny
        cpy #IDLEN
        bne rqid
rqwrite: lda dvop
        cmp #2
        bne rqend
        ldy #0
        lda #2
        sta pages
rqdata: lda (PDBUF),y
        jsr putp
        iny
        bne rqdata
        inc PDBUF+1
        dec pages
        bne rqdata
        lda crclo
        jsr putp
        lda crchi
        jsr putp
rqend:  lda peor
        ifdef W5100
        jsr putb
        jmp flush
        else
        jmp putb
        endif

rqlens: .byte 4, 4, <WRLEN
rqlenh: .byte 0, 0, >WRLEN

; reply: the PC's Virtual block. C is set on a timeout or a damaged reply;
; otherwise A is ProDOS's error from the PC. A timeout in getbt returns
; from here, by the stack pointer saved on entry.
reply:  tsx
        stx rpsp
        ldx sltx
rpstart: jsr getbt
        stx dvhear              ; X is the slot times 16, never 0
        cmp #STARTB
        bne rpstart
        sta peor
        jsr getp                ; the length, low and high
        jsr getp
        jsr getp                ; the command
        cmp #CMDVBLOCK
        bne rpfail
        jsr getbt               ; the header's EOR
        cmp peor
        bne rpfail
        jsr getbt               ; ProDOS's error
        sta dverr
        lda dvop
        beq rpstat
        cmp #1
        beq rpread
rpdone: jsr getbt               ; the payload's EOR
        lda dverr
        clc
        rts
rpstat: jsr getbt
        sta dvcnt
        jsr getbt
        sta dvcnt+1
        jmp rpdone
rpread: ldy #0
        lda #2
        sta pages
rpdata: jsr getbt
        sta (PDBUF),y
        iny
        bne rpdata
        inc PDBUF+1
        dec pages
        bne rpdata
        jsr getbt               ; the block's CRC
        sta rqcrc
        jsr getbt
        sta rqcrc+1
        lda dvbufh
        sta PDBUF+1
        jsr bcrc                ; while the payload's EOR waits in the 6551
        ldx sltx
        lda crclo
        cmp rqcrc
        bne rpfail
        lda crchi
        cmp rqcrc+1
        beq rpdone
rpfail: sec
        rts

; getp: getbt, with the byte added to the header's EOR.
getp:   jsr getbt
        pha
        eor peor
        sta peor
        pla
        rts

        ifdef W5100
; getbt: a byte from the PC in A, from the receive memory. After about
; three seconds with none, 49,152 polls of the chip, the stack is as reply's
; entry had it, and reply returns with C set. getbtq waits about a seventh
; of a second, 2,048 polls, for drain. X is sltx after; Y is saved and restored.
getbt:  lda #$40
        bne gbset               ; always
getbtq: lda #$F8
gbset:  sta tmo+1
        lda #0
        sta tmo
        sty wzy
        lda wzrn
        ora wzrn+1
        bne gbread
gbpoll: ldy #SKRXRSR
        jsr wzsock
        lda WZDATA,x
        sta wzrn+1
        lda WZDATA,x
        sta wzrn
        ora wzrn+1
        bne gbread
        inc tmo
        bne gbpoll
        inc tmo+1
        bne gbpoll
        ldx rpsp
        txs
        sec
        rts
gbread: lda wzrd+1              ; at $6000 + (Sn_RX_RD & $1FFF)
        and #$1F
        ora #RXMEM
        ldy wzrd
        jsr wzptr
        lda WZDATA,x
        pha
        inc wzrd
        bne gbcount
        inc wzrd+1
gbcount: lda wzrn
        bne gbdec
        dec wzrn+1
gbdec:  dec wzrn
        lda wzrn
        ora wzrn+1
        bne gbgot
        jsr rxdone
gbgot:  pla
        ldy wzy
        rts

; putp: A sent and added to peor. putb: A into the transmit memory, sent
; once 128 bytes are waiting or by flush. X is sltx after; Y is saved and restored.
putp:   pha
        eor peor
        sta peor
        pla
putb:   sty wzy
        pha
        lda wzwr+1              ; at $4000 + (Sn_TX_WR & $0FFF)
        and #$0F
        ora #TXMEM
        ldy wzwr
        jsr wzptr
        pla
        jsr wzput
        inc wzwr
        bne pbcount
        inc wzwr+1
pbcount: inc wztn
        bpl pbdone
        jsr flush
pbdone: ldy wzy
        rts

; flush: the bytes put, sent, once the chip has sent them all; with no PC
; they are dropped.
flush:  lda wztn
        beq fldone
        jsr wzstat
        cmp #STESTAB
        bne fldrop
        ldy #SKTXWR
        jsr wzsock
        lda wzwr+1
        jsr wzput
        lda wzwr
        jsr wzput
        lda #CMSEND
        jsr wzcmd
flwait: ldy #SKIR
        jsr wzsock
        lda WZDATA,x
        and #IRSENDOK
        bne flsent
        jsr wzstat
        cmp #STESTAB
        beq flwait
        bne fldrop              ; always
flsent: ldy #SKIR
        jsr wzsock
        lda #IRSENDOK
        jsr wzput
        lda #0
        sta wztn
fldone: rts
fldrop: lda #0
        sta wztn
        sta wzconn
        rts

; rxdone: the bytes read given back to the chip, Sn_RX_RD and RECV.
rxdone: ldy #SKRXRD
        jsr wzsock
        lda wzrd+1
        jsr wzput
        lda wzrd
        jsr wzput
        lda #CMRECV
        jmp wzcmd

; wzready: on a new connection, the chip's pointers read; with none, socket
; 0 listening.
wzready: jsr wzstat
        cmp #STESTAB
        bne wrnone
        lda wzconn
        bne wrdone

; wzsync: where the chip's pointers are, with nothing put. Sn_TX_WR,
; Sn_RX_RSR and Sn_RX_RD follow one another, high bytes first, and go to
; wzwr, wzrn and wzrd from the last byte down.
wzsync: ldy #SKTXWR
        jsr wzsock
        ldy #5
wsread: lda WZDATA,x
        sta wzrd,y
        dey
        bpl wsread
        lda #0
        sta wztn
        lda #1
        sta wzconn
wrdone: rts
wrnone: ldy #0
        sty wzconn
        cmp #STLISTEN
        beq wrdone
        cmp #STSYNRCV
        beq wrdone

; wzlisten: socket 0 closed, opened for TCP on NETPORT, and listening.
wzlisten: lda #CMCLOSE
        jsr wzcmd
        ldy #SKMR
        jsr wzsock
        lda #$01                ; TCP
        jsr wzput
        ldy #SKPORT
        jsr wzsock
        lda #>NETPORT
        jsr wzput
        lda #<NETPORT
        jsr wzput
        lda #CMOPEN
        jsr wzcmd
        lda #CMLISTEN

; wzcmd: the command in A to socket 0, and the wait until the chip takes it.
wzcmd:  pha
        ldy #SKCR
        jsr wzsock
        pla
        jsr wzput
wcwait: ldy #SKCR
        jsr wzsock
        lda WZDATA,x
        bne wcwait
        rts

; wzstat: socket 0's state in A.
wzstat: ldy #SKSR
        jsr wzsock
        lda WZDATA,x
        rts

; wzsock: the pointer at socket 0's register Y. X is sltx after.
wzsock: lda #SKREG

; wzptr: the pointer at A (high) and Y (low). X is sltx after.
wzptr:  ldx sltx
        sta WZHI,x
        tya
        sta WZLO,x
        rts

; wzput: A at the pointer, which then advances; the driver's entry sets the
; slot.
wzput:  sta WZDATA
        rts

        else
; getbt: a byte from the PC in A. After about three seconds with none, the
; stack is as reply's entry had it, and reply returns with C set. getbtq
; waits about a seventh of a second, for drain.
getbt:  lda #0
        sta tmo+1
        lda #3
        bne gbset               ; always
getbtq: lda #$E0
        sta tmo+1
        lda #1
gbset:  sta tmo+2
        lda #0
        sta tmo
gbwait: lda ACIASTAT,x
        and #RDRF
        bne gbgot
        inc tmo
        bne gbwait
        inc tmo+1
        bne gbwait
        dec tmo+2
        bne gbwait
        ldx rpsp
        txs
        sec
        rts
gbgot:  lda ACIADATA,x
        rts

; putp: A sent and added to peor. putb: A sent.
putp:   pha
        eor peor
        sta peor
        pla
putb:   pha
pbwait: lda ACIASTAT,x
        and #TDRE
        beq pbwait
        pla
pbsta:  sta ACIADATA            ; set for the port at dvagain
        rts
        endif

        ifdef DIALLEN
; dial: the dial command and a return sent to the modem, then its lines
; read. CONNECT clears C and sets dvlink. Any other line except a blank one
; or the command's echo sets C, and so does a timeout in getbt.
dial:   tsx
        stx rpsp
        ldx sltx
        ldy #0
dlsend: lda dvdial,y
        beq dlcr
        jsr putb
        iny
        bne dlsend              ; always
dlcr:   lda #$0D
        jsr putb
dlnext: lda #0
        sta lnfirst
dlline: jsr getbt
        and #$7F
        cmp #$0D
        beq dlline
        cmp #$0A
        beq dleol
        ldy lnfirst             ; a line's first byte is stored
        bne dlline
        sta lnfirst
        jmp dlline
dleol:  lda lnfirst
        beq dlnext              ; a blank line
        cmp #$41                ; A, the echo of ATDT
        beq dlnext
        cmp #$43                ; C, CONNECT
        bne dlfail
        sta dvlink
        clc
        rts
dlfail: sec
        rts
        endif

; drain: the rest of a damaged reply dropped, until the line is quiet; the
; timeout returns from here as from reply.
drain:  tsx
        stx rpsp
        ldx sltx
drloop: jsr getbtq
        jmp drloop

; bcrc: the CRC-16/XMODEM of the block at PDBUF into crclo and crchi, by the
; tables. X is changed, and PDBUF's high byte is a page on.
bcrc:   lda #0
        sta crclo
        sta crchi
        tay
        lda #2
        sta pages
bcdata: lda (PDBUF),y
        eor crchi
        tax
        lda crclo
        eor CRCHI,x
        sta crchi
        lda CRCLO,x
        sta crclo
        iny
        bne bcdata
        inc PDBUF+1
        dec pages
        bne bcdata
        rts

; shownc: CASSOLINK ISN'T CONNECTED on the text screen's bottom line. In 80
; columns, an even column is in auxiliary memory, written with 80STORE and
; PAGE2 on, and an odd one in main memory.
shownc: ldy #0
        lda RD80VID
        bmi sn80
sn40:   lda dvmsg,y
        beq sndone
        ora #$80
        sta BOTLINE,y
        iny
        bne sn40                ; always
sn80:   lda RD80STOR
        sta snst
        sta SET80STOR
snloop: lda dvmsg,y
        beq sn80end
        ora #$80
        pha
        tya
        lsr a
        tax
        pla
        bcs snmain
        sta PAGE2ON
        sta BOTLINE,x
        sta PAGE2OFF
        jmp snnext
snmain: sta BOTLINE,x
snnext: iny
        bne snloop              ; always
sn80end: lda snst
        bmi sndone
        sta CLR80STOR
sndone: rts

dvmsg:  .text "CASSOLINK ISN'T CONNECTED"
        .byte 0

; The installer sets these, from SLTXOFF on.
sltx:   .byte 0                 ; the 6551's slot times 16
altx:   .byte 0                 ; and $30 on a //c, so sltx EOR altx is its other port
dvmax:  .byte TRIES             ; the times a call's request is sent
dvquiet: .byte 0                ; not 0: no message on the screen
dvhear: .byte 0                 ; not 0: a byte came from the PC in this call
dvid:   .byte 0, 0, 0, 0, 0     ; $FBB3, $FBC0, $FBBF, $FB1E, and 1 for a IIgs, from the installer
snst:   .byte 0
dvop:   .byte 0
dvtry:  .byte 0
dverr:  .byte 0
dvcnt:  .byte 0, 0
dvbufh: .byte 0
rqcrc:  .byte 0, 0
peor:   .byte 0
crclo:  .byte 0
crchi:  .byte 0
tmo:    .byte 0, 0, 0
pages:  .byte 0
rpsp:   .byte 0
        ifdef DIALLEN
dvdial: .ds DIALLEN             ; the dial command and its 0, from LinkProgram
dvlink: .byte 0                 ; not 0: CONNECT arrived from the modem
lnfirst: .byte 0                ; dial: the first byte of the modem's line
        endif
        ifdef W5100
                                ; wzsync reads the next three in this order
wzrd:   .byte 0, 0              ; the next byte to read, as Sn_RX_RD counts
wzrn:   .byte 0, 0              ; bytes received and not yet read
wzwr:   .byte 0, 0              ; where the next byte goes, as Sn_TX_WR counts
wztn:   .byte 0                 ; bytes put since the last SEND
wzconn: .byte 0                 ; not 0: the pointers are this connection's
wzy:    .byte 0                 ; getbt and putb: Y as it came
        endif
drvend:

        else

; ---------------------------------------------------------------------------
; The installer. DRVLEN, RELOCN, SLTXOFF and SPEED are assigned ahead of this
; source by LinkProgram: the driver's length, its relocation list's count,
; the offset of sltx in it and the 6551's control byte. A W5100 build has
; SLOT and NETPORT in place of SPEED.
; ---------------------------------------------------------------------------

DEVADR   = $BF10                ; ProDOS's driver addresses: slot * 2, drive 2's $10 on
DEVCNT   = $BF31                ; the devices listed, less 1
DEVLST   = $BF32
GETBUFR  = $BEF5                ; BASIC.SYSTEM's: A pages below HIMEM, the first's page in A
MACHID2C = $FBC0                ; 0 on a //c
COUT     = $FDED
SRC      = $06                  ; and $07: zero page Applesoft doesn't use
DST      = $08                  ; and $09

        .org $2000

        ifdef W5100
inst:   ldx #SLOT               ; the Uthernet II's slot
        bne isfound             ; always
        else
inst:   ldx #2                  ; a //c's port 2
        lda MACHID2C
        beq isfound
        ldx #7
isscan: txa
        ora #$C0
        sta SRC+1
        lda #0
        sta SRC
        ldy #5
        lda (SRC),y
        cmp #$38
        bne isnext
        ldy #7
        lda (SRC),y
        cmp #$18
        bne isnext
        ldy #$0B
        lda (SRC),y
        cmp #$01
        bne isnext
        ldy #$0C
        lda (SRC),y
        cmp #$31
        beq isfound
isnext: dex
        bne isscan
        ldx #msgport-msgs
        jmp fail
        endif
isfound: stx srslot
        txa
        asl a
        asl a
        asl a
        asl a
        sta slotx
        ldy #7                  ; a slot with neither drive in the table
fsloop: cpy srslot
        beq fsnext
        tya
        asl a
        tax
        lda DEVADR,x
        cmp DEVADR
        bne fsnext
        lda DEVADR+1,x
        cmp DEVADR+1
        bne fsnext
        lda DEVADR+$10,x
        cmp DEVADR
        bne fsnext
        lda DEVADR+$11,x
        cmp DEVADR+1
        beq fsfound
fsnext: dey
        bne fsloop
        ldx #msgslot-msgs
        jmp fail
fsfound: sty dslot
        lda #6
        jsr GETBUFR
        bcc gotbuf
        ldx #msgmem-msgs
        jmp fail
gotbuf: sta bufpg
        jsr copy
        jsr reloc
        jsr crctab
        jsr setdst              ; the serial port's or card's slot into the driver
        ldy #0
        lda slotx
        sta (DST),y
        ifdef W5100
        jsr wzinit
        else
        ldx slotx
        jsr acinit
        lda MACHID2C            ; a //c's port 1 too, the driver's other port
        bne nalt
        ldy #1
        lda #$30
        sta (DST),y
        ldx #$10
        jsr acinit
        endif
nalt:
        lda dslot               ; the driver for both drives
        asl a
        tax
        lda #0
        sta DEVADR,x
        sta DEVADR+$10,x
        lda bufpg
        sta DEVADR+1,x
        sta DEVADR+$11,x
        lda dslot
        asl a
        asl a
        asl a
        asl a
        inc DEVCNT
        ldx DEVCNT
        sta DEVLST,x
        ora #$80
        inc DEVCNT
        ldx DEVCNT
        sta DEVLST,x
        ldx #msgok-msgs
        jsr print
        lda dslot
        ora #$B0
        jsr COUT
        lda #$8D
        jsr COUT
        jsr ping
        bne pingok
        ldx #msgnc-msgs
        jmp fail
pingok: rts

; ping: drive 1's status from the driver, sent once on each //c port, no
; screen message; Z set when no byte came back. ProDOS's request bytes at
; $42 to $47 are put back after.
ping:   ldx #5
pgsave: lda PDCMD,x
        sta pdsave,x
        dex
        bpl pgsave
        jsr setdst
        ldy #2
        lda #2
        sta (DST),y             ; dvmax
        iny
        sta (DST),y             ; dvquiet
        ldy #5
        lda $FBB3
        sta (DST),y             ; dvid
        iny
        lda $FBC0
        sta (DST),y
        iny
        lda $FBBF
        sta (DST),y
        iny
        lda $FB1E
        sta (DST),y
        iny
        jsr isgs
        sta (DST),y
        lda #0
        sta PDCMD
        lda dslot
        asl a
        asl a
        asl a
        asl a
        sta PDUNIT
        lda #0
        sta pgcall+1
        lda bufpg
        sta pgcall+2
        jsr pgcall
        jsr setdst
        ldy #2
        lda #TRIES
        sta (DST),y
        iny
        lda #0
        sta (DST),y
        iny
        lda (DST),y             ; dvhear
        sta pgheard
        ldx #5
pgrest: lda pdsave,x
        sta PDCMD,x
        dex
        bpl pgrest
        lda pgheard
        rts
pgcall: jmp $0000               ; the driver's entry, set above

; isgs: 1 in A on a IIgs, else 0. Only an enhanced //e's ID bytes can be a
; IIgs, whose IDROUTINE at $FE1F clears C; the //e's is an RTS.
isgs:   lda $FBB3
        cmp #$06
        bne isno
        lda $FBC0
        cmp #$E0
        bne isno
        sec
        jsr $FE1F
        bcs isno
        lda #1
        rts
isno:   lda #0
        rts

; setdst: DST at the driver's sltx in the buffer.
setdst: lda #<SLTXOFF
        sta DST
        lda bufpg
        clc
        adc #>SLTXOFF
        sta DST+1
        rts

fail:   jsr print
        lda #$8D
        jmp COUT

; print: a blank line, then the message at msgs + X, up to its 0. The blank
; line sets it apart from BASIC.SYSTEM's prompt above it.
print:  lda #$8D
        jsr COUT
prchar: lda msgs,x
        beq prdone
        ora #$80
        jsr COUT
        inx
        bne prchar
prdone: rts

        ifdef W5100
; wzinit: the W5100 reset and given netcfg, socket 0 listening on NETPORT,
; then a wait of about ten seconds, 196,608 polls, for the PC to connect.
wzinit: lda slotx
        ora #<WZDATA
        sta iwput+1
        ldx slotx
        lda #$80
        sta WZMR,x
wireset: lda WZMR,x
        bmi wireset
        lda #$03                ; indirect, with the pointer advancing
        sta WZMR,x
        lda #$00
        ldy #$01
        jsr iwptr
        ldx #0
wicfg:  lda netcfg,x
        jsr iwput
        inx
        cpx #NETCFGLEN
        bne wicfg
        lda #$00                ; RMSR: all 8 KB of receive memory to socket 0;
        ldy #$1A                ; TMSR: 4 KB of transmit memory to socket 0
        jsr iwptr
        lda #$03
        jsr iwput
        lda #$0A
        jsr iwput
        lda #CMCLOSE
        jsr iwcmd
        ldy #SKMR
        jsr iwsock
        lda #$01                ; TCP
        jsr iwput
        ldy #SKPORT
        jsr iwsock
        lda #>NETPORT
        jsr iwput
        lda #<NETPORT
        jsr iwput
        lda #CMOPEN
        jsr iwcmd
        lda #CMLISTEN
        jsr iwcmd
        lda #0
        sta iwtmo
        sta iwtmo+1
        lda #3
        sta iwtmo+2
iwwait: ldy #SKSR
        jsr iwsock
        lda WZDATA,x
        cmp #STESTAB
        beq iwdone
        inc iwtmo
        bne iwwait
        inc iwtmo+1
        bne iwwait
        dec iwtmo+2
        bne iwwait
iwdone: rts

; iwcmd: the command in A to socket 0, and the wait until the chip takes it.
iwcmd:  pha
        ldy #SKCR
        jsr iwsock
        pla
        jsr iwput
icwait: ldy #SKCR
        jsr iwsock
        lda WZDATA,x
        bne icwait
        rts

; iwsock: the pointer at socket 0's register Y. iwptr: the pointer at A
; (high) and Y (low). X is slotx after.
iwsock: lda #SKREG
iwptr:  ldx slotx
        sta WZHI,x
        tya
        sta WZLO,x
        rts

; iwput: A at the pointer, which then advances; wzinit sets the slot.
iwput:  sta WZDATA
        rts
        else
; acinit: the 6551 at slot * 16 in X reset, with no interrupts, DTR on and
; SPEED's control byte.
acinit: sta ACIASTAT,x
        lda #$0B
        sta ACIACMD,x
        lda #SPEED
        sta ACIACTL,x
        rts
        endif

; copy: the driver, after the installer, to the buffer.
copy:   lda #<drvimg
        sta SRC
        lda #>drvimg
        sta SRC+1
        lda #0
        sta DST
        lda bufpg
        sta DST+1
        ldx #>DRVLEN
        ldy #0
cpage:  cpx #0
        beq cpart
cpall:  lda (SRC),y
        sta (DST),y
        iny
        bne cpall
        inc SRC+1
        inc DST+1
        dex
        jmp cpage
cpart:  cpy #<DRVLEN
        beq cpdone
        lda (SRC),y
        sta (DST),y
        iny
        jmp cpart
cpdone: rts

; reloc: each byte in the list, an offset in the driver, raised by the
; buffer's page less DRVPAGE.
reloc:  lda #<rltab
        sta SRC
        lda #>rltab
        sta SRC+1
        lda #<RELOCN
        sta rlleft
        lda #>RELOCN
        sta rlleft+1
rlnext: lda rlleft
        ora rlleft+1
        beq rldone
        ldy #0
        lda (SRC),y
        sta DST
        iny
        lda (SRC),y
        clc
        adc bufpg
        sta DST+1
        ldy #0
        lda (DST),y
        clc
        adc bufpg
        sec
        sbc #DRVPAGE
        sta (DST),y
        lda SRC
        clc
        adc #2
        sta SRC
        bcc rlcount
        inc SRC+1
rlcount: lda rlleft
        bne rldec
        dec rlleft+1
rldec:  dec rlleft
        jmp rlnext
rldone: rts

; crctab: CRC-16/XMODEM's tables, low bytes and high, in the buffer's fifth
; and sixth pages, as the program's.
crctab: lda bufpg
        clc
        adc #4
        sta SRC+1
        adc #1
        sta DST+1
        lda #0
        sta SRC
        sta DST
        ldx #0
ctbyte: stx cthi
        lda #0
        sta ctlo
        ldy #8
ctbit:  asl ctlo
        rol cthi
        bcc ctnext
        lda ctlo
        eor #$21
        sta ctlo
        lda cthi
        eor #$10
        sta cthi
ctnext: dey
        bne ctbit
        txa
        tay
        lda ctlo
        sta (SRC),y
        lda cthi
        sta (DST),y
        inx
        bne ctbyte
        rts

srslot: .byte 0
slotx:  .byte 0
dslot:  .byte 0
bufpg:  .byte 0
rlleft: .byte 0, 0
ctlo:   .byte 0
cthi:   .byte 0
pdsave: .byte 0, 0, 0, 0, 0, 0
pgheard: .byte 0
        ifdef W5100
iwtmo:  .byte 0, 0, 0
netcfg: .ds NETCFGLEN            ; the gateway, mask, MAC address and address, from LinkProgram
        endif

msgs:
msgok:   .text "CASSOLINK DRIVES IN SLOT "
        .byte 0
msgport: .text "CASSOLINK: NO SERIAL PORT"
        .byte 0
msgslot: .text "CASSOLINK: NO FREE SLOT"
        .byte 0
msgmem:  .text "CASSOLINK: NO MEMORY"
        .byte 0
msgnc:   .text "CASSOLINK ISN'T CONNECTED"
        .byte 0

drvimg:
rltab    = drvimg + DRVLEN

        endif
