; Casso's CassoLink for the Apple ///: SOS.INTERP.
;
; SOS loads this program from the CassoLink SOS disk's SOS.INTERP, at SOSORG
; in the highest bank, and runs it. It talks to the PC through the .RS232
; driver and reads and writes the Apple ///'s drives through SOS, with the
; calls Apple's SOS Reference Manual documents: OPEN, READ, WRITE, CLOSE,
; GET_DEV_NUM, D_INFO, D_STATUS and D_CONTROL, and TERMINATE; and D_READ and
; D_WRITE, device calls $80 and $81, from Rick Sidwell's notes on SOS 1.3.
;
; The framing, the Ready packet and the Status packet are the Apple II
; program's (Program.s), and the block requests are the block module's
; (Block.s), so the PC side is the same for both:
;
;   Ready           the version, SOSFLAG in the shim version's byte, no
;                   Disk II drives, five zero bytes for the ROM's
;                   identification, and the CRC of the program up to progend
;   Hello, Idle     Ready again
;   Set speed       a 6551 control byte: ACK, then .RS232 at its rate, or
;                   for rate 0 the 6551 run directly
;   Label, Log      a line on the console, and Ready again
;   Load program    Ready again: the program is on the disk
;   Exit            .RS232 closed, and TERMINATE
;   Load module     the block module's id and version: the block requests
;                   are in this program, so no module is loaded
;
; The reserved bytes from the PC are Program.s's: $DC before a packet's byte
; that has one of their values, $DD for a heartbeat, $DE for a resync and $DF
; for a Cancel. Ready is sent once for each return to main. The PC is silent
; once SILENT heartbeats in a row are missing, by the time measured between
; two of them, and gone once GONE are, as in Program.s.
;
; The block requests, as Block.s documents them, with three differences: a
; device's slot byte is its SOS device number and its unit SOS's unit
; number; each entry of Block devices has the device's name after the
; volume's, 16 bytes, the first its length; and the errors are SOS's ($27
; I/O error, $28 no drive, $2B write protected, $2D block too large, $2E
; disk switched), which are the firmware's numbers for the same errors.
; The Status for a Disk II request has ERRDRIVE, as the program has no Disk
; II drives.
;
; .RS232 is opened with 8 data bits, no parity, no protocol and no hardware
; handshake, at the rate in the byte after progend, which the CassoLink SOS
; disk sets from the link's speed. Immediate read is on, so READ returns the
; bytes the driver has received, at most its buffer's 255, without waiting.
;
; The driver's baud rate parameter is the 6551's rate, 1 to 15, and can't be
; 0, the 6551's 16x external clock. The Apple /// supplies that clock at
; 1.8432 MHz, so rate 0 is 115,200 baud, as ADTPro's SOS client uses it.
; The driver's interrupts can't take bytes that fast, so for rate 0 the
; program runs the 6551 directly, as ADTPro's client does: the driver is set
; to 19,200, then I/O space is turned on in the environment register, $FFDF,
; and the 6551's command register is written for no interrupts and its
; control register with the control byte. Bytes are then written and read
; at its data register by polling its status register, and no READ or
; WRITE is made to .RS232. The registers are written again after each
; control call to the driver, which sets them.
;
; The interpreter's zero page is SOS's page $1A, whose X-bytes select another
; bank for an indirect address; this program doesn't use indirect
; addressing, so the X-bytes are left alone. Its buffers follow its code, inside the bytes
; SOS.INTERP loads, below $A000, so each SOS call's buffer is in the current
; bank.
;
; NMOS 6502 code throughout.

        ifndef PROGVER
PROGVER = 1
        endif
        ifndef SOSFLAG
SOSFLAG = $20
        endif
        ifndef BLKMODID
BLKMODID = 2
        endif
        ifndef BLKMODVER
BLKMODVER = 1
        endif

; SOS calls.
SOSDREAD   = $80
SOSDWRITE  = $81
SOSDSTATUS = $82
SOSDCTL    = $83
SOSDEVNUM  = $84
SOSDINFO   = $85
SOSOPEN    = $C8
SOSREAD    = $CA
SOSWRITE   = $CB
SOSCLOSE   = $CC
SOSTERM    = $65

; SOS's errors this program tests for.
SOSDISKSW  = $2E                ; the disk was switched; the call is made again

; .RS232's requests and its control parameters, numbered from 1 as Apple's
; Standard Device Drivers Manual numbers them; the list's first byte is its
; length, so parameter N is at offset N.
RSCONTROL  = 1                  ; status and control: the 15 parameters
RSNEWLINE  = 2                  ; control: newline mode and character
RSBUFFERS  = 3                  ; status: the buffers' sizes and counts
RSPARMS    = $0F
RSBAUD     = 1
RSFORMAT   = 2
RSPROTOCOL = 6
RSHANDSHK  = 12
RSIMREAD   = 13
RS8N1      = $00                ; 8 data bits, no parity
RSON       = $80
RSFASTEST  = $0F                ; the driver's fastest rate, 19,200 baud
RATEMASK   = $0F                ; a control byte's rate

; The Apple ///'s 6551 and environment register.
ACIADATA   = $C0F0
ACIASTAT   = $C0F1
ACIACMD    = $C0F2
ACIACTL    = $C0F3
ACIANOIRQ  = $0B                ; no parity, no interrupts, DTR and RTS on
ACIARDRF   = $08                ; status: a byte received
ACIATDRE   = $10                ; status: the transmit register empty
EREG       = $FFDF
ENVIO      = $40                ; I/O space on

ACK      = $06
NAK      = $15
CR       = $0D
LF       = $0A

; Operations and errors, as the Status packet reports them.
OPIDLE   = 0
OPREAD   = 1
OPWRITE  = 2
ERRNONE  = $00
ERRVERIFY = $40
ERRLINK  = $50
ERRDRIVE = $60
ERRBLOCK = $2D                  ; SOS's error for a block past the device's end

DEVMAX   = $18                  ; SOS's highest device number
ENTRYLEN = 39                   ; slot, unit, SmartPort, blocks (3), kind, volume (16), device (16)
ATTEMPTS = 8
RXMAX    = 255                  ; .RS232's input buffer
TXMAX    = 240                  ; bytes put before they are written
RXGAP    = 24                   ; polls with no byte that end a fill
FLOOR    = 50                   ; polls in 50 ms, a poll READ and half a millisecond
FASTEST  = 100                  ; the fastest Apple, as a multiple of the real one
SILENT   = 20                   ; the gaps with no byte before the PC is silent
GONE     = 100                  ; and before it is gone
PCHERE   = 1                    ; pcstate: the PC is there
PCROW    = 2                    ; it is back, and its line isn't on the console yet
PCSILENT = 3                    ; it is silent
PCENDED  = 4                    ; it is silent, and a wait ended with no byte from it
KBD      = $C000                ; the keyboard, with I/O space on
KBDSTRB  = $C010
ESCKEY   = $9B

; Buffers, after the code, page-aligned so indexed loads never cross a page.
; SOS.INTERP's code length covers them, so SOS loads zeros over them.
SOSORG   = $8000
BUFBASE  = $9000
PKTBUF   = BUFBASE              ; a request's payload
RXBUF    = BUFBASE + $100       ; the bytes READ returned
TXBUF    = BUFBASE + $200       ; the bytes put and not yet written
CRCLO    = BUFBASE + $300       ; CRC-16/XMODEM table
CRCHI    = BUFBASE + $400
BLKBUF   = BUFBASE + $500       ; a block
VFYBUF   = BUFBASE + $700       ; and the same block read again
LINEBUF  = BUFBASE + $900       ; a console line
DEVTAB   = BUFBASE + $A00       ; each device's entry in List's reply, to $9DA7
BUFEND   = BUFBASE + $E00

; Zero page.
stack    = $10                  ; S at entry, for a Cancel
op       = $11
drive    = $12                  ; the SOS device number
track    = $13                  ; and its unit
index    = $14                  ; the blocks done
count    = $15                  ; the blocks requested
err      = $16
crclo    = $17
crchi    = $18
peor     = $19                  ; the EOR of a payload
envcmd   = $1A
lenlo    = $1B
lenhi    = $1C
tmp      = $1D
tmp2     = $1E
tmp3     = $1F
rxn      = $20                  ; bytes in RXBUF
rxpos    = $21                  ; and the next one to take
txn      = $22                  ; bytes in TXBUF
pollo    = $24                  ; getfast: its polls
savex    = $26
savey    = $27
bblk     = $28                  ; and $29, $2A: the block
bvfy     = $2B                  ; nonzero to verify
bn       = $2C                  ; devices listed
btry     = $2D                  ; attempts left for a block
bdev     = $2E                  ; the device being listed
linen    = $2F                  ; the console line's length
linex    = $30                  ; lineput: X as it came
speed    = $31                  ; the link's 6551 control byte
direct   = $32                  ; bit 7 set when the 6551 is run directly
flushx   = $33                  ; flush: X and Y as they came
flushy   = $34
rxmark   = $35                  ; fill: rxn at the last byte
gfy      = $36                  ; getfast: Y as it came
el       = $37                  ; and $38: gbquiet: the polls of the gap being counted
periods  = $39                  ; and the gaps before it with no byte
gap      = $3A                  ; and $3B: the polls between two heartbeats, measured
quietn   = $3C                  ; and $3D: the polls since the last byte
beat     = $3E                  ; nonzero after a heartbeat of this wait
inpkt    = $3F                  ; nonzero from a packet's first byte to its last
pcstate  = $40                  ; 0 before a first packet, then PCHERE and the others
pclost   = $41                  ; nonzero once a PC that is gone has been reported

        .org SOSORG

entry:  cld
        tsx
        stx stack
        lda #0
        sta rxn
        sta rxpos
        sta txn
        sta op
        sta direct
        sta pcstate
        sta pclost
        jsr setgap
        jsr mktables
        jsr selfcrc
        jsr opencons
        ldx #msgtitle-msgs
        jsr showmsg
        jsr openrs
        bcc rsok
        ldx #msgnors-msgs
        jsr showmsg
halt:   jmp halt                ; Control-Reset starts the Apple /// again
rsok:   ldx #msgwait-msgs
        jsr showmsg

main:   lda #OPIDLE
        sta op
        jsr pollcancel          ; stale resyncs dropped
        jsr sendready
mnwait: jsr getenvt
        jsr getpayload
        bcs mnwait              ; damaged: the PC sends a resync
        jsr pcback
        lda envcmd
        cmp #CMDSPEED
        bne notspeed
        jmp dospeed
notspeed: cmp #CMDLABEL
        bne notlabel
        jmp dolabel
notlabel: cmp #CMDLOG
        bne notlog
        jmp dolog
notlog: cmp #CMDEXIT
        bne notexit
        jmp doexit
notexit: cmp #CMDMODULE
        bne notmodule
        jmp domodule
notmodule: cmp #CMDBLKLIST
        bne notlist
        jmp blist
notlist: cmp #CMDBLKREAD
        bne notbread
        jmp bread
notbread: cmp #CMDBLKWRITE
        bne notbwrite
        jmp bwrite
notbwrite: ldx #nodrvend-nodrv-1
ndfind: cmp nodrv,x
        beq ndstat
        dex
        bpl ndfind
        jmp main                ; Idle, Load program and the screen's requests
ndstat: lda #OPREAD
        sta op
        lda PKTBUF
        sta drive
        lda #0
        sta track
        sta index
        lda #ERRDRIVE
        sta err
        jmp opdone

; The Disk II's requests, each a request for a drive this program doesn't
; have.
nodrv:  .byte CMDREAD, CMDWRITE, CMDFORMAT, CMDWTRACK, CMDTIME, CMDMEASURE
        .byte CMDREADCRC, CMDKRUNCH, CMDCAPTURE, CMDWNIBS, CMDRD13
nodrvend:

; dohello: a new connection.
dohello: jsr setgap
; cancel and resync: the operation or the wait stops where it is, and the loop
; starts again.
cancel:
resync: ldx stack
        txs
        jmp main

; opdone: Status, and the loop again.
opdone: jsr sendstatus
        jmp main

; ---------------------------------------------------------------------------
; Requests
; ---------------------------------------------------------------------------

; Set speed: ACK at the old rate, the output written out, then .RS232 at the
; new rate. The control byte's low four bits are the 6551's rate.
dospeed: lda PKTBUF
        sta speed
        jsr setbaud
        lda #ACK
        ldx #0
        ldy #0
        jsr sendack
        jsr flush
spdwait: jsr rsstatus3          ; the output buffer emptied
        bcs spdset
        lda rsbufs+2
        ora rsbufs+3
        bne spdwait
spdset: lda #12                 ; the last byte's bits on the line, at as
        jsr delayms             ; slow as 1,200 baud
        jsr rsconfig
        jmp main

; Label: the text on a line by itself.
dolabel: lda #0
        sta linen
        ldy #0
lbcopy: cpy lenlo
        beq lbsay
        lda PKTBUF,y
        jsr lineput
        iny
        jmp lbcopy
lbsay:  jsr lineend
        jmp main

; Log: the PC's hour and minute as HH:MM, then the text.
dolog:  lda #0
        sta linen
        lda PKTBUF
        jsr linedec
        lda #':'
        jsr lineput
        lda PKTBUF+1
        jsr linedec
        lda #' '
        jsr lineput
        ldy #2
lgcopy: cpy lenlo
        bcs lgsay
        lda PKTBUF,y
        jsr lineput
        iny
        jmp lgcopy
lgsay:  jsr lineend
        jmp main

; Exit: the output written, .RS232 closed, and the interpreter ended.
doexit: jsr flush
        lda rsref
        sta closelst+1
        .byte $00, SOSCLOSE
        .word closelst
termlst: .byte $00, SOSTERM      ; its parameter list is the call itself,
        .word termlst           ; whose first byte, 0, is the count
        jmp halt

; Load module: with no payload or the check, the block module's id and
; version, as its requests are this program's; a chunk is NAKed, as nothing
; is loaded.
domodule: lda lenlo
        beq dmsend
        cmp #2
        bne dmbad
        lda PKTBUF
        and PKTBUF+1
        cmp #$FF
        beq dmsend
dmbad:  lda #NAK
        ldx PKTBUF
        ldy PKTBUF+1
        jsr sendack
        jmp main
dmsend: ldx #0
dmhdr:  lda modhdr,x
        jsr putb
        inx
        cpx #5
        bne dmhdr
        lda #BLKMODID
        jsr putb
        lda #BLKMODVER
        jsr putb
        lda #BLKMODID ^ BLKMODVER
        jsr putb
        jmp main

modhdr: .byte $C1, $02, $00, CMDMODULE, $C1 ^ $02 ^ $00 ^ CMDMODULE

; ---------------------------------------------------------------------------
; Block devices
; ---------------------------------------------------------------------------

; List block devices: each device D_INFO finds with bit 7 of its type set,
; with its blocks, block 2's volume name and the device's name.
blist:  lda #0
        sta bn
        lda #<DEVTAB
        sta adput+1
        lda #>DEVTAB
        sta adput+2
        lda #1
        sta bdev
bldev:  lda bdev
        sta infolst+1
        .byte $00, SOSDINFO
        .word infolst
        bne blnext
        lda devinfo+2           ; a block device's type has bit 7 set
        bpl blnext
        lda bdev
        jsr addbyte
        lda devinfo+1           ; its unit
        jsr addbyte
        lda #0                  ; not a SmartPort
        jsr addbyte
        lda devinfo+5           ; its blocks
        jsr addbyte
        lda devinfo+6
        jsr addbyte
        lda #0
        jsr addbyte
        lda #$FF                ; no SmartPort type
        jsr addbyte
        jsr addvol
        ldx #0
bldname: lda devname,x
        jsr addbyte
        inx
        cpx #16
        bne bldname
        inc bn
blnext: inc bdev
        lda bdev
        cmp #DEVMAX+1
        bne bldev
        jsr senddevs
        jmp main

; addbyte: A into the next byte of DEVTAB.
addbyte:
adput:  sta DEVTAB
        inc adput+1
        bne abdone
        inc adput+2
abdone: rts

; addvol: block 2's volume name, 16 bytes with its length first, or zeros
; when the block can't be read or isn't a volume header.
addvol: lda bdev
        sta drive
        lda #2
        sta bblk
        lda #0
        sta bblk+1
        jsr readblk
        bne avzero
        lda BLKBUF+4            ; storage type $F: a volume header
        and #$F0
        cmp #$F0
        bne avzero
        lda BLKBUF+4
        and #$0F
        jsr addbyte
        ldx #0
avcopy: lda BLKBUF+5,x
        jsr addbyte
        inx
        cpx #15
        bne avcopy
        rts
avzero: ldx #16
avz:    lda #0
        jsr addbyte
        dex
        bne avz
        rts

; senddevs: Block devices with bn entries from DEVTAB.
senddevs: lda #1                ; the count, then the entries
        sta tmp
        lda #0
        sta tmp2
        ldx bn
        beq sdhdr
sdmul:  lda tmp
        clc
        adc #ENTRYLEN
        sta tmp
        bcc sdnext
        inc tmp2
sdnext: dex
        bne sdmul
sdhdr:  lda #$C1
        jsr putb
        lda tmp
        jsr putb
        lda tmp2
        jsr putb
        lda #CMDBLKDEVS
        jsr putb
        lda #$C1 ^ CMDBLKDEVS
        eor tmp
        eor tmp2
        jsr putb
        lda #0
        sta peor
        lda bn
        jsr putpe
        lda #<DEVTAB
        sta sdget+1
        lda #>DEVTAB
        sta sdget+2
        lda tmp                 ; the entries' bytes: the length less the count
        sec
        sbc #1
        sta tmp
        bcs sdloop
        dec tmp2
sdloop: lda tmp
        ora tmp2
        beq sdend
sdget:  lda DEVTAB
        jsr putpe
        inc sdget+1
        bne sddec
        inc sdget+2
sddec:  lda tmp
        bne sddec2
        dec tmp2
sddec2: dec tmp
        jmp sdloop
sdend:  lda peor
        jmp putb

; Read blocks: each block read, and with verify read again and compared,
; then sent in a Block data packet. Then Status.
bread:  lda #OPREAD
        jsr bargs
        bcs brdone
brloop: lda index
        cmp count
        beq brdone
        jsr readblk
        bne brfail
        lda bvfy
        beq brsend
        jsr reread
        bne brfail
brsend: jsr sendblk
        jsr pollcancel
        jsr nextblk
        jmp brloop
brfail: sta err
brdone: jmp opdone

; Write blocks: for each block an Acknowledge with its index requests its
; Block data, checked by its CRC, with a NAK for another copy, up to
; ATTEMPTS times; then the block is written, and with verify read back and compared.
bwrite: lda #OPWRITE
        jsr bargs
        bcs bwdone
bwloop: lda index
        cmp count
        beq bwdone
        lda #ATTEMPTS
        sta btry
        lda #ACK
bwask:  ldx index
        ldy #0
        jsr sendack
        jsr getblk
        bcc bwgot
        dec btry
        beq bwlink
        lda #NAK
        jmp bwask
bwlink: lda #ERRLINK
        bne bwfail              ; always
bwgot:  jsr writeblk
        bne bwfail
        lda bvfy
        beq bwnext
        jsr reread
        bne bwfail
bwnext: jsr nextblk
        jmp bwloop
bwfail: sta err
bwdone: jmp opdone

; bargs: the request's fields, for the operation in A; C set, with
; ERRBLOCK, for a first block past SOS's 16 bits.
bargs:  sta op
        lda #0
        sta err
        sta index
        lda PKTBUF
        sta drive
        lda PKTBUF+1
        sta track
        lda PKTBUF+3
        sta bblk
        lda PKTBUF+4
        sta bblk+1
        lda PKTBUF+6
        sta count
        lda PKTBUF+7
        sta bvfy
        lda PKTBUF+5
        bne bahigh
        clc
        rts
bahigh: lda #ERRBLOCK
        sta err
        sec
        rts

; nextblk: the next block.
nextblk: inc bblk
        bne nbcount
        inc bblk+1
nbcount: inc index
        rts

; readblk, writeblk, readvfy: block bblk of device drive into BLKBUF, from
; it, or into VFYBUF, by D_READ and D_WRITE, made again once when SOS reports
; the disk switched. A is SOS's error, with Z set for none.
readblk: lda #<BLKBUF
        ldx #>BLKBUF
        jsr setread
        jmp dodread
readvfy: lda #<VFYBUF
        ldx #>VFYBUF
        jsr setread
dodread: .byte $00, SOSDREAD
        .word dreadlst
        cmp #SOSDISKSW
        bne drdone
        .byte $00, SOSDREAD
        .word dreadlst
drdone: cmp #0
        rts
setread: sta dreadlst+2
        stx dreadlst+3
        lda drive
        sta dreadlst+1
        lda bblk
        sta dreadlst+6
        lda bblk+1
        sta dreadlst+7
        rts
writeblk: lda drive
        sta dwritlst+1
        lda bblk
        sta dwritlst+6
        lda bblk+1
        sta dwritlst+7
        .byte $00, SOSDWRITE
        .word dwritlst
        cmp #SOSDISKSW
        bne dwdone
        .byte $00, SOSDWRITE
        .word dwritlst
dwdone: cmp #0
        rts

; reread: the block read again into VFYBUF and compared with BLKBUF; A is
; SOS's error or ERRVERIFY, with Z set when they match.
reread: jsr readvfy
        bne rrdone
        ldy #0
rrlo:   lda BLKBUF,y
        cmp VFYBUF,y
        bne rrbad
        iny
        bne rrlo
rrhi:   lda BLKBUF+256,y
        cmp VFYBUF+256,y
        bne rrbad
        iny
        bne rrhi
        lda #0
rrdone: rts
rrbad:  lda #ERRVERIFY
        rts

; sendblk: Block data with bblk and BLKBUF's 512 bytes and their CRC.
sendblk: ldx #0
sbhdr:  lda blkhdr,x
        jsr putb
        inx
        cpx #5
        bne sbhdr
        lda #0
        sta peor
        sta crclo
        sta crchi
        lda bblk
        jsr putpe
        lda bblk+1
        jsr putpe
        lda #0
        jsr putpe
        ldy #0
sblo:   lda BLKBUF,y
        jsr crcupd
        lda BLKBUF,y
        jsr putpe
        iny
        bne sblo
sbhi:   lda BLKBUF+256,y
        jsr crcupd
        lda BLKBUF+256,y
        jsr putpe
        iny
        bne sbhi
        lda crclo
        jsr putpe
        lda crchi
        jsr putpe
        lda peor
        jmp putb

blkhdr: .byte $C1, <517, >517, CMDBLKDATA, $C1 ^ <517 ^ >517 ^ CMDBLKDATA

; getblk: the host's Block data for bblk into BLKBUF. C is set on a failed
; CRC. Any other packet, or one for another block, is dropped.
getblk: jsr getenvt
        cmp #CMDBLKDATA
        bne getblk
        jsr getbq
        cmp bblk
        bne getblk
        jsr getbq
        cmp bblk+1
        bne getblk
        jsr getbq
        cmp #0
        bne getblk
        ldy #0
gblo:   jsr getbq
        sta BLKBUF,y
        iny
        bne gblo
gbhi:   jsr getbq
        sta BLKBUF+256,y
        iny
        bne gbhi
        jsr getbq
        sta tmp
        jsr getbq
        sta tmp2
        jsr getbq                ; the payload's EOR; the CRC checks the block
        lda #0
        sta crclo
        sta crchi
        ldy #0
gbclo:  lda BLKBUF,y
        jsr crcupd
        iny
        bne gbclo
gbchi:  lda BLKBUF+256,y
        jsr crcupd
        iny
        bne gbchi
        lda crclo
        cmp tmp
        bne gbfail
        lda crchi
        cmp tmp2
        bne gbfail
        clc
        rts
gbfail: sec
        rts

; pollcancel: the bytes received so far. A Cancel ends the operation, and with
; none it is dropped, as is any other byte: a resync here is for a reply that
; follows. X and Y are changed.
pollcancel: ldx rxpos
        cpx rxn
        bne pctake
        jsr fill
        ldx #0
        cpx rxn
        beq pcdone
pctake: lda RXBUF,x
        inx
        stx rxpos
        cmp #$DF
        bne pollcancel
        lda op
        beq pollcancel
        jmp cancel
pcdone: rts

; ---------------------------------------------------------------------------
; Packets
; ---------------------------------------------------------------------------

; sendready: Ready with the version, SOSFLAG, no drives, five zero bytes in
; the ROM identification's place, and the CRC selfcrc computed.
sendready: ldx #0
srloop: lda readypkt,x
        jsr putb
        inx
        cpx #readyend-readypkt
        bne srloop
        rts

readypkt: .byte $C1, $0B, $00, CMDREADY, $C1 ^ $0B ^ $00 ^ CMDREADY
          .byte <PROGVER, >PROGVER, SOSFLAG, 0
          .byte 0, 0, 0, 0, 0
readycrc: .byte 0, 0                ; selfcrc sets it, low byte first
readychk: .byte 0                   ; and the payload's EOR
readyend:

; sendack: Acknowledge with the kind in A, then X and Y. The PC doesn't send a
; packet before it, so the bytes already received are stale resyncs or a Cancel.
sendack: sta tmp
        stx tmp2
        sty tmp3
        jsr pollcancel
        jsr pcback              ; a write's packets have a silence's end written here
        ldx #0
saloop: lda ackhdr,x
        jsr putb
        inx
        cpx #5
        bne saloop
        lda tmp
        jsr putb
        lda tmp2
        jsr putb
        lda tmp3
        jsr putb
        lda tmp
        eor tmp2
        eor tmp3
        jmp putb

ackhdr: .byte $C1, $03, $00, CMDACK, $C1 ^ $03 ^ $00 ^ CMDACK

; sendstatus: Status with the operation, the device, its unit, the blocks
; done and the error.
sendstatus: ldx #0
ssloop: lda stathdr,x
        jsr putb
        inx
        cpx #5
        bne ssloop
        lda #0
        sta peor
        lda op
        jsr putpe
        lda drive
        jsr putpe
        lda track
        jsr putpe
        lda index
        jsr putpe
        lda err
        jsr putpe
        lda peor
        jmp putb

stathdr: .byte $C1, $05, $00, CMDSTATUS, $C1 ^ $05 ^ $00 ^ CMDSTATUS

; getenvt: an envelope, however long it takes to arrive. A and envcmd are the
; command and lenlo and lenhi the payload's length. Bytes that aren't an
; envelope with a good check are dropped. A Hello is taken here, as a new
; connection can start at any wait for a packet.
getenvt: lda #0
        sta inpkt
        sta beat
geskip: jsr getbt
        cmp #$C1
        bne geskip
        sta inpkt
        sta tmp
        jsr getbt
        sta lenlo
        eor tmp
        sta tmp
        jsr getbt
        sta lenhi
        eor tmp
        sta tmp
        jsr getbt
        sta envcmd
        eor tmp
        sta tmp
        jsr getbt
        cmp tmp
        bne getenvt
        lda envcmd
        cmp #CMDHELLO
        bne gedone
        jmp dohello
gedone: rts

; getpayload: a request's payload, at most 255 bytes, into PKTBUF, and its
; EOR checked. C is set on a bad EOR or a longer payload.
getpayload: lda lenhi
        bne gpfail
        lda lenlo
        beq gpdone
        ldy #0
        sty peor
gploop: jsr getbt
        sta PKTBUF,y
        eor peor
        sta peor
        iny
        cpy lenlo
        bne gploop
        jsr getbt
        cmp peor
        bne gpfail
gpdone: clc
        rts
gpfail: sec
        rts

; putpe: putb, adding A into peor.
putpe:  pha
        eor peor
        sta peor
        pla
        jmp putb

; crcupd: CRC-16/XMODEM of A into crclo and crchi, by the table. X and Y
; are saved and restored.
crcupd: stx savex
        eor crchi
        tax
        lda crclo
        eor CRCHI,x
        sta crchi
        lda CRCLO,x
        sta crclo
        ldx savex
        rts

; ---------------------------------------------------------------------------
; .RS232
; ---------------------------------------------------------------------------

; putb: A into TXBUF, written once TXMAX are there. X and Y are saved and restored.
putb:   stx savex
        ldx txn
        sta TXBUF,x
        inc txn
        ldx savex
        pha
        lda txn
        cmp #TXMAX
        bcc pbdone
        jsr flush
pbdone: pla
        rts

; flush: TXBUF written to .RS232, which waits for room in the driver's
; buffer, or to the 6551 run directly, with the bytes received meanwhile
; kept in RXBUF.
flush:  lda txn
        beq fldone
        bit direct
        bmi fldirect
        sta writelst+4
        .byte $00, SOSWRITE
        .word writelst
        lda #0
        sta txn
fldone: rts
fldirect: stx flushx
        sty flushy
        ldx #0
flwait: jsr rxpoll              ; the 6551 has room for one byte
flsend: lda ACIASTAT
        and #ACIATDRE
        beq flwait
        lda TXBUF,x
        sta ACIADATA
        inx
        cpx txn
        bne flwait
        lda #0
        sta txn
        ldx flushx
        ldy flushy
        rts

; fill: RXBUF refilled by READ, which with immediate read on returns what
; .RS232 has received, or from the 6551 run directly. rxn is the bytes
; read, and rxpos 0. RXBUF is a ring: rxpos is the next byte to take and
; rxn the next to put, and it is empty when they are equal. From the 6551,
; X and Y are changed.
fill:   lda #0
        sta rxpos
        sta rxn
        bit direct
        bmi fidirect
        .byte $00, SOSREAD
        .word readlst
        bne fidone
        lda readlst+6
        sta rxn
fidone: rts
fidirect: lda rxn               ; the bytes arriving together, until
        sta rxmark              ; RXGAP polls pass with none or RXBUF
fdgap:  ldx #RXGAP              ; is full
fdloop: jsr rxpoll
        lda rxn
        cmp rxmark
        beq fdnone
        sta rxmark
        clc
        adc #1
        cmp rxpos
        bne fdgap
        rts
fdnone: dex
        bne fdloop
        rts

; getbq: getbt, or getfast for the 6551 run directly.
getbq:  bit direct
        bmi getfast
        jmp getbt

; getfast: getbt in a path short enough for 115,200 baud, with the byte from
; RXBUF or the 6551. After 256 polls with none, getbt waits for it. X and Y are
; saved and restored.
getfast: sty gfy
        ldy rxpos
        cpy rxn
        beq gfpoll
        lda RXBUF,y
        iny
        sty rxpos
        sta tmp3
        jsr rxpoll
        lda tmp3
        jmp gfgot
gfpoll: lda #0
        sta pollo
gfwait: lda ACIASTAT
        and #ACIARDRF
        bne gfread
        inc pollo
        bne gfwait
        ldy gfy
        jmp getbt
gfread: lda ACIADATA
gfgot:  ldy gfy
        cmp #$DC
        bcc gfdone
        beq gfesc
        cmp #$E0
        bcs gfdone
        stx savex
        sty savey
        jmp gbres
gfesc:  jsr getfast
        eor #$20
gfdone: rts

; rxpoll: a byte the 6551 run directly has received put in RXBUF at rxn,
; unless RXBUF is full. A and Y are changed.
rxpoll: lda ACIASTAT
        and #ACIARDRF
        beq rpdone
        lda ACIADATA
        ldy rxn
        sta RXBUF,y
        iny
        cpy rxpos
        beq rpdone
        sty rxn
rpdone: rts

; getbt: the next byte of a packet, however long it takes to arrive, with the
; bytes put written first. The PC's reserved bytes are handled here: an
; escaped byte is put back as it was, a heartbeat is counted, and a resync or a
; Cancel ends the wait and what it is for. X and Y are saved and restored.
getbt:  stx savex
        sty savey
        lda #0
        sta quietn
        sta quietn+1
        ldx rxpos
        cpx rxn
        bne gbtake
        sta el
        sta el+1
        sta periods
        jsr flush
gbpoll: jsr fill
        ldx rxn
        bne gbtake0
        ldx #100                ; half a millisecond, or less when the
gbwait: bit direct              ; 6551 run directly has a byte
        bpl gbdelay
        lda ACIASTAT
        and #ACIARDRF
        bne gbpoll
gbdelay: dex
        bne gbwait
        jsr gbquiet
        jmp gbpoll
gbtake0: ldx #0
gbtake: lda RXBUF,x
        sta tmp3
        inx
        stx rxpos
        bit direct              ; a byte the 6551 has meanwhile
        bpl gbret
        jsr rxpoll
gbret:  lda tmp3
        ldx savex
        ldy savey
        cmp #$DC
        bcc gbdone
        cmp #$E0
        bcc gbres
gbdone: rts

; gbres: a reserved byte, with X and Y as getbt was given them. A heartbeat
; ends a gap, and the first of a wait starts one. A heartbeat that was received
; before getbt looked for it is not used, as part of its time was not counted.
gbres:  cmp #$DD
        beq gbbeat
        bcc gbesc
        cmp #$DF
        bne gbsync
        lda op                  ; with no operation, a Cancel is dropped
        beq gbagain
        jmp cancel
gbsync: jsr pcback
        jmp resync
gbesc:  jsr getbt
        eor #$20
        rts
gbbeat: lda beat
        beq gbfirst
        lda quietn
        ora quietn+1
        beq gbagain
        lda quietn+1
        sta gap+1
        bne gblong
        lda quietn
        cmp #FLOOR
        bcs gbgap
        lda #FLOOR
        bne gbgap               ; always
gblong: lda quietn
gbgap:  sta gap
gbfirst: lda #1
        sta beat
gbagain: ldx savex
        ldy savey
        jmp getbt

; setgap: the measure's starting value, 50 ms on the fastest Apple. Too long
; is safe, as silence is then found late.
setgap: lda #<(FLOOR * FASTEST)
        sta gap
        lda #>(FLOOR * FASTEST)
        sta gap+1
        rts

; gbquiet: a poll with no byte. A silent PC, and one that is gone, each have a
; line on the console once. Neither ends the wait, but a packet cut off by a PC
; that is gone has no resync coming, so it is dropped, and Ready follows. With
; the 6551 run directly, Escape ends an operation while the PC is silent; at a
; rate .RS232 runs, SOS has the keyboard. The 6551 run directly loses the bytes
; that arrive while a line is written, so in the middle of a packet a silent PC
; has no line, and pcback writes the line for its return.
gbquiet: lda quietn
        ora quietn+1
        bne gqcount
        lda pcstate             ; the first poll of a wait follows a byte, so a
        cmp #PCSILENT           ; silent PC is back, unless the last wait ended
        bcc gqcount             ; with none
        dec pcstate
gqcount: inc quietn
        bne gqgap
        inc quietn+1
        bne gqgap
        dec quietn+1            ; the most it counts
gqgap:  inc el
        bne gqcmp
        inc el+1
gqcmp:  lda el
        cmp gap
        bne gqkey
        lda el+1
        cmp gap+1
        bne gqkey
        lda #0
        sta el
        sta el+1
        inc periods
        lda periods
        cmp #SILENT
        beq gqsilent
        cmp #GONE
        bne gqkey
        lda pcstate
        beq gqdrop
        lda pclost
        bne gqdrop
        inc pclost
        ldx #msglost-msgs
        jsr showmsg
gqdrop: lda inpkt
        beq gqdone
gqend:  lda pcstate
        beq gqready
        lda #PCENDED
        sta pcstate
gqready: jmp resync
gqsilent: lda pcstate
        beq gqdone
        cmp #PCSILENT
        bcs gqdone
        lda #PCSILENT
        sta pcstate
        lda #0
        sta pclost
        lda inpkt
        bne gqdone
        ldx #msgquiet-msgs
        jmp showmsg
gqkey:  bit direct
        bpl gqdone
        lda pcstate
        cmp #PCSILENT
        bcc gqdone
        lda op
        ora inpkt
        beq gqdone
        lda KBD
        cmp #ESCKEY
        bne gqdone
        sta KBDSTRB
        beq gqend               ; always
gqdone: rts

; pcback: a packet or a resync arrived, so the PC is there, with a line on the
; console after a silence. It is called where the PC doesn't send: after a
; packet or a resync, and ahead of each Acknowledge.
pcback: lda pcstate
        cmp #PCHERE
        beq pbsame
        ldx #PCHERE
        stx pcstate
        ldx #0
        stx pclost
        cmp #PCROW
        bcc pbsame
        ldx #msgback-msgs
        jmp showmsg
pbsame: rts

; openrs: .RS232 opened and set up: 8 data bits, no parity, no protocol, no
; hardware handshake, immediate read, newline mode off, and the rate in the
; byte after progend. C is set when SOS has no .RS232 or returns an error
; for the setup.
openrs: .byte $00, SOSOPEN
        .word rsopen
        bne orfail
        lda rsref
        sta readlst+1
        sta writelst+1
        .byte $00, SOSDEVNUM
        .word devnumlst
        bne orfail
        lda rsdev
        sta dstatlst+1
        sta dctllst+1
        sta dstat3+1
        sta dnewlst+1
        lda #RSCONTROL
        sta dstatlst+2
        .byte $00, SOSDSTATUS
        .word dstatlst
        bne orfail
        lda progend
        sta speed
        jsr setbaud
        lda #RS8N1
        sta dcb+RSFORMAT
        lda #0
        sta dcb+RSPROTOCOL
        sta dcb+RSHANDSHK
        lda #RSON
        sta dcb+RSIMREAD
        jsr rsconfig
        bne orfail
        .byte $00, SOSDCTL
        .word dnewlst
        bne orfail
        jsr aciaset
        clc
        rts
orfail: sec
        rts

; rsconfig: the control parameters in dcb set, which resets the driver, and
; then the 6551 set for rate 0. A is SOS's error, with Z set for none.
rsconfig: lda #RSPARMS
        sta dcb
        .byte $00, SOSDCTL
        .word dctllst
        bne rcdone
        jsr aciaset
        lda #0
rcdone: rts

; setbaud: the driver's baud rate parameter from speed's rate, or the
; driver's fastest for rate 0, which aciaset sets after it.
setbaud: lda speed
        and #RATEMASK
        bne sbrate
        lda #RSFASTEST
sbrate: sta dcb+RSBAUD
        rts

; aciaset: for rate 0 in speed, I/O space on, the 6551 set for no
; interrupts and to speed, and direct set; for any other rate, direct
; clear.
aciaset: lda #0
        sta direct
        lda speed
        and #RATEMASK
        bne asdone
        lda EREG
        ora #ENVIO
        sta EREG
        lda #ACIANOIRQ
        sta ACIACMD
        lda speed
        sta ACIACTL
        lda #$80
        sta direct
        sei
asdone: rts

; rsstatus3: the driver's buffer sizes and counts into rsbufs; C is set
; when SOS returns an error.
rsstatus3: .byte $00, SOSDSTATUS
        .word dstat3
        cmp #1
        rts

; ---------------------------------------------------------------------------
; Console
; ---------------------------------------------------------------------------

; opencons: .CONSOLE opened for the messages; with no console, conref
; stays 0 and nothing is written.
opencons: .byte $00, SOSOPEN
        .word conopen
        beq ocdone
        lda #0
        sta conref
ocdone: lda conref
        sta conwrite+1
        rts

; showmsg: the message at msgs + X, ending in a zero byte, on a line by
; itself.
showmsg:    lda #0
        sta linen
syloop: lda msgs,x
        beq syend
        jsr lineput
        inx
        bne syloop
syend:  jmp lineend

; lineput: A, without bit 7, into LINEBUF at linen, which advances, up to
; 79 characters. X and Y are saved and restored.
lineput: stx linex
        and #$7F
        ldx linen
        cpx #79
        bcs lpdone
        sta LINEBUF,x
        inc linen
lpdone: ldx linex
        rts

; linedec: A, 0 to 99, as two digits into LINEBUF.
linedec: ldy #'0'
ldtens: cmp #10
        bcc ldones
        sbc #10
        iny
        jmp ldtens
ldones: pha
        tya
        jsr lineput
        pla
        clc
        adc #'0'
        jmp lineput

; lineend: LINEBUF's linen bytes written to the console with a return and
; a line feed.
lineend: ldx linen
        lda #CR
        sta LINEBUF,x
        inx
        lda #LF
        sta LINEBUF,x
        inx
        stx conwrite+4
        lda conref
        beq ledone
        .byte $00, SOSWRITE
        .word conwrite
ledone: rts

; ---------------------------------------------------------------------------
; Tables and timing
; ---------------------------------------------------------------------------

; mktables: the CRC-16/XMODEM table.
mktables: ldx #0
mkcrc:  lda #0
        sta crclo
        stx crchi
        ldy #8
mkbit:  asl crclo
        rol crchi
        bcc mknext
        lda crchi
        eor #$10
        sta crchi
        lda crclo
        eor #$21
        sta crclo
mknext: dey
        bne mkbit
        lda crclo
        sta CRCLO,x
        lda crchi
        sta CRCHI,x
        inx
        bne mkcrc
        rts

; selfcrc: the CRC-16/XMODEM of the program as loaded, SOSORG up to
; progend, into Ready, for the host to compare with the image it assembles,
; and Ready's EOR. The loop's load instruction advances the address in its
; operand, so the operand's two bytes are counted as assembled, SOSORG, not
; as they are when the loop reads them.
selfcrc: lda #0
        sta crclo
        sta crchi
        lda #<SOSORG
        sta scget+1
        lda #>SOSORG
        sta scget+2
scget:  lda SOSORG
        tay
        lda scget+1
        ldx scget+2
        cmp #<(scget+1)
        bne scnot1
        cpx #>(scget+1)
        bne scnot1
        ldy #<SOSORG
scnot1: cmp #<(scget+2)
        bne scnot2
        cpx #>(scget+2)
        bne scnot2
        ldy #>SOSORG
scnot2: tya
        jsr crcupd
        inc scget+1
        bne sccheck
        inc scget+2
sccheck: lda scget+1
        cmp #<progend
        bne scget
        lda scget+2
        cmp #>progend
        bne scget
        lda crclo
        sta readycrc
        lda crchi
        sta readycrc+1
        lda #<PROGVER ^ >PROGVER ^ SOSFLAG
        eor readycrc
        eor readycrc+1
        sta readychk
        rts

; delayms: about A milliseconds at the Apple ///'s 2 MHz.
delayms: tay
dmouter: ldx #200
dminner: dex
        bne dminner
        ldx #200
dminner2: dex
        bne dminner2
        dey
        bne dmouter
        rts

; ---------------------------------------------------------------------------
; SOS parameter lists
; ---------------------------------------------------------------------------

rsname:  .byte 6
         .text ".RS232"
conname: .byte 8
         .text ".CONSOLE"
rsopen:  .byte 4
         .word rsname
rsref:   .byte 0
         .word 0
         .byte 0
conopen: .byte 4
         .word conname
conref:  .byte 0
         .word 0
         .byte 0
devnumlst: .byte 2
         .word rsname
rsdev:   .byte 0
readlst: .byte 4, 0
         .word RXBUF, RXMAX, 0
writelst: .byte 3, 0
         .word TXBUF, 0
conwrite: .byte 3, 0
         .word LINEBUF, 0
closelst: .byte 1, 0
dstatlst: .byte 3, 0, RSCONTROL
         .word dcb
dctllst: .byte 3, 0, RSCONTROL
         .word dcb
dstat3:  .byte 3, 0, RSBUFFERS
         .word rsbufs
dnewlst: .byte 3, 0, RSNEWLINE
         .word newline
newline: .byte 0, CR               ; newline mode off
infolst: .byte 4, 0
         .word devname, devinfo
         .byte 7                   ; slot through total_blocks
dreadlst: .byte 5, 0
         .word BLKBUF, 512, 0, 0
dwritlst: .byte 4, 0
         .word BLKBUF, 512, 0
dcb:     .byte RSPARMS, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
rsbufs:  .byte 0, 0, 0, 0, 0, 0, 0, 0
devname: .byte 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
devinfo: .byte 0, 0, 0, 0, 0, 0, 0

; Messages, each ending in a zero byte.
msgs:
msgtitle: .text "CassoLink for the Apple ///"
          .byte 0
msgwait:  .text "Waiting for Casso Explorer on .RS232"
          .byte 0
msgquiet: .text "No reply"
          .byte 0
msgback:  .text "Connected"
          .byte 0
msglost:  .text "Link lost: no reply from the PC"
          .byte 0
msgnors:  .text "No .RS232 driver. Add it to SOS.DRIVER with the System Configuration Program."
          .byte 0

; The end of the program, where selfcrc stops. The CassoLink SOS disk puts
; the 6551 control byte for the link's speed here.
progend:
