; Casso's CassoLink: the universal boot disk's first stage.
;
; Loaded at $2000 with the shims after it: the 6551 shim, with its startup
; part, at $2E00 and the W5100 shim at $4400, each built for $3A00, and the
; network shim at $4A00, built for $B000, each with its header written by
; the host. The stage finds every interface the machine has: a //c's ports
; 1 and 2; a Super Serial Card in any slot, by its firmware's Pascal 1.1
; signature and a 6551; an original Uthernet or a LANceGS in any other slot
; but a Disk II's, by its CS8900A's product ID or its LAN91C96's bank select
; register; and an Uthernet II in any other, by its W5100's mode register and
; the reset value of its retry time register.
;
; The network shim is copied to $B000 for the first CS8900A or LAN91C96
; found, which it sets up, with an address from DHCP for an address of
; 0.0.0.0; a card with no address is not waited on. The stage waits on the
; card through the shim, and broadcasts its announcement with the W5100's.
; A datagram from the PC starts the shim, which goes on with that PC.
;
; Each 6551 is set to the shim's speed. The W5100 is given the header's
; address, or one from DHCP for an address of 0.0.0.0, listens on the header's
; port, and broadcasts an announcement to UDP port 6510 about every two
; seconds: CASSOLINK, a version byte, its address, its port and its MAC
; address. Casso Explorer lists the Apple of each announcement.
;
; The stage then waits for the PC on all of them at once. An envelope's start
; byte on a 6551, or a connection to the W5100, chooses that interface: its
; shim is copied to its address with the slot in its header, and started.
; The machine's zero page and reset vector are saved first, as a shim saves
; them, and the chosen shim is given them with its zpsaved byte set. A shim
; with a modem's dial command is started at once on the last 6551 found, a
; //c's port 2 or the card in the highest slot, since no connection from the
; PC is possible before the modem dials it.
;
; A IIgs's modem and printer ports have the Super Serial Card's ID byte and
; an 8530 rather than a 6551. Each is listed as SERIAL PORT 1 or SERIAL PORT
; 2, set to the shim's speed and waited on as a 6551 is, and its start byte
; starts the 6551 shim, which drives the 8530.
;
; A serial card with the Pascal 1.1 firmware signature and no 6551 is waited
; on too, the first two found, through its firmware's status and read
; entries. Its start byte starts the 6551 shim with its slot, and the shim
; runs it through its firmware.
;
; W5100Net.s is assembled after this source. It has the slot checks and the
; W5100's code, which the virtual drives' installer has too.
;
; NMOS 6502 code throughout.

ACIMG    = $2E00                ; the 6551 shim, as built for SHIM
W5IMG    = $4400                ; the W5100 shim, as built for SHIM
NETIMG   = $4A00                ; the network shim, as built for NSHIM
SHIM     = $3A00
NSHIM    = $B000
NSCHIP   = NSHIM + $39          ; the network shim's chip,
NSRECV   = NSHIM + $3D          ; its wait for a datagram,
NSBOOT   = NSHIM + $40          ; its setup of the card,
NSANN    = NSHIM + $48          ; and its announcement
ZPSAVE   = $3900                ; the shim's copy of the machine's zero page
ZPCOPY   = $3800                ; the stage's, until a shim is chosen

HCTL     = $02                  ; a shim's header: the 6551 control byte,
HSPEED   = $06                  ; the speed's text, six characters,
HDIAL    = $0C                  ; the dial command, or the W5100's network:
NADDR    = HDIAL                ; address, then subnet mask, gateway, MAC address
NPORT    = HDIAL + 18           ; and port, high byte first;
HZPSAVED = $34                  ; nonzero once the machine's state is saved,
HRESET   = $35                  ; the reset vector and its check byte,
HSLOT    = $38                  ; and the slot

ACIADATA = $C088                ; the 6551, + slot * 16
ACIASTAT = $C089
ACIACMD  = $C08A
ACIACTL  = $C08B
RDRF     = $08
SCCBCMD  = $C038                ; a IIgs's 8530: channel B's command register,
SCCBDATA = $C03A                ; and data register; channel A's are one higher

ANNWAIT  = $50                  ; wait loops between announcements, in 256s

W5NET    = W5IMG+HDIAL          ; W5100Net.s's network block

ptr      = $E0                  ; and $E1
slotx    = $E2                  ; the W5100's slot * 16
nacia    = $E3                  ; 6551s found
w5slot   = $E4                  ; the W5100's slot, or 0
scslot   = $E5                  ; the slot being looked at
count    = $E6
tmolo    = $E7
tmohi    = $E8
offlo    = $E9                  ; where the next byte is, as the socket counts
offhi    = $EA
remlo    = $EB                  ; a datagram's bytes not yet read
remhi    = $EC
optcode  = $ED
optlen   = $EE
msgtype  = $EF                  ; a DHCP reply's type
tries    = $F0
annlo    = $F1                  ; wait loops since the last announcement
annhi    = $F2
rowlo    = $F3                  ; the row being drawn, and $F4
rowhi    = $F4
sel      = $F5                  ; the chosen 6551, by its index
skpage   = $F6                  ; the socket's registers' page
txbase   = $F7                  ; its transmit memory's page
savx     = $F8
savy     = $F9
num      = $FA
digit    = $FB
lead     = $FC
dhtype   = $FD                  ; the DHCP message being sent
good     = $FE                  ; nonzero for a DHCP reply to this Apple
column   = $FF                  ; where the W5100's row goes on

        .org $2000

        sei
        cld
        ldx #0
svzp:   lda $00,x
        sta ZPCOPY,x
        inx
        bne svzp
        ldx #2
svrst:  lda $03F2,x
        sta ACIMG+HRESET,x
        sta W5IMG+HRESET,x
        sta NETIMG+HRESET,x
        dex
        bpl svrst
        lda #1
        sta ACIMG+HZPSAVED
        sta W5IMG+HZPSAVED
        sta NETIMG+HZPSAVED
        lda #0
        sta nacia
        sta w5slot
        sta netslot
        sta annlo               ; the first announcement after the full wait
        sta annhi
        jsr home

        lda $FBB3               ; a //c has $06 here and $00 at $FBC0
        eor #$06
        ora $FBC0
        bne scan
        lda #1
        jsr addacia
        lda #2
        jsr addacia
        jmp found

scan:   lda #1
        sta scslot
scloop: jsr ispas
        bcc scnot
        lda scslot              ; a card with the Pascal firmware signature and
        asl a                   ; a 6551 is driven as the SSC is
        asl a
        asl a
        asl a
        tay
        jsr is6551
        bcc scpas
        lda scslot
        jsr addacia
        jmp scnext
scpas:  ldy #$0C                ; a IIgs's port, with the SSC's ID byte
        lda (ptr),y
        cmp #$31
        bne scfw
        jsr isgs
        bcs scfw
        lda scslot
        jsr addscc
        jmp scnext
scfw:   ldx pasn                ; the first two run through their firmware
        cpx #2
        beq scnext
        lda scslot
        sta passlots,x
        inc pasn
        jsr pasup
        jmp scnext
scnot:  jsr isdisk
        bcs scnext
        lda netslot
        bne scw5
        jsr isnet
        bcc scw5
        sta NETIMG+$39
        lda scslot
        sta netslot
        jmp scnext
scw5:   lda w5slot
        bne scnext
        jsr isw5100
        bcc scnext
        lda scslot
        sta w5slot
scnext: inc scslot
        lda scslot
        cmp #8
        bne scloop
        lda $CFFF               ; no card's expansion ROM left selected

found:  lda nacia
        ora w5slot
        ora pasn
        ora netslot
        bne foundany
        ldx #msgnone-msgs
        jsr drawstate
hang:   jmp hang

foundany: lda ACIMG+HDIAL       ; a modem's dial command: the last 6551, now
        beq showall
        ldx nacia
        beq showall
        dex
        stx sel
        jmp acgo

showall: ldx #msgwait-msgs
        jsr drawstate
        ldx #0
shacia: cpx nacia
        beq shw5
        stx sel
        txa
        jsr rowat
        ldx #msgslot-msgs       ; a card's slot, or on a //c or a IIgs, its port
        lda $FBB3
        eor #$06
        ora $FBC0
        beq shport
        ldy sel
        lda acscc,y
        bpl shname
shport: ldx #msgport-msgs
shname: ldy #0
        jsr puttext
        ldx sel
        lda acslots,x
        jsr putdec
        ldx #msgat-msgs
        jsr puttext
        ldx sel                 ; 230,400 baud runs at 115,200
        lda ACIMG+HCTL
        and #$0F
        cmp #$01
        bne shtext
        ldx #0
shfast: lda u115200,x
        ora #$80
        sta (rowlo),y
        iny
        inx
        cpx #6
        bne shfast
        beq shnext
shtext: ldx #0
shspd:  lda ACIMG+HSPEED,x
        ora #$80
        sta (rowlo),y
        iny
        inx
        cpx #6
        bne shspd
shnext: ldx sel
        inx
        bne shacia

shw5:   jsr pasrow
        jsr netshow
        lda w5slot
        bne w5show
        jmp wait
w5show: lda nacia
        jsr rowat
        ldx #msgw5-msgs
        ldy #0
        jsr puttext
        lda w5slot
        jsr putdec
        sty column
        ldx #msgdhcp-msgs
        jsr puttext
        jsr w5up
        lda nacia
        jsr rowat
        ldy column
        ldx #msgat-msgs
        jsr puttext
        lda #>W5IMG
        jsr putaddr
        jmp wait

; putaddr: the address and port in the header on page A, as 10.0.0.2:6502,
; on the row from Y, and the rest of the row blank.
putaddr: sta paip+2
        sta putport+2
        sta pphigh+2
        ldx #0
paip:   lda W5IMG+NADDR,x
        stx sel
        jsr putdec
        ldx sel
        inx
        cpx #4
        beq paport
        lda #$AE                ; a period
        sta (rowlo),y
        iny
        bne paip
paport: lda #$BA                ; a colon
        sta (rowlo),y
        iny
        jsr putport
        lda #$A0                ; the rest of the row, blank
pablank: cpy #40
        beq padone
        sta (rowlo),y
        iny
        bne pablank
padone: rts

; netshow: the network shim copied to $B000 for the card found, which it
; sets up, and the card's row, below the W5100's: UTHERNET or LANCEGS, its
; slot, and its address and port. A card with no address is not waited on.
; The MAC address is salted first, in the W5100 shim's header, and copied to
; the network shim's. With an Uthernet II too, w5up salts it again, so the two
; cards have different ones.
netshow: lda netslot
        bne nsshow
        rts
nsshow: sta NETIMG+HSLOT
        jsr macsalt
        ldx #5
nsmac:  lda W5NET+NTMAC,x
        sta NETIMG+HDIAL+NTMAC,x
        dex
        bpl nsmac
        inx                     ; X at 0
nscopy:
nssrc:  lda NETIMG,x
nsdst:  sta NSHIM,x
        inx
        bne nscopy
        inc nssrc+2
        inc nsdst+2
        lda nsdst+2
        cmp #>(NSHIM+$1000)
        bne nscopy
        lda nacia
        ldx w5slot
        beq nsrow
        clc
        adc #1
nsrow:  sta nsrowi
        jsr rowat
        ldx #msguth-msgs
        lda NSCHIP
        cmp #2
        bne nsname
        ldx #msglan-msgs
nsname: ldy #0
        jsr puttext
        lda netslot
        jsr putdec
        sty column
        ldx #msgdhcp-msgs
        jsr puttext
        jsr NSBOOT
        bcc nsaddr
        lda #0
        sta netslot
        rts
nsaddr: lda nsrowi
        jsr rowat
        ldy column
        ldx #msgat-msgs
        jsr puttext
        lda #>NSHIM
        jmp putaddr

; netgo: the network shim, at $B000 and set up, given the zero page and
; started. The PC is the sender of the datagram that came.
netgo:  ldx #0
ngzp:   lda ZPCOPY,x
        sta ZPSAVE,x
        inx
        bne ngzp
        jmp NSHIM

; wait: until a byte arrives on a 6551, or the PC connects to the W5100. Any
; byte on a 6551 is the PC there: a pass of this loop is longer than a byte
; at 115,200 baud, so the envelope's start byte can be overwritten by the
; next before it is read, and the shim sends Ready when it starts. A
; W5100 socket that stops listening listens again, with the next
; announcement rather than on every pass: a listen that fails each time, as
; one does on a port the PC has taken, made the pass slower.
wait:   ldx #0
wtacia: cpx nacia
        beq wtpas
        lda acscc,x
        bmi wtscc
        lda acslots,x
        asl a
        asl a
        asl a
        asl a
        tay
        lda ACIASTAT,y
        and #RDRF
        beq wtnext
        lda ACIADATA,y          ; read, so the 6551 takes the next byte
        stx sel
        jmp acgo
wtscc:  and #$01                ; a IIgs's port, by its channel
        tay
        lda SCCBCMD,y
        lsr a                   ; register 0, bit 0: a byte received
        bcc wtnext
        lda SCCBDATA,y
        cmp #$C1
        bne wtnext
        stx sel
        jmp acgo
wtnext: inx
        bne wtacia
wtpas:  ldx #0                  ; each card run through its firmware
wtpnext: cpx pasn
        beq wtw5
        stx pidx
        lda #1                  ; input ready
        jsr pstat
        bcc wtpskip
        jsr pread
        and #$7F                ; a firmware's read can set bit 7 or clear it
        cmp #$41
        bne wtpskip
        ldx pidx
        lda passlots,x
        jmp acgoslot
wtpskip: ldx pidx
        inx
        bne wtpnext
wtw5:   lda netslot             ; the network card, through its shim
        beq wtw5b
        lda #0
        jsr NSRECV
        bcs wtw5b
        jmp netgo
wtw5b:  lda w5slot
        beq w5idle
        lda #$04
        sta skpage
        ldy #SKSR
        jsr wzsock
        jsr wzget
        cmp #STESTAB
        bne w5idle
        jmp w5go
w5idle: inc annlo
        bne towait
        inc annhi
        lda annhi
        cmp #ANNWAIT
        bne towait
        lda #0
        sta annhi
        lda w5slot
        beq annet
        jsr w5again
        jsr announce
annet:  lda netslot
        beq towait
        jsr NSANN
towait: jmp wait                ; out of a branch's range

; w5again: socket 0 listening again if it has stopped.
w5again: lda #$04
        sta skpage
        ldy #SKSR
        jsr wzsock
        jsr wzget
        cmp #STLISTEN
        beq w5still
        cmp #STSYNRCV
        beq w5still
        jmp w5listen
w5still: rts

; acgo: the 6551 shim, for the 6551 at sel, given the zero page and started.
acgo:   ldx sel
        lda acslots,x
acgoslot: sta ACIMG+HSLOT
        ldx #0
acgocopy: lda ZPCOPY,x
        sta ZPSAVE,x
        lda ACIMG,x
        sta SHIM,x
        lda ACIMG+$100,x
        sta SHIM+$100,x
        lda ACIMG+$200,x
        sta SHIM+$200,x
        lda ACIMG+$300,x
        sta SHIM+$300,x
        lda ACIMG+$400,x
        sta SHIM+$400,x
        lda ACIMG+$500,x
        sta SHIM+$500,x
        lda ACIMG+$600,x
        sta SHIM+$600,x
        lda ACIMG+$700,x
        sta SHIM+$700,x
        lda ACIMG+$800,x
        sta SHIM+$800,x
        lda ACIMG+$900,x
        sta SHIM+$900,x
        inx
        bne acgocopy
        jmp SHIM

; w5go: the W5100 shim, with the address in use, given the zero page and
; started. The PC is connected already, and the shim goes on with that
; connection.
w5go:   lda w5slot
        sta W5IMG+HSLOT
        ldx #0
w5gocopy: lda ZPCOPY,x
        sta ZPSAVE,x
        lda W5IMG,x
        sta SHIM,x
        lda W5IMG+$100,x
        sta SHIM+$100,x
        lda W5IMG+$200,x
        sta SHIM+$200,x
        lda W5IMG+$300,x
        sta SHIM+$300,x
        lda W5IMG+$400,x
        sta SHIM+$400,x
        lda W5IMG+$500,x
        sta SHIM+$500,x
        inx
        bne w5gocopy
        jmp SHIM


; addacia: the 6551 in slot A listed, and set to the shim's speed with DTR
; on. A byte already waiting in it is read and dropped.
addacia: ldx nacia
        sta acslots,x
        pha
        lda #0
        sta acscc,x
        pla
        inc nacia
        asl a
        asl a
        asl a
        asl a
        tay
        lda ACIMG+HCTL          ; rate 1, 230,400 baud on a IIgs's port, as
        and #$0F                ; rate 0, 115,200 baud, the fastest a 6551 has
        cmp #$01
        bne acfull
        lda ACIMG+HCTL
        and #$F0
        jmp acctl
acfull: lda ACIMG+HCTL
acctl:  sta ACIACTL,y
        lda #$0B
        sta ACIACMD,y
        lda ACIADATA,y
        rts


; addscc: a IIgs's port in slot A, 1 or 2, listed, and its 8530 set to the
; shim's speed as the shim sets it: 8 data bits, 1 stop bit, no parity, DTR
; and RTS on and no interrupts. Slot 1's printer port is channel A and slot
; 2's modem port channel B. The 8530 is clocked by a 3.6864 MHz crystal at
; RTxC: the baud rate generator divides it by twice the time constant plus
; 2, and the channel by 16 after that, or straight from RTxC by 32 for
; 115,200 baud. A 6551 control byte of rate 1, 50 baud, indicates 230,400,
; which runs at 115,200. Writes are absolute, set for the port, as an indexed store
; reads its address first, which changes the register selected or reads a
; byte received.
addscc: ldx nacia
        sta acslots,x
        cmp #2
        lda #$80
        adc #0
        eor #$01               ; slot 1 channel A, slot 2 channel B
        sta acscc,x
        inc nacia
        and #$01
        tax
        clc
        adc #<SCCBCMD
        sta uwr1+1
        sta uwr2+1
        lda SCCBCMD,x           ; register 0 selected
        lda ACIMG+HCTL
        and #$0F
        ldx #12
asfind: cmp urates,x
        beq asfound
        dex
        dex
        bpl asfind
        rts
asfound: lda urates+1,x
        ldx #u16-uregs
        ldy #uend-uregs
        cmp #$FE                ; a time constant, for the generator
        bcc astc
        lsr a                   ; straight from RTxC: $FF by 32, $FE by 16
        lda #$84
        bcs asclock
        lda #$44
asclock: sta uregs+1
        ldx #0
        ldy #u16-uregs
astc:   sta u16tc
        sty uregend
asreg:  stx uregx
        lda uregs+1,x
        pha
        lda uregs,x
        tax
        pla
uwr1:   stx SCCBCMD
uwr2:   sta SCCBCMD
        ldx uregx
        inx
        inx
        cpx uregend
        bne asreg
        rts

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

; pasup: the entries of the card in scslot, the one at X of passlots, set
; from its offsets at $Cn0D to $Cn10, and its init called.
pasup:  stx pidx
        jsr romptr
        txa
        asl a
        asl a
        tax
        ldy #$0D
pucopy: lda (ptr),y
        sta pentries,x
        iny
        inx
        cpy #$11
        bne pucopy
        ldx #0                  ; init
        jmp pcall

; pstat and pread: the firmware entry of the card at pidx, with A as it came,
; X at $Cn and Y at $n0, as Pascal 1.1 calls take them; X and Y are changed.
pstat:  ldx #3
        bne pcall
pread:  ldx #1
pcall:  pha
        stx pfn
        lda pidx
        asl a
        asl a
        ora pfn
        tax
        lda pentries,x
        sta pjmp+1
        ldx pidx
        lda passlots,x
        ora #$C0
        sta pcx+1
        sta pjmp+2
        asl a
        asl a
        asl a
        asl a
        sta pcy+1
        bit $CFFF               ; the $C800 space freed for the card's ROM: Apple's
        pla                     ; entries jump into it, and the //e's ROM is
                                ; there after a read of $C3xx
pcx:    ldx #$C0
pcy:    ldy #$00
pjmp:   jmp $C000

; pasrow: each card run through its firmware on the screen's last rows.
pasrow: ldx #0
prnext: cpx pasn
        beq prdone
        stx pidx
        lda #8
        sec
        sbc pasn
        clc
        adc pidx
        jsr rowat
        ldx #msgpas-msgs
        ldy #0
        jsr puttext
        ldx pidx
        lda passlots,x
        jsr putdec
        ldx pidx
        inx
        bne prnext
prdone: rts

; w5up: the W5100 set up, with the header's MAC address salted, the header's
; address or one from DHCP when that is 0.0.0.0, socket 0 listening on the
; header's port and socket 1 open for the announcements.
w5up:   jsr macsalt
        jsr w5chip
        jsr isaddr
        bne w5upad
        jsr dhcp
w5upad: jsr w5addr
        jsr w5listen
        jmp w5open

; home: the text page's rows cleared and the title drawn. The 8 bytes after
; each 120 are the screen holes, where the firmware stores a serial port's
; settings and the 80-column mode, so they are not cleared.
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
        lda #<$0400
        sta rowlo
        lda #>$0400
        sta rowhi
        ldx #title-msgs
        jmp puttext

; drawstate: the message at msgs+X on the third row.
drawstate: lda #<$0500
        sta rowlo
        lda #>$0500
        sta rowhi
        ldy #0

; puttext: the message at msgs+X on the row, from column Y. Y is the column
; after it.
puttext: lda msgs,x
        beq ptdone
        ora #$80
        sta (rowlo),y
        iny
        inx
        bne puttext
ptdone: rts

; rowat: the row for interface A, the fifth row and down.
rowat:  tax
        lda rowtablo,x
        sta rowlo
        lda rowtabhi,x
        sta rowhi
        rts

; putdec: A in decimal, without leading zeros, on the row from Y.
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
        sta (rowlo),y
        sta lead
        iny
pdnext: dex
        bpl pdloop
        rts

pdtab:  .byte 1, 10, 100

; putport: the W5100's port in decimal, without leading zeros, on the row
; from Y.
putport: lda W5IMG+NPORT        ; putaddr sets the page
        sta tmohi
pphigh: lda W5IMG+NPORT+1
        sta tmolo
        lda #0
        sta lead
        ldx #4
ppdigit: lda #0
        sta digit
ppsub:  lda tmolo
        sec
        sbc pptablo,x
        sta num
        lda tmohi
        sbc pptabhi,x
        bcc ppout
        sta tmohi
        lda num
        sta tmolo
        inc digit
        bne ppsub
ppout:  lda digit
        ora lead
        bne ppput
        cpx #0
        bne ppnext
ppput:  lda digit
        ora #$B0
        sta (rowlo),y
        sta lead
        iny
ppnext: dex
        bpl ppdigit
        rts

pptablo: .byte <1, <10, <100, <1000, <10000
pptabhi: .byte >1, >10, >100, >1000, >10000

rowtablo: .byte <$0600, <$0680, <$0700, <$0780, <$0428, <$04A8, <$0528, <$05A8
rowtabhi: .byte >$0600, >$0680, >$0700, >$0780, >$0428, >$04A8, >$0528, >$05A8

msgs:
title:  .text "CASSOLINK LOADER V1."  ; the loader's version, 1 and the shim's
        .byte $30 + SHIMVER / 10, $30 + SHIMVER - SHIMVER / 10 * 10
        .byte 0
msgwait: .text "WAITING FOR THE PC ON:"
        .byte 0
msgnone: .text "NO SERIAL PORT OR CARD FOUND"
        .byte 0
msgport: .text "SERIAL PORT "    ; each interface by what it is, as
        .byte 0                 ; SSC, SLOT 2, 115200
msgslot: .text "SSC, SLOT "
        .byte 0
msgpas: .text "PASCAL FIRMWARE CARD, SLOT "
        .byte 0
msgw5:  .text "UTHERNET II, SLOT "
        .byte 0
msguth: .text "UTHERNET, SLOT "
        .byte 0
msglan: .text "LANCEGS, SLOT "
        .byte 0
msgat:  .text ", "
        .byte 0
msgdhcp: .text ", GETTING AN ADDRESS"
        .byte 0

u115200: .text "115200"   ; the speed for 230,400 baud
netslot: .byte 0                ; the network card's slot, or 0
nsrowi: .byte 0                 ; and its row
acslots: .ds 8                  ; each 6551's slot, or a //c's or a IIgs's port
acscc:  .ds 8                   ; 0 for a 6551, or $80 plus a IIgs port's channel
; Each 6551 rate's time constant: $FF for 115,200 baud, straight from RTxC,
; and for 230,400, which runs at 115,200 as on a 6551: the shim at 1 MHz
; can't read the 8530 at 230,400.
urates: .byte $00, $FF, $01, $FF, $0F, 4, $0E, 10, $0C, 22, $0A, 46, $08, 94
; Each 8530 register and its value, for 115,200 baud and then for the
; others, as the shim sets them.
uregs:  .byte 4, $84, 14, $00, 11, $80, 1, $00, 3, $C1, 5, $EA
u16:    .byte 4, $44, 12
u16tc:  .byte 0
        .byte 13, $00, 14, $01, 11, $D0, 1, $00, 3, $C1, 5, $EA
uend:
uregend: .byte 0                ; addscc: the end of the registers written
uregx:  .byte 0                 ; addscc: the register's offset
pasn:   .byte 0                 ; the cards run through their firmware
passlots: .ds 2                 ; their slots
pentries: .ds 8                 ; their init, read, write and status offsets
pidx:   .byte 0                 ; the one a firmware call is for
pfn:    .byte 0                 ; pcall: the entry, 0 to 3
