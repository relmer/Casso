; Casso's CassoLink: the shim.
;
; Resident at $3A00, below the program's first table at $4000. It sets the
; 6551 to its speed, sends Ready with no program loaded, and takes the
; reply. Load program brings the program as Sector data packets, one page
; each, the page number in the track field: each page is stored from $0800 up
; and checked against its CRC-16/XMODEM, and the shim sends a bare ACK or NAK
; byte for it. After the last page the shim jumps to the program.
;
; The 6551 control byte for the starting speed is at $3A02 and the speed's
; text, six characters, at $3A06. The host writes both for the link's speed;
; as assembled they are 9,600 baud. At $3A0C is a Wi-Fi modem's dial
; command, ending in a zero byte: when it is not empty, the shim draws the
; target it dials, sends the command and a carriage return, and waits for
; the end of the modem's reply line before its first Ready. The program sets
; bit 7 of the command's first byte before Load program, as the modem is
; connected then.
;
; The 6551's slot is at $3A38: 2 for the //c's port 2, as assembled, 1 for
; its port 1, or a Super Serial Card's slot. The host writes it, and the
; shim sets its own reads and writes of the 6551 from it.
;
; The shim draws its state on the text page: a title, then waiting for the
; PC with the interface below it, the program's loading as a percentage, and
; the version it starts. Each page's percentage is drawn before its ACK,
; since the host sends the next page only after the ACK and the 6551 has
; room for one byte.
;
; NMOS 6502 code throughout. The program finds the 6551 through slotx, which
; the shim sets.
;
; A serial card in the slot with the Pascal 1.1 firmware signature and no
; 6551 is run through its firmware instead: its init, read, write and status
; entries, at the offsets in $Cn0D to $Cn10, called with X at $Cn and Y at
; $n0. The card's switches or firmware set its speed. The byte at $3A39 is
; then $80, and the program calls the firmware through the jumps at $3A3A,
; $3A3D and $3A40, which stay resident.
;
; A IIgs's modem and printer ports have the Super Serial Card's ID byte and
; an 8530 rather than a 6551. For one of them the byte at $3A39 is $C0, the
; three jumps go to the 8530 routines here instead, and the 8530 is set to
; the starting speed. The jump at $3A44 sets it to the speed of another 6551
; control byte, which is also stored as the starting speed, for a start from
; Load program.
;
; The byte at $3A43 is 0 until the startup part runs a IIgs or a //c Plus at
; 1 MHz. Then bit 0 is set for a IIgs, bit 1 for a //c Plus, and bit 7 when
; it was fast; the program restores that speed when CassoLink ends. The W5100
; build has no startup part, and its program slows a IIgs.
;
; The W5100 build, for an Uthernet II, has the same header and address.
; In the dial command's place are the card's address, subnet mask, gateway
; and MAC address, and the TCP port, high byte first; the speed is not used.
; The shim sets the chip from them, assigns all 8 KB of the chip's receive
; memory and 4 KB of its transmit memory to socket 0, and listens on the
; port; Casso Explorer connects to it. Bytes to send are put in the chip's
; transmit memory and sent together, before each wait for a byte, rather
; than one segment per byte. Back from the program's Load program with the
; PC connected, the connection stays open. When the PC disconnects, the shim
; listens again until the PC connects.
;
; The network build, for an original Uthernet's CS8900A or a LANceGS's
; LAN91C96, is at $B000, with NetStack.s assembled after it: neither chip
; has a network stack, and the stack is too large for $3A00. It has the
; W5100 build's header, drawing and loading, and its bytes go as UDP
; datagrams. The byte at $B039 is the chip. The program calls the stack
; through the jumps at $B03A and $B03D, and the universal boot disk through
; those at $B03D, $B040 and $B048. The PC is the sender of the first
; datagram to the port; the announcement is broadcast until one comes.

        ifndef SHIMVER
SHIMVER = 1
        endif

        ifdef NETWORK
W5100 = 1
        endif

; Ready's shim version: a W5100 build sets bit 7 and the network build bits 7
; and 6, so the host sends the program built for the chip whatever the link
; it connected through.
        ifdef NETWORK
READYVER = SHIMVER + $C0
        else
        ifdef W5100
READYVER = SHIMVER + $80
        else
READYVER = SHIMVER
        endif
        endif

ACIADATA = $C088                ; the 6551, + slot * 16
ACIASTAT = $C089
ACIACMD  = $C08A
ACIACTL  = $C08B
RDRF     = $08                  ; status: a byte has arrived
TDRE     = $10                  ; status: the transmitter is free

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
        endif

; CMDREADY, CMDLOAD and CMDDATA are assigned ahead of this source by
; LinkProgram, from CassoLinkCodec::kCommands.
ACK      = $06
NAK      = $15

PROGRAM  = $0800
ZPSAVE   = $3900                ; the machine's zero page, as the shim found it,
                                ; on the page below the shim, which runs to $3FFF
PROGVERLO = $0803               ; the program's version, low byte

ROW0     = $0400                ; the title
ROW2     = $0500                ; the state
ROW4     = $0600                ; the interface, below a blank row

slotx    = $06                  ; the 6551's index, slot * 16, for the program
crclo    = $07                  ; the CRC being computed
crchi    = $08
ptr      = $09                  ; and $0A: where the page goes
pages    = $0B                  ; pages in the program
page     = $0C                  ; the page being received
gotlo    = $0D                  ; the CRC it came with
gothi    = $0E
envchk   = $0F
envcmd   = $10
prodlo   = $11                  ; the percentage's numerator
prodhi   = $12
quot     = $13                  ; the percentage
num      = $14                  ; putdec: the value left
digit    = $15
lead     = $16                  ; putdec: nonzero once a digit is drawn
tmolo    = $17                  ; getbto: polls left, and $18
tmohi    = $18
psavx    = $19                  ; the firmware's getbto and putb: X and Y as they came
psavy    = $1A
        ifdef W5100
rxrd     = $19                  ; and $1A: the next byte to read, as Sn_RX_RD counts
rxn      = $1B                  ; and $1C: bytes received and not yet read
txwr     = $1D                  ; and $1E: where the next byte goes, as Sn_TX_WR counts
txn      = $1F                  ; bytes put since the last SEND
savx     = $20                  ; getbto and putb: X and Y as they came
savy     = $21
        endif
        ifdef NETWORK
ntxn     = $1D                  ; and $1E: bytes put and not yet sent
        endif

        ifdef NETWORK
        .org $B000
        else
        .org $3A00
        endif

        sei
        ifndef W5100
ctlop:
        endif
        lda #$1E                ; $3A02: 8 data bits, 1 stop bit, 9,600 baud
        jmp start
speedtxt: .text "9600  "        ; $3A06: the speed, six characters
dialtxt: .ds 40                  ; $3A0C: the modem's dial command, or empty
zpsaved: .byte 0                 ; $3A34: nonzero once the machine's state is saved
oldreset: .byte 0, 0, 0          ; $3A35: the reset vector and its check byte
slot:   .byte 2                  ; $3A38: the 6551's slot
        ifndef W5100
pascal: .byte 0                  ; $3A39: $80 for a card run through its firmware, $C0 for a IIgs's port
hstat:  jmp pstat                ; $3A3A: its status entry, with the request in A,
hread:  jmp pread                ; $3A3D: its read entry,
hwrite: jmp pwrite               ; $3A40: and its write entry, X and Y changed
        else
        ifdef NETWORK
netchip: .byte 0                 ; $B039: 1 for a CS8900A, 2 for a LAN91C96
        jmp nsend                ; $B03A: X and Y bytes at TXDATA sent as a datagram
        jmp nrecv                ; $B03D: a datagram within A seconds, at RXDATA
        jmp nsboot               ; $B040: the card set up, and an address for 0.0.0.0
        else
        .ds 10                   ; $3A39: the 6551 build's firmware entries
        endif
        endif
machspd: .byte 0                 ; $3A43: 0 until slowed; bit 0 for a IIgs, bit 1 for a //c Plus, bit 7 when fast
        ifdef NETWORK
rxlen:  .word 0                  ; $B044: the length of the datagram nrecv received
        .byte 0
booted: .byte 0                  ; $B047: nonzero once the card is set up
        jmp announce             ; $B048: the announcement broadcast
        endif
        ifndef W5100
        jmp sccspd               ; $3A44: a IIgs's port set to the speed in A
booted: .byte 0                  ; $3A47: nonzero once the startup part has run
        endif

        ifdef W5100
; The first start saves the machine's zero page at ZPSAVE and its reset
; vector, for the program to put back when CassoLink ends. A bootstrap or a
; boot disk has zpsaved at 0; the program's Load program, back to the shim,
; finds it set and saves nothing.
        ifdef NETWORK
; The first start sets up the card, and takes an address from a DHCP server
; for an address of 0.0.0.0. Back from the program's Load program, the card
; and the PC are known already.
start:  pha                     ; the control byte, not used
        cld
        lda #0
        sta rxn
        sta rxn+1
        sta ntxn
        sta ntxn+1
        lda #<TXDATA
        sta pbst+1
        lda #>TXDATA
        sta pbst+2
        lda slot
        asl a
        asl a
        asl a
        asl a
        sta slotx
        pla
        jsr home
        lda booted
        bne ready
        jsr zpkeep
        ldx #msgdhcp-msgs
        jsr drawstate
nsfirst: jsr nsboot
        bcs nsfirst
        else
start:  pha                     ; the control byte, not used
        cld
        jsr zpkeep
        lda slot
        asl a
        asl a
        asl a
        asl a
        sta slotx
        pla
        jsr home
        jsr wzstart
        endif
        else
; The first start runs the startup part, after the resident code, which the
; program's tables are built over: it saves the machine's state, finds the
; interface and sets it up, and dials a modem. A start after that, from the
; program's Load program, sets the interface to the starting speed again.
start:  pha                     ; the control byte, for the interface
        cld
        lda booted
        bne restart
        jmp startup
restart: lda slot
        asl a
        asl a
        asl a
        asl a
        sta slotx
        pla
        bit pascal
        bpl rsacia
        bvc rshome              ; a card run through its firmware sets its speed
        jsr sccspd
        jmp rshome
rsacia: jsr fixctl
        ldx slotx
        sta ACIACTL,x
        lda #$0B                ; DTR on, no parity, no interrupts
        sta ACIACMD,x
rshome: jsr home
        endif

ready:  ldx #msgwait-msgs
        jsr drawstate
        ifdef W5100
        lda #0                  ; the address, a byte at a time, then the port
        sta page                ; free until the program's pages come
wdip:   ldx page
        lda dialtxt,x
        jsr putdec
        inc page
        lda page
        cmp #4
        beq wdport
        lda #$AE                ; a period
        sta ROW2,y
        iny
        bne wdip
wdport: lda #$BA                ; a colon
        sta ROW2,y
        iny
        jsr putport
        ifdef NETWORK
        jsr nswait
        else
        jsr wzwait
        endif
        else
        ldx #4                  ; a card run through its firmware, by name alone,
        bit pascal              ; and a IIgs's port as SERIAL PORT 2
        bpl rdacia
        bvc rdname
        ldx #2
        bne rdmodem
rdacia: ldx #0                  ; the interface, as the universal disk lists it:
        lda $FBB3               ; a card or a //c's port, by cable or through
        eor #$06                ; a Wi-Fi modem, as SSC, SLOT 2, 115200. A //c
        ora $FBC0               ; has $06 at $FBB3 and $00 at $FBC0
        bne rdmodem
        ldx #2
rdmodem: lda dialtxt
        beq rdname
        inx
rdname: lda ifnames,x
        tax
        ldy #0
rdtext: lda msgs,x
        beq rdslot
        ora #$80
        sta ROW4,y
        iny
        inx
        bne rdtext
rdslot: lda slot
        ora #$B0
        sta ROW4,y
        iny
        bit pascal              ; a card run through its firmware sets its speed
        bpl rdspeed
        bvc rddone
rdspeed:
        lda #$AC                ; a comma, and the row is blank, so a column
        sta ROW4,y              ; skipped is a space
        iny
        iny
        ldx #0
spdtext: lda speedtxt,x
        ora #$80
        sta ROW4,y
        iny
        inx
        cpx #6
        bne spdtext
rddone:
        endif
        ldx #0
sendrdy: lda readypkt,x
        jsr putb
        inx
        cpx #readyend-readypkt
        bne sendrdy

        jsr getenv
        bcs ready
        cmp #CMDLOAD
        bne ready
        jsr getb                ; the page count
        sta pages
        jsr getb                ; its EOR, the same byte
        cmp pages
        beq loadpg
toready: jmp ready              ; out of a branch's range

loadpg: jsr getenv
        bcs toready
        cmp #CMDDATA
        bne toready
        jsr getbto              ; the page number
        bcs badpg
        sta page
        cmp pages               ; a page at or past the count gets a NAK,
        bcs badpg               ; so a damaged number never writes over the shim
        clc
        adc #>PROGRAM
        sta ptr+1
        jsr getbto              ; the sector field, not used
        bcs badpg
        ldy #0
        sty ptr
        sty crclo
        sty crchi
data:   jsr getbto              ; stored as it arrives: at 115,200 baud a byte
        bcs badpg               ; comes every 89 cycles, too few for the CRC
        sta (ptr),y
        iny
        bne data
        jsr getbto
        bcs badpg
        sta gotlo
        jsr getbto
        bcs badpg
        sta gothi
        jsr getbto              ; the payload's EOR; the CRC checks the page
        bcs badpg
pagecrc: lda (ptr),y              ; the CRC, once the page is in
        jsr crcbyte
        iny
        bne pagecrc

        lda crclo
        cmp gotlo
        bne badpg
        lda crchi
        cmp gothi
        bne badpg
        jsr showpct
        lda #ACK
        jsr putb
        ldx page
        inx
        cpx pages
        bne loadpg
        ldx #msgstart-msgs
        jsr drawstate
        lda PROGVERLO
        jsr putdec
        ifdef W5100
        jsr flush               ; the last ACK sent, and the bytes read given
        jsr rxdone              ; back: the program starts from the chip's
        endif
        jmp PROGRAM             ; own pointers

; A page cut short, by a byte lost on the line, ends in a timeout rather than
; a wait for good; the NAK has the host send it again, and the shim takes it
; from its envelope.
badpg:  lda #NAK                ; the host sends the page again
        jsr putb
        jmp loadpg


; fixctl: the 6551 control byte in A with rate 1, which indicates 230,400
; baud on a IIgs's port, as rate 0, 115,200 baud, the fastest a 6551 has.
fixctl: pha
        and #$0F
        cmp #$01
        bne fcpull
        pla
        and #$F0
        rts
fcpull: pla
        rts

; zpkeep: the machine's zero page saved at ZPSAVE and its reset vector, for
; the program to put back when CassoLink ends, unless they are saved
; already: a bootstrap or a boot disk has zpsaved at 0, and the universal
; disk saves them itself.
zpkeep: lda zpsaved
        bne zkdone
        ldx #0
zpsave: lda $00,x
        sta ZPSAVE,x
        inx
        bne zpsave
        ldx #2
rvsave: lda $03F2,x
        sta oldreset,x
        dex
        bpl rvsave
        inc zpsaved
zkdone: rts

; home: the text page's rows cleared and the title drawn. Each 128 bytes of
; the page are three rows and 8 bytes off the screen, the screen holes, where
; the firmware stores a serial port's command character, echo and speed, and
; the 80-column mode. Clearing them breaks the port and DOS after CassoLink
; ends, so only the rows are cleared.

home:   lda #$A0
        ldy #$77
hmclear: sta $0400,y
        sta $0480,y
        sta $0500,y
        sta $0580,y
        sta $0600,y
        sta $0680,y
        sta $0700,y
        sta $0780,y
        dey
        bpl hmclear
        ldy #0
        ldx #0
hmtitle: lda title,x
        beq hmdone
        ora #$80
        sta ROW0,y
        iny
        inx
        bne hmtitle
hmdone: rts


; drawstate: the state's rows cleared and the message at msgs+X drawn from
; column 0. Y is the column after it.

drawstate:   ldy #39
        lda #$A0
shclear: sta ROW2,y
        sta ROW4,y
        dey
        bpl shclear
        iny
shtext: lda msgs,x
        beq shdone
        ora #$80
        sta ROW2,y
        iny
        inx
        bne shtext
shdone: rts


; showpct: the loading message and (page + 1) * 100 / pages, then a percent
; sign.

showpct: ldx #msgload-msgs
        jsr drawstate
        lda #0
        sta prodlo
        sta prodhi
        sta quot
        ldx page
        inx
spmul:  clc
        lda prodlo
        adc #100
        sta prodlo
        bcc spmul2
        inc prodhi
spmul2: dex
        bne spmul
spdiv:  lda prodlo
        sec
        sbc pages
        tax
        lda prodhi
        sbc #0
        bcc spdone
        sta prodhi
        stx prodlo
        inc quot
        bne spdiv
spdone: lda quot
        jsr putdec
        lda #$A5                ; a percent sign
        sta ROW2,y
        rts


; putdec: A in decimal, without leading zeros, on the state row from Y.

putdec: sta num
        lda #0
        sta lead
        ldx #2
pdloop: lda #0
        sta digit
pdsub:  lda num
        cmp pdtab,x
        bcc pdout
        sbc pdtab,x
        sta num
        inc digit
        bne pdsub
pdout:  lda digit
        ora lead
        bne pdput
        cpx #0
        bne pdnext
pdput:  lda digit
        ora #$B0
        sta ROW2,y
        sta lead
        iny
pdnext: dex
        bpl pdloop
        rts

pdtab:  .byte 1, 10, 100


; getenv: an envelope, skipping bytes until a start byte. A is the command,
; and the carry is set when the envelope's check fails. A 6551 drops a byte that
; comes before the last one is read. After a packet sent while the shim draws,
; the first byte read is that packet's start byte, and the next is the start of
; a new packet. No packet for the shim is $C1 bytes long, so a second start byte
; is always the start of a packet.

getenv: jsr getb
        cmp #$C1
        bne getenv
        sta envchk
gestart: jsr getb               ; length low
        cmp #$C1
        beq gestart
        ldx #2
        bne gehave              ; always
genext: jsr getb                ; length high, command
gehave: sta envcmd
        eor envchk
        sta envchk
        dex
        bpl genext
        jsr getb                ; check
        cmp envchk
        clc
        beq geok
        sec
geok:   lda envcmd
        rts


; crcbyte: CRC-16/XMODEM of A into crclo and crchi. X is overwritten.

crcbyte: eor crchi
        sta crchi
        ldx #8
crcbit: asl crclo
        rol crchi
        bcc crcnext
        lda crchi
        eor #$10
        sta crchi
        lda crclo
        eor #$21
        sta crclo
crcnext: dex
        bne crcbit
        rts


; getb and putb: one byte in or out through the 6551. A is the byte.

getb:   jsr getbto
        bcs getb
        rts

        ifdef W5100
        ifdef NETWORK
; getbto: getb with a time limit of about a second; the bytes put are sent
; first. The carry is set when no byte comes. X and Y are saved and restored.
getbto: stx savx
        sty savy
gtnext: lda rxn
        ora rxn+1
        bne gtread
        jsr flush
        lda #1
        jsr nrecv
        bcs gtnone
        lda rxlen
        sta rxn
        lda rxlen+1
        sta rxn+1
        lda #<RXDATA
        sta gtld+1
        lda #>RXDATA
        sta gtld+2
        jmp gtnext              ; a datagram with no payload is passed over
gtnone: ldx savx
        ldy savy
        sec
        rts
gtread:
gtld:   lda RXDATA
        inc gtld+1
        bne gtcount
        inc gtld+2
gtcount: pha
        lda rxn
        bne gtdec
        dec rxn+1
gtdec:  dec rxn
        pla
        ldx savx
        ldy savy
        clc
        rts

; putb: A after the bytes put, sent with the next wait for a byte, or once
; LINKMAX bytes are waiting. X and Y are saved and restored.
putb:   stx savx
        sty savy
pbst:   sta TXDATA
        inc pbst+1
        bne pbcount
        inc pbst+2
pbcount: inc ntxn
        bne pbfull
        inc ntxn+1
pbfull: lda ntxn+1
        cmp #>LINKMAX
        bcc pbdone
        jsr flush
pbdone: ldx savx
        ldy savy
        rts

; flush: the bytes put, sent to the PC as a datagram.
flush:  lda ntxn
        ora ntxn+1
        beq fldone
        ldx ntxn
        ldy ntxn+1
        jsr nsend
        lda #0
        sta ntxn
        sta ntxn+1
        lda #<TXDATA
        sta pbst+1
        lda #>TXDATA
        sta pbst+2
fldone: rts

; rxdone: no bytes are returned to the chip, as each datagram is read from
; RXDATA.
rxdone: rts
        else
; getbto: getb with a time limit of about a second, 16,384 polls of the
; chip; the bytes put are sent first. The carry is set when no byte comes.
; With the PC gone, the shim waits for it again. X and Y are saved and
; restored.
getbto: stx savx
        sty savy
        lda rxn
        ora rxn+1
        bne gtread
        jsr flush
        lda #0
        sta tmolo
        lda #$C0
        sta tmohi
gtpoll: ldy #SKRXRSR
        jsr wzsock
        lda WZDATA,x
        sta rxn+1
        lda WZDATA,x
        sta rxn
        ora rxn+1
        bne gtread
        inc tmolo
        bne gtpoll
        inc tmohi
        bne gtpoll
        jsr wzstat
        cmp #STESTAB
        beq gtnone
        ldx #$FF
        txs
        jmp ready
gtnone: ldx savx
        ldy savy
        sec
        rts
gtread: lda rxrd+1              ; at $6000 + (Sn_RX_RD & $1FFF)
        and #$1F
        ora #RXMEM
        ldy rxrd
        jsr wzptr
        lda WZDATA,x
        pha
        inc rxrd
        bne gtnext
        inc rxrd+1
gtnext: lda rxn
        bne gtcount
        dec rxn+1
gtcount: dec rxn
        lda rxn
        ora rxn+1
        bne gtgot
        jsr rxdone
gtgot:  pla
        ldx savx
        ldy savy
        clc
        rts

; putb: A into the chip's transmit memory, sent with the next wait for a
; byte, or once 128 bytes are waiting. X and Y are saved and restored.
putb:   stx savx
        sty savy
        pha
        lda txwr+1              ; at $4000 + (Sn_TX_WR & $0FFF)
        and #$0F
        ora #TXMEM
        ldy txwr
        jsr wzptr
        pla
        jsr wzput
        inc txwr
        bne pbcount
        inc txwr+1
pbcount: inc txn
        bpl pbdone
        jsr flush
pbdone: ldx savx
        ldy savy
        rts

; flush: the bytes put, sent, once the chip has sent them all; with no PC
; they are dropped.
flush:  lda txn
        beq fldone
        jsr wzstat
        cmp #STESTAB
        bne fldrop
        ldy #SKTXWR
        jsr wzsock
        lda txwr+1
        jsr wzput
        lda txwr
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
        bne fldrop
flsent: ldy #SKIR
        jsr wzsock
        lda #IRSENDOK
        jsr wzput
        lda #0
        sta txn
fldone: rts
fldrop: jmp wzsync

; rxdone: the bytes read given back to the chip, Sn_RX_RD and RECV.
rxdone: ldy #SKRXRD
        jsr wzsock
        lda rxrd+1
        jsr wzput
        lda rxrd
        jsr wzput
        lda #CMRECV
        jmp wzcmd

; wzstart: the chip reset and set from the header, and socket 0 listening;
; or, back from the program with the PC connected, left as it is.
wzstart: lda slotx
        ora #<WZDATA            ; each write of the data is absolute, as an
        sta wzput+1             ; indexed store reads it first, which would
        ldx slotx               ; advance the pointer
        lda #$03                ; indirect, with the pointer advancing
        sta WZMR,x
        jsr wzstat
        cmp #STESTAB
        beq wzsync
        lda #$80
        sta WZMR,x
wzreset: lda WZMR,x
        bmi wzreset
        lda #$03
        sta WZMR,x
        ldy #$01                ; the gateway, mask, MAC address and address
        lda #$00
        jsr wzptr
        ldx #0
wzcfg:  ldy cfgtab,x
        lda dialtxt,y
        jsr wzput
        inx
        cpx #cfgend-cfgtab
        bne wzcfg
        ldy #$1A                ; RMSR: all 8 KB of receive memory to socket 0;
        lda #$00                ; TMSR: 4 KB of transmit memory to socket 0
        jsr wzptr               ; and 4 KB to socket 1, which a universal
        lda #$03                ; disk sends its announcements on
        jsr wzput
        lda #$0A
        jsr wzput

; wzlisten: socket 0 closed, opened for TCP on the header's port, and
; listening.
wzlisten: lda #CMCLOSE
        jsr wzcmd
        ldy #SKMR
        jsr wzsock
        lda #$01                ; TCP
        jsr wzput
        ldy #SKPORT
        jsr wzsock
        lda dialtxt+18
        jsr wzput
        lda dialtxt+19
        jsr wzput
        lda #CMOPEN
        jsr wzcmd
        lda #CMLISTEN
        jsr wzcmd

; wzsync: where the chip's pointers are, with nothing read or put.
wzsync: ldy #SKTXWR
        jsr wzsock
        lda WZDATA,x
        sta txwr+1
        lda WZDATA,x
        sta txwr
        ldy #SKRXRD
        jsr wzsock
        lda WZDATA,x
        sta rxrd+1
        lda WZDATA,x
        sta rxrd
        lda #0
        sta rxn
        sta rxn+1
        sta txn
        rts

; wzwait: until the PC connects. A socket that stops listening, as when the
; PC disconnects, listens again after about half a second.
wzwait: jsr wzstat
        cmp #STESTAB
        beq wwdone
        cmp #STLISTEN
        beq wzwait
        cmp #STSYNRCV
        beq wzwait
        lda #0
        sta tmolo
        sta tmohi
wwpause: inc tmolo
        bne wwpause
        inc tmohi
        bne wwpause
        jsr wzlisten
        jmp wzwait
wwdone: rts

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

; wzsock: the pointer at socket 0's register Y. X is slotx.
wzsock: lda #SKREG

; wzptr: the pointer at A (high) and Y (low). X is slotx.
wzptr:  ldx slotx
        sta WZHI,x
        tya
        sta WZLO,x
        rts

; wzput: A at the pointer, which then advances; wzstart sets the address.
wzput:  sta WZDATA
        rts

        endif

; putport: the header's port in decimal, without leading zeros, on the
; state row from Y.
putport: lda dialtxt+18
        sta prodhi
        lda dialtxt+19
        sta prodlo
        lda #0
        sta lead
        ldx #4
ppdigit: lda #0
        sta digit
ppsub:  lda prodlo
        sec
        sbc pptablo,x
        sta quot
        lda prodhi
        sbc pptabhi,x
        bcc ppout
        sta prodhi
        lda quot
        sta prodlo
        inc digit
        bne ppsub
ppout:  lda digit
        ora lead
        bne ppput
        cpx #0
        bne ppnext
ppput:  lda digit
        ora #$B0
        sta ROW2,y
        sta lead
        iny
ppnext: dex
        bpl ppdigit
        rts

pptablo: .byte <1, <10, <100, <1000, <10000
pptabhi: .byte >1, >10, >100, >1000, >10000

; The header's network, from the dial command's place, in the order of the
; chip's registers from $0001: GAR, SUBR, SHAR and SIPR.
cfgtab: .byte 8, 9, 10, 11, 4, 5, 6, 7, 12, 13, 14, 15, 16, 17, 0, 1, 2, 3
cfgend:

        else
; getbto: getb with a time limit of about a second: 65,536 polls of 16
; cycles, or through a card's firmware 8,192 polls of its status call. The
; carry is set when no byte comes. Y is restored. A IIgs's port is polled
; here as a 6551 is, with sccspd setting the reads and the bits for its
; 8530: the firmware calls take about 130 cycles a byte at 1 MHz, and a byte
; comes every 89 at 115,200 baud.
getbto: lda #0
        sta tmolo
        sta tmohi
        bit pascal
        bvs gtwait
        bmi gtpas
gtwait:
gtstat: lda ACIASTAT
gtmask: and #RDRF
        bne gtgot
        inc tmolo
        bne gtwait
        inc tmohi
        bne gtwait
        sec
        rts
gtgot:
gtdata: lda ACIADATA
        clc
        rts

putb:   bit pascal
        bvs pbdirect
        bmi pbpas
pbdirect:
        pha
putwait:
pbstat: lda ACIASTAT
pbmask: and #TDRE
        beq putwait
        pla
pbdata: sta ACIADATA
        rts

; gtpas and pbpas: getbto and putb through the card's firmware, X and Y restored.
gtpas:  stx psavx
        sty psavy
        lda #$E0
        sta tmohi
gpwait: lda #1                  ; input ready
        jsr hstat
        bcs gpread
        inc tmolo
        bne gpwait
        inc tmohi
        bne gpwait
        ldx psavx
        ldy psavy
        sec
        rts
gpread: jsr hread
        ldx psavx
        ldy psavy
        clc
        rts

pbpas:  stx psavx
        sty psavy
        pha
ppwait: lda #0                  ; ready for output
        jsr hstat
        bcc ppwait
        pla
        pha
        jsr hwrite
        pla
        ldx psavx
        ldy psavy
        rts

; pstat, pread and pwrite: the card's firmware entry, with A as it came, X
; at $Cn and Y at $n0, as Pascal 1.1 calls take them. A firmware's read and
; write are for text: Apple's sets bit 7 of each byte read, drops a line feed
; and adds one after a return. Each byte goes as two characters instead
; (CassoLinkHost::kTextHigh): $40 plus its high nibble, then $60 plus its low
; nibble, with bit 7 ignored. A character of $40 to $4F starts the byte
; again, so a stray character is passed over.
pread:  jsr prchar
prhigh: asl a
        asl a
        asl a
        asl a
        sta pnib
        jsr prchar
        cmp #$60
        bcc prhigh
        and #$0F
        ora pnib
        rts
prchar: ldx #1
        jsr pcall
        and #$7F
        rts

pwrite: pha
        lsr a
        lsr a
        lsr a
        lsr a
        ora #$40
        jsr pwchar
        pla
        and #$0F
        ora #$60
pwchar: ldx #2
        bne pcall
pstat:  ldx #3
pcall:  pha
        lda pentry,x
        sta pjmp+1
        bit $CFFF               ; the $C800 space freed for the card's ROM: Apple's
        pla                     ; entries jump into it, and the //e's ROM is
                                ; there after a read of $C3xx
pcx:    ldx #$C0
pcy:    ldy #$00
pjmp:   jmp $C000

pentry: .byte 0, 0, 0, 0         ; the init, read, write and status offsets
pnib:   .byte 0                 ; pread: the high nibble

; A IIgs's port, through its 8530. Slot 1's printer port is channel A and
; slot 2's modem port channel B. A read of a channel's command register reads
; register 0 and selects it again; a write selects the register the next
; access of it reads or writes. Reads are indexed by the channel. Writes are
; absolute, set for the port, as an indexed store reads its address first,
; which changes the register selected or reads a byte received.
SCCBCMD  = $C038
SCCBDATA = $C03A

; sstat, sread and swrite: the firmware calls' contract, on the 8530.
; sstat has the carry set when the transmitter is ready, for A of 0, or a
; byte has arrived, for 1; a call when neither is true lasts about 100
; cycles, as a firmware's status call does, since the timeouts here and in
; the program count rounds of it. X and Y are changed.
sstat:  tay
        ldx schan
        lda SCCBCMD,x
        and sbits,y
        bne ssyes
        ldy #11
sspad:  dey
        bne sspad
        clc
        rts
ssyes:  sec
        rts

sread:  ldx schan
srwait: lda SCCBCMD,x
        lsr a                   ; register 0, bit 0: a byte received
        bcc srwait
        lda SCCBDATA,x
        rts

swrite: pha
        ldx schan
swwait: lda SCCBCMD,x
        and #$04                ; register 0, bit 2: the transmit buffer empty
        beq swwait
        pla
swd:    sta SCCBDATA
        rts

; sccspd: the port's 8530 set to the speed of the 6551 control byte in A,
; once the last byte written is sent, with 8 data bits, 1 stop bit, no
; parity, DTR and RTS on and no interrupts; the control byte stored as the
; starting speed. A speed with no time constant here changes nothing. The
; IIgs's 8530 is clocked by a 3.6864 MHz crystal at RTxC: the baud rate
; generator divides it by twice the time constant plus 2, and the channel
; by 16 after that, or straight from RTxC by 32 for 115,200 baud. A 6551
; control byte of rate 1, 50 baud, indicates 230,400, which runs at 115,200.
sccspd: pha
        ldx #1
        lda slotx
        cmp #$20
        bne sschan
        dex
sschan: stx schan
        txa
        clc
        adc #<SCCBCMD
        sta swr1+1
        sta swr2+1
        sta gtstat+1            ; getbto and putb's reads, register 0
        sta pbstat+1
        adc #2
        sta swd+1
        sta gtdata+1
        sta pbdata+1
        lda #$01                ; register 0, bit 0: a byte received
        sta gtmask+1
        lda #$04                ; and bit 2: the transmit buffer empty
        sta pbmask+1
        ldx schan
        lda SCCBCMD,x           ; register 0 selected
sssent: ldx #1
        jsr ssel
        ldx schan
        lda SCCBCMD,x
        lsr a                   ; register 1, bit 0: all sent
        bcc sssent
        pla
        pha
        and #$0F
        ldx #12
ssfind: cmp srates,x
        beq ssfound
        dex
        dex
        bpl ssfind
        pla
        rts
ssfound: pla
        sta ctlop+1
        lda srates+1,x
        ldx #s16-sregs
        ldy #send-sregs
        cmp #$FE                ; a time constant, for the generator
        bcc sstc
        lsr a                   ; straight from RTxC: $FF by 32, $FE by 16
        lda #$84
        bcs ssclock
        lda #$44
ssclock: sta sregs+1
        ldx #0
        ldy #s16-sregs
sstc:   sta s16tc
        sty stend
ssreg:  stx ssx
        lda sregs+1,x
        pha
        lda sregs,x
        tax
        pla
        jsr ssel
swr2:   sta SCCBCMD
        ldx ssx
        inx
        inx
        cpx stend
        bne ssreg
        rts

; ssel: register X selected.
ssel:
swr1:   stx SCCBCMD
        rts

sbits:  .byte $04, $01          ; register 0: the transmit buffer empty, a byte received
; Each 6551 rate's time constant: $FF for 115,200 baud, straight from RTxC,
; and for 230,400, which runs at 115,200 as on a 6551: a byte comes every 44
; cycles at 230,400, and getbto takes about 50 at 1 MHz.
srates: .byte $00, $FF, $01, $FF, $0F, 4, $0E, 10, $0C, 22, $0A, 46, $08, 94
; Each register and its value, for 115,200 baud and then for the others: the
; clock mode, the generator off or the time constant and the generator on,
; the clocks' source, no interrupts, and the receiver and transmitter on.
sregs:  .byte 4, $84, 14, $00, 11, $80, 1, $00, 3, $C1, 5, $EA
s16:    .byte 4, $44, 12
s16tc:  .byte 0
        .byte 13, $00, 14, $01, 11, $D0, 1, $00, 3, $C1, 5, $EA
send:
schan:  .byte 0                 ; the port's channel: 0 for B, 1 for A
stend:  .byte 0                 ; sccspd: the end of the registers written
ssx:    .byte 0                 ; sccspd: the register's offset
        endif


title:  .text "CASSOLINK LOADER V1."  ; the loader's version, 1 and the shim's
        .byte $30 + SHIMVER / 10, $30 + SHIMVER - SHIMVER / 10 * 10
        .byte 0
msgs:
        ifdef W5100
msgwait: .text "WAITING FOR PC AT "      ; and the address and port, to 39 columns
        .byte 0
        ifdef NETWORK
msgdhcp: .text "GETTING AN ADDRESS"
        .byte 0
        endif
        else
msgwait: .text "WAITING FOR THE PC ON:"
        .byte 0
msgssc: .text "SSC, SLOT "
        .byte 0
msgsscm: .text "WI-FI MODEM, SLOT "
        .byte 0
msgport: .text "SERIAL PORT "
        .byte 0
msgportm: .text "WI-FI MODEM, PORT "
        .byte 0
msgpas: .text "PASCAL FIRMWARE CARD, SLOT "
        .byte 0
        endif
msgload: .text "LOADING PROGRAM "
        .byte 0
msgstart: .text "STARTING VERSION "
        .byte 0
        ifndef W5100
msgdial: .text "DIALING "
        .byte 0

; The interface's name by card or port, then cable or modem. After the
; text, as the assembler sizes a forward reference in .byte wrongly.
ifnames: .byte msgssc-msgs, msgsscm-msgs, msgport-msgs, msgportm-msgs, msgpas-msgs
        endif

; Ready with no program: version 0, the shim's version, no drives.
readypkt: .byte $C1, $04, $00, CMDREADY, $C1 ^ $04 ^ $00 ^ CMDREADY
          .byte $00, $00, READYVER, $00
          .byte $00 ^ $00 ^ READYVER ^ $00
readyend:

        ifndef W5100
; ---------------------------------------------------------------------------
; The startup part: run once, then built over by the program's tables, which
; start at $4000. Only the resident code before it must end below $4000.
; ---------------------------------------------------------------------------

; startup: the machine's state saved, the interface found and set up, and a
; modem dialed, then Ready. Run once, from the first start.
startup: jsr slow
        inc booted
        jsr zpkeep
        lda slot
        asl a
        asl a
        asl a
        asl a
        sta slotx
        jsr pasinit             ; a card without a 6551 driver here
        bcc acinit
        pla                     ; the control byte, set by pasinit for a IIgs's port
        jsr home
        jmp ready
acinit: lda slotx
        ora #<ACIADATA          ; each read and write of the 6551 is absolute,
        sta gtdata+1            ; set here for the slot
        sta pbdata+1
        ora #1
        sta gtstat+1
        sta pbstat+1
        pla
        jsr fixspd
        lda ctlop+1
        ldx slotx
        sta ACIACTL,x
        lda #$0B                ; DTR on, no parity, no interrupts
        sta ACIACMD,x
        jsr home

        lda dialtxt             ; bit 7 of its first byte is set once the modem
        beq sudone              ; is connected, as back from Load program
        bmi sudone
        ldx #msgdial-msgs       ; the target, as the command has it after ATDT
        jsr drawstate           ; and its spaces, in capitals and to 40 columns
        ldx #4
dlskip: lda dialtxt,x
        cmp #$20
        bne dltarget
        inx
        bne dlskip
dltarget: lda dialtxt,x
        beq dlsend
        cmp #$61
        bcc dlcaps
        and #$DF
dlcaps: ora #$80
        sta ROW2,y
        inx
        iny
        cpy #40
        bne dltarget
dlsend: ldx #0
dial:   lda dialtxt,x
        beq dialed
        jsr putb
        inx
        bne dial
dialed: lda #$0D
        jsr putb
modemreply: jsr getb               ; the modem's reply line, such as CONNECT,
        cmp #$0A               ; ends in a line feed; Ready waits for it
        bne modemreply
sudone: jmp ready

s115200: .text "115200"

; fixspd: the control byte in A run through fixctl and stored as the
; starting speed: 230,400 baud runs at 115,200 on a 6551 and on a IIgs's
; port, and 115200 is drawn on the waiting screen. X is changed.
fixspd: jsr fixctl
        cmp ctlop+1
        beq fsdone
        sta ctlop+1
        ldx #5
fstext: lda s115200,x
        sta speedtxt,x
        dex
        bpl fstext
fsdone: rts

; is6551: the carry set when the 6551 control register at Y, slot * 16,
; reads back two values written to it, as a 6551's does; it is then put back.
; A card with another serial chip, or none there, reads back something else.
is6551: lda ACIACTL,y
        pha
        lda #$1E
        sta ACIACTL,y
        cmp ACIACTL,y
        bne i51no
        lda #$11
        sta ACIACTL,y
        cmp ACIACTL,y
        bne i51no
        pla
        sta ACIACTL,y
        sec
        rts
i51no:  pla
        sta ACIACTL,y
        clc
        rts

; pasinit: for a card in the slot with the Pascal 1.1 signature, $38, $18
; and $01 at $Cn05, $Cn07 and $Cn0B, an ID byte at $Cn0C of a serial card's
; or a modem's class, 3 or 4 in its high nibble, and no 6551: its entries
; set, its init called and pascal set, with the carry set; otherwise the
; carry clear. A Super Serial Card and a //c's port have a 6551. A IIgs's
; port has the Super Serial Card's ID byte, $31, and an 8530 instead: pascal
; is $C0 for it, the jumps go to the 8530 routines, and the 8530 is set to
; the starting speed rather than the firmware's init called. A //e's
; 80-column firmware, of class 8, is passed over.
pasinit: lda slot
        ora #$C0
        sta ptr+1
        sta pcx+1
        sta pjmp+2
        lda #0
        sta ptr
        sta pascal
        ldy #$05
        lda (ptr),y
        cmp #$38
        bne pinone
        ldy #$07
        lda (ptr),y
        cmp #$18
        bne pinone
        ldy #$0B
        lda (ptr),y
        cmp #$01
        bne pinone
        ldy #$0C                ; a serial card's or a modem's class, in the
        lda (ptr),y             ; ID byte's high nibble
        and #$F0
        cmp #$30
        beq pinclass
        cmp #$40
        bne pinone
pinclass:
        ldy slotx               ; a card or port with a 6551 is driven as the SSC is
        jsr is6551
        bcs pinone
        lda slotx
        sta pcy+1
        ldx #0
        ldy #$0D
pincopy: lda (ptr),y
        sta pentry,x
        iny
        inx
        cpx #4
        bne pincopy
        lda #$80
        sta pascal
        ldy #$0C
        lda (ptr),y
        cmp #$31
        bne pinit
        jsr isgs
        bcs pinit
        lda #$C0
        sta pascal
        ldx #8
pijump: lda scjumps,x
        sta hstat,x
        dex
        bpl pijump
        lda ctlop+1
        jsr fixspd
        lda ctlop+1
        jsr sccspd
        sec
        rts
pinit:  ldx #0                  ; init
        jsr pcall
        sec
        rts
pinone: clc
        rts

; slow: a IIgs or a //c Plus at 1 MHz, as every wait in the program is counted
; in cycles. The machine and its speed go in machspd when it is 0. Other
; machines have the speaker at $C036 and nothing at $C05A, so those are
; touched only on a IIgs and a //c Plus. A and X are changed.
slow:   lda $FBB3
        cmp #$06
        bne slno
        lda $FBC0
        bne slgs
        lda $FBBF               ; a //c Plus: $00 at $FBC0 and ROM 05 at $FBBF
        cmp #$05
        bne slno
        lda #$5A                ; $5A four times unlocks the accelerator
        ldx #4
slopen: sta $C05A
        dex
        bne slopen
        lda $C05B               ; bit 4 set when it is off
        and #$10
        eor #$10
        asl a
        asl a
        asl a
        ora #2
        ldx machspd
        bne sloff
        sta machspd
sloff:  sta $C05A               ; $02 or $82: off
        lda #$A5                ; locked
        sta $C05A
        rts
slgs:   jsr isgs
        bcs slno
        lda $C036               ; the speed register: bit 7 for fast
        and #$80
        ora #1
        ldx machspd
        bne slgsoff
        sta machspd
slgsoff: lda $C036
        and #$7F
        sta $C036
slno:   rts

; isgs: the carry clear on a IIgs: an enhanced //e's identification bytes,
; and an ID call at $FE1F that clears the carry, where a //e has an RTS.
isgs:   lda $FBB3
        cmp #$06
        bne isno
        lda $FBC0
        cmp #$E0
        bne isno
        sec
        jmp $FE1F
isno:   sec
        rts

scjumps: jmp sstat
        jmp sread
        jmp swrite
        endif
