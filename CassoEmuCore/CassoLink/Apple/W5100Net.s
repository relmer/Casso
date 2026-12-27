; ---------------------------------------------------------------------------
; Casso's CassoLink: the slot checks and the W5100 code that the universal
; boot disk's first stage and the virtual drives' installer both have.
;
; LinkProgram assembles this after Universal.s, and after VirtualDrive.s for
; the installer. That source defines:
;
;   W5NET    the network block: the address, mask, gateway, MAC address and
;            port, high byte first, at the NT offsets below
;   ptr      two bytes of the zero page
;   scslot   the slot to check, for isnet, ispas, isdisk and isw5100
;   w5slot   the W5100's slot
;
; and a byte for each of slotx, count, tmolo, tmohi, offlo, offhi, remlo,
; remhi, optcode, optlen, msgtype, tries, skpage, txbase, savx, savy, dhtype
; and good. The first stage has these in the zero page. The installer runs
; under BASIC.SYSTEM, so there they are in the installer itself.
;
; To set up a card: w5chip, then dhcp when isaddr sets Z, then w5addr,
; w5listen and w5open. Each call of announce is one broadcast.
;
; NMOS 6502 code throughout.
; ---------------------------------------------------------------------------

NTADDR   = 0                    ; the network block: address,
NTMASK   = 4                    ; subnet mask,
NTGW     = 8                    ; gateway,
NTMAC    = 12                   ; MAC address,
NTPORT   = 18                   ; and port, high byte first

WZMR     = $C084                ; the W5100, + slot * 16
WZHI     = $C085
WZLO     = $C086
WZDATA   = $C087
WZRTR    = $0017                ; its retry time register,
WZRTR0   = $07D0                ; and that register's value after a reset
SKMR     = $00                  ; a socket's registers
SKCR     = $01
SKIR     = $02
SKSR     = $03
SKPORT   = $04
SKDIPR   = $0C
SKTXWR   = $24
SKRXRSR  = $26
SKRXRD   = $28
CMOPEN   = $01
CMLISTEN = $02
CMCLOSE  = $10
CMSEND   = $20
CMRECV   = $40
STLISTEN = $14
STSYNRCV = $16
STESTAB  = $17
IRSENT   = $18                  ; SEND_OK or TIMEOUT
ANNSIZE  = 22                   ; an announcement's bytes,
ANNPORT  = 6510                 ; where the announcements go,
ANNFROM  = 6511                 ; and the port they come from: in Casso, a
                                ; port the guest opens is opened on the PC
DHWAIT   = $A0                  ; polls for a DHCP reply, in 256s

; isnet: the carry set for a LAN91C96 in scslot, by its bank select
; register's high byte, $33, with A 2; or for a CS8900A, by its product ID
; at PacketPage 0, $630E, with A 1. After a reset the PacketPage pointer is
; at 0, read as $3000 on a CS8900A and as $0000 in AppleWin, so the ID is
; read first with nothing written. Otherwise the pointer is written only once
; its bits 14 to 12 read as 011, so a 6551 there, whose command and control
; registers are at the same offsets, is not changed.
isnet:  lda scslot
        asl a
        asl a
        asl a
        asl a
        tay
        lda $C08F,y
        cmp #$33
        bne incs
        lda #2
        rts
incs:   lda $C08C,y
        cmp #$0E
        bne inptr
        lda $C08D,y
        cmp #$63
        beq incsok
inptr:  lda $C08B,y
        and #$70
        cmp #$30
        bne innone
        lda #0
        sta $C08A,y
        sta $C08B,y
        lda $C08C,y
        cmp #$0E
        bne innone
        lda $C08D,y
        cmp #$63
        bne innone
incsok: lda #1
        sec
        rts
innone: clc
        rts

yes:    sec
        rts
no:     clc
        rts

; ispas, isdisk and isw5100: the carry set when scslot has a card with the
; Pascal 1.1 signature of a serial card's or a modem's class, a Disk II, or
; a W5100.
ispas:  jsr romptr
        ldy #$05
        lda (ptr),y
        cmp #$38
        bne no
        ldy #$07
        lda (ptr),y
        cmp #$18
        bne no
        ldy #$0B
        lda (ptr),y
        cmp #$01
        bne no
        ldy #$0C                ; a serial card's or a modem's class
        lda (ptr),y
        and #$F0
        cmp #$30
        beq yes
        cmp #$40
        beq yes
        bne no

isdisk: jsr romptr
        ldy #$01
        lda (ptr),y
        cmp #$20
        bne no
        ldy #$03
        lda (ptr),y
        cmp #$00
        bne no
        ldy #$05
        lda (ptr),y
        cmp #$03
        bne no
        beq yes

; The W5100 is reset by bit 7 of its mode register, which the chip clears
; when the reset is done. The mode register then reads back the indirect mode
; written to it, and the retry time register, RTR, reads its reset value,
; $07D0, through a pointer that advances. The pointer's registers are written
; and never tested, as the W5100's datasheet doesn't document a read of them.
isw5100: lda scslot
        asl a
        asl a
        asl a
        asl a
        tax
        lda WZMR,x              ; read first: a W5100's mode register has
        and #$64                ; bits 6, 5 and 2 clear, and a card that is
        bne w5no                ; not one is not written to
        lda #$80                ; a software reset
        sta WZMR,x
        lda #16                 ; polled 4,096 times at most, about 45 ms, as
        sta count               ; another card may never clear the bit
        ldy #0
w5poll: lda WZMR,x
        bpl w5mode
        dey
        bne w5poll
        dec count
        bne w5poll
        beq w5no
w5mode: lda #$03                ; indirect, with the pointer advancing
        sta WZMR,x
        lda WZMR,x
        cmp #$03
        bne w5no
        lda #>WZRTR
        sta WZHI,x
        lda #<WZRTR
        sta WZLO,x
        lda WZDATA,x
        cmp #>WZRTR0
        bne w5no
        lda WZDATA,x
        cmp #<WZRTR0
        bne w5no
        sec
        rts
w5no:   clc
        rts

romptr: lda #0
        sta ptr
        lda scslot
        ora #$C0
        sta ptr+1
        rts

; macsalt: the network block's MAC address made this Apple's: RNDL and RNDH,
; which the monitor counts up between keys, and a 16-bit sum of $4000-$BFFF,
; which differs between machines and power-ons, added into its last three
; bytes. Copies of one disk on two Apples then have two addresses. The first
; three bytes, with the locally administered bit, are not changed.
macsalt: lda #0
        sta tmolo
        sta tmohi
        sta ptr
        lda #$40
        sta ptr+1
        ldy #0
mssum:  lda (ptr),y
        clc
        adc tmolo
        sta tmolo
        bcc msnext
        inc tmohi
msnext: iny
        bne mssum
        inc ptr+1
        lda ptr+1
        cmp #$C0
        bne mssum
        clc
        lda W5NET+NTMAC+3
        adc $4E                 ; RNDL
        sta W5NET+NTMAC+3
        lda W5NET+NTMAC+4
        adc $4F                 ; RNDH
        sta W5NET+NTMAC+4
        lda W5NET+NTMAC+5
        adc tmolo
        sta W5NET+NTMAC+5
        lda W5NET+NTMAC+4
        eor tmohi
        sta W5NET+NTMAC+4
        rts

; w5chip: the W5100 in w5slot reset, with the network block's MAC address, 8
; KB of receive memory and 4 KB of transmit memory for socket 0, and 4 KB of
; transmit memory for socket 1. slotx and wzput's address are set for the
; slot.
w5chip: lda w5slot
        asl a
        asl a
        asl a
        asl a
        sta slotx
        ora #<WZDATA            ; each write of the data is absolute, as an
        sta wzput+1             ; indexed store reads it first, which would
        ldx slotx               ; advance the pointer
        lda #$80
        sta WZMR,x
w5reset: lda WZMR,x
        bmi w5reset
        lda #$03
        sta WZMR,x
        lda #$00
        ldy #$09                ; SHAR
        jsr wzptr
        ldx #0
w5mac:  lda W5NET+NTMAC,x
        jsr wzput
        inx
        cpx #6
        bne w5mac
        lda #$00
        ldy #$1A                ; RMSR and TMSR
        jsr wzptr
        lda #$03
        jsr wzput
        lda #$0A
        jmp wzput

; w5addr: the network block's gateway, mask, MAC address and address, written
; to GAR, SUBR, SHAR and SIPR.
w5addr: lda #$00
        ldy #$01
        jsr wzptr
        ldx #0
w5cfg:  ldy cfgtab,x
        lda W5NET,y
        jsr wzput
        inx
        cpx #cfgend-cfgtab
        bne w5cfg
        rts

; w5open: socket 1 opened for UDP, to port 6510 everywhere, for the
; announcements.
w5open: lda #$05
        sta skpage
        lda #CMCLOSE
        jsr wzcmd
        ldy #SKMR
        jsr wzsock
        lda #$02
        jsr wzput
        ldy #SKPORT
        jsr wzsock
        lda #>ANNFROM
        jsr wzput
        lda #<ANNFROM
        jsr wzput
        ldy #SKDIPR
        jsr wzsock
        jsr broadcast
        lda #>ANNPORT
        jsr wzput
        lda #<ANNPORT
        jsr wzput
        lda #CMOPEN
        jmp wzcmd

; w5listen: socket 0 closed, opened for TCP on the network block's port, and
; listening.
w5listen: lda #$04
        sta skpage
        lda #CMCLOSE
        jsr wzcmd
        ldy #SKMR
        jsr wzsock
        lda #$01
        jsr wzput
        ldy #SKPORT
        jsr wzsock
        lda W5NET+NTPORT
        jsr wzput
        lda W5NET+NTPORT+1
        jsr wzput
        lda #CMOPEN
        jsr wzcmd
        lda #CMLISTEN
        jmp wzcmd

; broadcast: 255.255.255.255 at the pointer.
broadcast: lda #$FF
        jsr wzput
        jsr wzput
        jsr wzput
        jmp wzput

; announce: one announcement broadcast from socket 1.
announce: jsr anbegin
        jsr anbody
        jmp txsend

; anbegin: txbegin for socket 1.
anbegin: lda #$05
        sta skpage
        lda #$50
        sta txbase
        jmp txbegin

; anbody: the announcement into the transmit memory: CASSOLINK, the version,
; the address, the port and the MAC address.
anbody: ldx #0
antag:  lda anntag,x
        jsr txbyte
        inx
        cpx #annend-anntag
        bne antag
        ldx #0
anaddr: lda W5NET+NTADDR,x
        jsr txbyte
        inx
        cpx #4
        bne anaddr
        lda W5NET+NTPORT
        jsr txbyte
        lda W5NET+NTPORT+1
        jsr txbyte
        ldx #0
anmac:  lda W5NET+NTMAC,x
        jsr txbyte
        inx
        cpx #6
        bne anmac
        rts

; isaddr: Z set for an address of 0.0.0.0 in W5NET.
isaddr: lda W5NET+NTADDR
        ora W5NET+NTADDR+1
        ora W5NET+NTADDR+2
        ora W5NET+NTADDR+3
        rts

; dhcp: DISCOVER, then for an OFFER, REQUEST, and for an ACK, the address,
; mask and gateway into the network block; three times at most. With no ACK
; the block's address is not changed. Socket 0 sends from port 68 to
; port 67 everywhere, and is closed after.
dhcp:   ldx #3
dhdef:  lda W5NET+NTMASK,x      ; the mask and gateway, for a reply with none
        sta smask,x
        lda W5NET+NTGW,x
        sta sgw,x
        dex
        bpl dhdef
        lda #$04
        sta skpage
        lda #$40
        sta txbase
        lda #CMCLOSE
        jsr wzcmd
        ldy #SKMR
        jsr wzsock
        lda #$02                ; UDP
        jsr wzput
        ldy #SKPORT
        jsr wzsock
        lda #0
        jsr wzput
        lda #68
        jsr wzput
        ldy #SKDIPR
        jsr wzsock
        jsr broadcast
        lda #0
        jsr wzput
        lda #67
        jsr wzput
        lda #CMOPEN
        jsr wzcmd
        lda #3
        sta tries
dhtry:  lda #1                  ; DISCOVER
        sta dhtype
        jsr dhsend
        jsr dhrecv
        bcs dhagain
        lda msgtype
        cmp #2                  ; OFFER
        bne dhagain
        lda #3                  ; REQUEST
        sta dhtype
        jsr dhsend
        jsr dhrecv
        bcs dhagain
        lda msgtype
        cmp #5                  ; ACK
        bne dhagain
        ldx #3
dhkeep: lda yip,x
        sta W5NET+NTADDR,x
        lda smask,x
        sta W5NET+NTMASK,x
        lda sgw,x
        sta W5NET+NTGW,x
        dex
        bpl dhkeep
        bmi dhclose
dhagain: dec tries
        bne dhtry
dhclose: lda #CMCLOSE
        jmp wzcmd

; dhsend: a DHCP message of type dhtype, broadcast. The transaction ID is
; the MAC address's last four bytes, and a REQUEST has options 50 and 54,
; the offered address and the server that offered it. Padded to 300 bytes or
; more.
dhsend: jsr txbegin
        ldx #0
dsfix:  lda dhhead,x            ; op, htype, hlen, hops
        jsr txbyte
        inx
        cpx #4
        bne dsfix
        ldx #0
dsxid:  lda W5NET+NTMAC+2,x
        jsr txbyte
        inx
        cpx #4
        bne dsxid
        lda #0                  ; secs
        jsr txbyte
        jsr txbyte
        lda #$80                ; flags: reply by broadcast
        jsr txbyte
        lda #1+16               ; the flags' low byte and the four addresses
        jsr zeros
        ldx #0
dsmac:  lda W5NET+NTMAC,x
        jsr txbyte
        inx
        cpx #6
        bne dsmac
        lda #10+64+128          ; the rest of chaddr, sname and file
        jsr zeros
        ldx #0
dsopt:  lda dhopts,x            ; the magic cookie, then option 53
        jsr txbyte
        inx
        cpx #dhoptend-dhopts
        bne dsopt
        lda dhtype
        jsr txbyte
        cmp #3
        bne dsparm
        lda #50                 ; option 50, Requested IP Address
        jsr txbyte
        lda #4
        jsr txbyte
        ldx #0
dsreq:  lda yip,x
        jsr txbyte
        inx
        cpx #4
        bne dsreq
        lda #54                 ; option 54, Server Identifier
        jsr txbyte
        lda #4
        jsr txbyte
        ldx #0
dssrv:  lda ssrv,x
        jsr txbyte
        inx
        cpx #4
        bne dssrv
dsparm: ldx #0
dspl:   lda dhparm,x            ; option 55, mask and router, then the end
        jsr txbyte
        inx
        cpx #dhparmend-dhparm
        bne dspl
        lda #52
        jsr zeros
        jmp txsend

; zeros: A zero bytes into the transmit memory.
zeros:  sta count
zrloop: lda #0
        jsr txbyte
        dec count
        bne zrloop
        rts

; dhrecv: the next DHCP reply to this Apple, within about three seconds: a
; reply whose transaction ID is this Apple's. Its type in msgtype, its
; address in yip and its mask, router and server, when it has them. The
; carry is set when none comes; other datagrams are dropped.
dhrecv: lda #0
        sta tmolo
        sta tmohi
drwait: ldy #SKRXRSR
        jsr wzsock
        jsr wzget
        sta remhi
        jsr wzget
        ora remhi
        bne drgot
        inc tmolo
        bne drwait
        inc tmohi
        lda tmohi
        cmp #DHWAIT
        bne drwait
        sec
        rts
drgot:  ldy #SKRXRD
        jsr wzsock
        jsr wzget
        sta offhi
        jsr wzget
        sta offlo
        lda #0
        sta good
        sta msgtype
        ldx #6                  ; the sender's address and port
        jsr rxskip
        jsr rxbyte              ; the datagram's size
        sta remhi
        jsr rxbyte
        sta remlo
        jsr rxdata              ; op: a reply
        cmp #2
        beq drreply
        jmp drdone
drreply: ldx #3
        jsr rxdskip
        ldx #0
drxid:  jsr rxdata
        cmp W5NET+NTMAC+2,x
        bne drdone
        inx
        cpx #4
        bne drxid
        ldx #8                  ; secs, flags and ciaddr
        jsr rxdskip
        ldx #0
dryip:  jsr rxdata
        sta yip,x
        inx
        cpx #4
        bne dryip
        ldx #4+4+16+64          ; siaddr, giaddr, chaddr and sname
        jsr rxdskip
        ldx #128+4              ; file and the magic cookie
        jsr rxdskip
        inc good
dropt:  lda remlo
        ora remhi
        beq drdone
        jsr rxdata
        sta optcode
        cmp #255
        beq drdone
        cmp #0
        beq dropt
        jsr rxdata
        sta optlen
        ldx #0
drodata: cpx optlen
        beq dropt
        jsr rxdata
        ldy optcode
        cpy #53
        bne drmask
        sta msgtype
drmask: cpy #1
        bne drgw
        cpx #4
        bcs drnext
        sta smask,x
drgw:   cpy #3
        bne drsrv
        cpx #4
        bcs drnext
        sta sgw,x
drsrv:  cpy #54
        bne drnext
        cpx #4
        bcs drnext
        sta ssrv,x
drnext: inx
        bne drodata

; drdone: the datagram given back to the chip, whatever of it was not read
; skipped.
drdone: clc
        lda offlo
        adc remlo
        sta offlo
        lda offhi
        adc remhi
        sta offhi
        ldy #SKRXRD
        jsr wzsock
        lda offhi
        jsr wzput
        lda offlo
        jsr wzput
        lda #CMRECV
        jsr wzcmd
        lda good
        bne drgood
        jmp drwait
drgood: clc
        rts

; rxskip and rxdskip: X bytes read and dropped, the second counting them
; against the datagram's size. X is 0 after.
rxskip: jsr rxbyte
        dex
        bne rxskip
        rts

rxdskip: jsr rxdata
        dex
        bne rxdskip
        rts

; rxdata: rxbyte, counted against the datagram's size.
rxdata: jsr rxbyte
        pha
        lda remlo
        bne rxdcount
        dec remhi
rxdcount: dec remlo
        pla
        rts

; rxbyte: the byte at offlo and offhi in socket 0's receive memory, at
; $6000 + (offset & $1FFF), and the offset advanced. X and Y are restored.
rxbyte: stx savx
        sty savy
        lda offhi
        and #$1F
        ora #$60
        ldy offlo
        jsr wzptr
        jsr wzget
        inc offlo
        bne rxbdone
        inc offhi
rxbdone: ldx savx
        ldy savy
        rts

; txbegin: offlo and offhi set to the socket's Sn_TX_WR.
txbegin: ldy #SKTXWR
        jsr wzsock
        jsr wzget
        sta offhi
        jsr wzget
        sta offlo
        rts

; txbyte: A into the socket's transmit memory at txbase * 256 +
; (offset & $0FFF), and the offset advanced. X and Y are restored.
txbyte: stx savx
        sty savy
        pha
        lda offhi
        and #$0F
        ora txbase
        ldy offlo
        jsr wzptr
        pla
        pha
        jsr wzput
        inc offlo
        bne txbdone
        inc offhi
txbdone: pla
        ldx savx
        ldy savy
        rts

; txsend: Sn_TX_WR at the offset, SEND, and the wait until the chip has sent
; it or given up.
txsend: ldy #SKTXWR
        jsr wzsock
        lda offhi
        jsr wzput
        lda offlo
        jsr wzput
        lda #CMSEND
        jsr wzcmd
tswait: ldy #SKIR
        jsr wzsock
        jsr wzget
        and #IRSENT
        beq tswait
        ldy #SKIR
        jsr wzsock
        lda #IRSENT
        jmp wzput

; wzcmd: the command in A to the socket, and the wait until the chip takes
; it.
wzcmd:  pha
        ldy #SKCR
        jsr wzsock
        pla
        jsr wzput
wcwait: ldy #SKCR
        jsr wzsock
        jsr wzget
        bne wcwait
        rts

; wzsock: the pointer at the socket's register Y.
wzsock: lda skpage

; wzptr: the pointer at A (high) and Y (low). X is slotx.
wzptr:  ldx slotx
        sta WZHI,x
        tya
        sta WZLO,x
        rts

; wzget: the byte at the pointer, which then advances. X is slotx.
wzget:  ldx slotx
        lda WZDATA,x
        rts

; wzput: A at the pointer, which then advances; w5chip sets the address.
wzput:  sta WZDATA
        rts

; The network block's offsets, in the order of the chip's registers from
; $0001: GAR, SUBR, SHAR and SIPR.
cfgtab: .byte 8, 9, 10, 11, 4, 5, 6, 7, 12, 13, 14, 15, 16, 17, 0, 1, 2, 3
cfgend:

dhhead: .byte 1, 1, 6, 0
dhopts: .byte $63, $82, $53, $63, 53, 1
dhoptend:
dhparm: .byte 55, 2, 1, 3, 255
dhparmend:

anntag: .text "CASSOLINK"
        .byte 1
annend:

yip:    .ds 4                   ; the address offered
smask:  .ds 4                   ; its mask
sgw:    .ds 4                   ; its router
ssrv:   .ds 4                   ; the server that offered it
