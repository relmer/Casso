; ---------------------------------------------------------------------------
; Block: a module of the link program. ProDOS block devices and SmartPort
; units, read and written through their slot firmware (R41).
;
; A slot's firmware is a block device's when it has $20, $00 and $03 at
; $Cn01, $Cn03 and $Cn05 and isn't a Disk II's, whose byte at $CnFF is $00
; ($FF for 13 sectors). Its ProDOS entry is $Cn00 plus the byte at $CnFF. One
; with $00 at $Cn07 is a SmartPort, whose dispatch is three bytes past the
; ProDOS entry and whose STATUS lists its units.
;
; List block devices (CMDBLKLIST): no payload. Reply: Block devices
; (CMDBLKDEVS), a count, then per unit: its slot; its unit, a SmartPort
; unit's number or a ProDOS drive, 1 or 2; 1 for a SmartPort unit; its
; blocks, three bytes, low first; its kind, a SmartPort unit's type or $FF;
; and its volume name, 16 bytes as block 2's volume header has them, the
; first the name's length, or zeros when block 2 isn't a volume header;
; then a SmartPort unit's name from its device information block, 16 bytes,
; the first its length, and its subtype, or 17 zeros for a ProDOS driver's
; drive. Then RUNMAX, the blocks a read takes into RUNBUF before it sends them.
;
; A slot whose firmware is the Sider Multi-OS ROM's, with $59 at $CnFF and
; "(C) XEBEC" at $Cn50, has one more unit after its ProDOS drives: the whole
; drive, as unit 0 with kind $FE and 17 zeros for its names. Its block b is
; the drive's sectors 2b and 2b + 1, 256 bytes each. Its blocks are the
; cylinders times the heads times 16, from bytes $19 to $1B of sector 1,
; or 0 when sector 0 doesn't have "FIRST CLASS PERIPHERIALS" at $D0 or the
; sectors can't be read. A read or write of the unit is the ROM's command
; block call at $Cn1A, with A and Y at a READ ($08) or WRITE ($0A) of two
; sectors and the buffer's address; C set on return is error $27. The call
; is made at 1 MHz on a IIgs, as the ROM counts loops while it waits for
; the controller.
;
; Read blocks (CMDBLKREAD): the slot, the unit, the SmartPort flag, the first
; block (three bytes), the count, the flags (1 to verify, 2 for no CRC), the
; percentages at the request's start and end, the Full Send drive whose row
; has the progress, or 0, and the order's length and its blocks. The blocks
; are read RUNMAX at a time into RUNBUF, with verify read again and compared,
; and then sent, so a 3.5-inch disk's next sector isn't missed while a block
; is on the line. An order is for a request of one run: each of its bytes is a
; block to read, from the run's first, so the next block read is one the disk
; brings round after the firmware's return. With a length of 0, or any other
; than the run's, the blocks are read as they are numbered. Each goes in a
; Block plain packet (CMDBLKPLAIN): its number (three bytes), its 512 bytes and their
; CRC-16/XMODEM, low byte first, or 0 with no CRC; or, with runs of a byte, in
; a Block runs packet (CMDBLKRUNS), as sendrle has it. A block that fails
; ends the request once the blocks before it are sent. Then Status:
; the drive is the slot, the track the unit, the count the blocks done, and
; the error the firmware's ($27 I/O error, $28 no device, $2B write
; protected, $2F offline) or ERRVERIFY.
;
; Write blocks (CMDBLKWRITE): as Read blocks. For each block an Acknowledge
; with its index in the request is the request for it, and the host's Block data
; packet is checked by its CRC, with a NAK for another copy, up to 8 times;
; ERRLINK after that. The blocks are collected RUNMAX at a time in RUNBUF and
; then written, in the request's order, and with verify all read back and
; compared. When a block can't be written, the run is written again as it is
; numbered, so Status counts the blocks before that one. Some after it may
; have been written as well.
;
; Eject (CMDBLKEJECT): as Read blocks, with a count of 0. A SmartPort
; CONTROL call, code 4, ejects the unit's disk. Then Status, its error the
; firmware's, or ERRDRIVE for a unit that isn't a SmartPort's.
;
; Wait for a disk or a key (CMDBLKWAIT): a count of units, each unit's slot
; and unit, then lines drawn as Wait for key draws them. The keyboard is read
; as Wait for key reads it, with 1 to 8 for the drives, and every half
; second each unit's STATUS is read. The reply is Key: the key pressed, or
; for the first unit whose status has a disk in the drive, its place in the
; list from 1. A unit whose STATUS fails has no disk. Key 0 is sent every
; half second with neither, so a reset or unplugged Apple times out on the PC.
;
; A firmware call saves the zero page and restores it after, as a card's
; firmware may use any of it; $42 to $47 have a ProDOS driver's request.
; The Disk II's motor is turned off first. It runs on after a floppy
; operation, and a //c's SmartPort firmware loops until the motor stops
; before it uses the disk port.
; ---------------------------------------------------------------------------

; CMDBLKLIST and the other commands are assigned ahead of this source by
; LinkProgram, from CassoLinkCodec::kCommands.
BLKBUF     = $5E00              ; a block
VFYBUF     = $6000              ; and the same block read again
ZPBUF      = $6200              ; the zero page during a firmware call
DEVTAB     = $6300              ; each unit's entry in List's reply, to $67FF
PKTMEM     = DEVTAB             ; a Block runs packet, to $65FF, where no place is offered
STBUF      = $6800              ; a SmartPort STATUS's reply
MZBUF      = $6900              ; the module's zero page during a Sider's call
MZLEN      = $30
RUNBUF     = $6A00              ; a run of blocks, read before it is sent or received before it is written, to $8FFF
RUNMAX     = 19
ENTRYLEN   = 40                 ; an entry: slot, unit, SmartPort, blocks (3), kind, name (16), device (16), subtype
IDSTART    = 23                 ; the entry's device name
RAMREADY   = $077C              ; $A5 once a //c's RAM disk firmware has set it up
MAXUNITS   = 32
SLOTCXROM  = $C006              ; a //e's or a IIgs's slot firmware at $C100 to $CFFF; ignored elsewhere
TRIES      = 8

        .org $5000
        .byte 'C', 'M', 2, 10   ; block, version 10
        .word PROGVER
        .word modend - $5000
        .word 0                 ; the CRC, which the PC fills in
        .byte 5
        .byte CMDBLKLIST
        .word blist
        .byte CMDBLKREAD
        .word bread
        .byte CMDBLKWRITE
        .word bwrite
        .byte CMDBLKEJECT
        .word beject
        .byte CMDBLKWAIT
        .word bwait

; Zero page the program doesn't use, past the ProDOS driver's request.
bslot    = $50                  ; the slot
bunit    = $51                  ; the unit
bsp      = $52                  ; nonzero for a SmartPort unit
bblk     = $53                  ; and $54, $55: the block
bvfy     = $56                  ; nonzero to verify
bptr     = $57                  ; and $58: the block's buffer
bdev     = $59                  ; and $5A: the next entry in DEVTAB
bn       = $5B                  ; the units listed
bu       = $5C                  ; a SmartPort's unit being listed
bus      = $5D                  ; and its count of units
btry     = $5E                  ; the tries left for a block
bdrv     = $5F                  ; a ProDOS drive being listed
bcnt     = $60                  ; and $61, $62: a unit's blocks
bkind    = $63                  ; and its kind
blen     = $64                  ; and $65: a reply's length, or a block's CRC
bnocrc   = $66                  ; nonzero when a read's blocks go with no CRC
btmp     = $67                  ; sendblk: the CRC's low byte between a round's two bytes
rbyte    = $68                  ; sendrle: a run's byte
rfrom    = $69                  ; and where it starts in the page
rpages   = $6A                  ; the packet's whole pages written
rmode    = $6B                  ; 0 to write at rbase and up, 1 to the one address
rbase    = $6C                  ; and $6D: where the packet is written
rsp      = $6E                  ; the stack pointer, for a packet that grows too long
brun     = $6F                  ; nonzero when the last block read had runs
bsrc     = $70                  ; and $71: a block in RUNBUF, or the block reread checks
bgot     = $72                  ; the blocks of the run read or written
brn      = $73                  ; the blocks the run asks for, then the ones sent
bfirst   = $74                  ; and $75, $76: the run's first block
berr     = $77                  ; the error that ended the run, or 0
bwn      = $78                  ; Wait for a disk or a key: its units
bwi      = $79                  ; and the unit being read
bon      = $7A                  ; the length of the request's order, or 0
bsort    = $7B                  ; nonzero while a run is in that order
bop      = $7C                  ; runop: its operation
bidx     = $7D                  ; and its block, from the run's first
RESC     = $DB                  ; the escape byte in Block runs

; ---------------------------------------------------------------------------
; List block devices
; ---------------------------------------------------------------------------

blist:  sta SLOTCXROM           ; the slots' firmware, in case a BRK left the motherboard's in
        lda #0
        sta bn
        lda #<DEVTAB
        sta bdev
        lda #>DEVTAB
        sta bdev+1
        lda #1
        sta bslot
blslot: jsr isblock
        bcs blnext
        pha
        jsr entry
        pla
        bne blpd
        jsr listsp
        jmp blnext
blpd:   jsr listpd
        jsr listsid
blnext: inc bslot
        lda bslot
        cmp #8
        bne blslot
        jsr senddevs
        jmp p_main

; listsp: each block unit of bslot's SmartPort, from STATUS of unit 0 for
; the count and of each unit for its device information block.
listsp: lda #1
        sta bsp
        lda #0
        sta bunit
        jsr spstatus
        bcs lsdone
        lda STBUF
        sta bus
        lda #1
        sta bu
lsunit: lda bu
        cmp bus
        beq lsone
        bcs lsdone
lsone:  lda bu
        sta bunit
        lda #3                  ; the device information block
        jsr spstat
        bcs lsnext
        lda STBUF               ; a block device's status has bit 7 set
        bpl lsnext
        lda STBUF+1
        sta bcnt
        lda STBUF+2
        sta bcnt+1
        lda STBUF+3
        sta bcnt+2
        lda STBUF+21            ; its type
        sta bkind
        jsr addunit
        jsr addid
        jsr addname
lsnext: inc bu
        lda bn
        cmp #MAXUNITS
        bne lsunit
lsdone: rts

; listpd: drives 1 and 2 of bslot's ProDOS driver, each that STATUS finds,
; with the block count STATUS has in X and Y.
listpd: lda #0
        sta bsp
        sta bblk
        sta bblk+1
        sta bblk+2
        lda #1
        sta bdrv
lpdrv:  lda bdrv
        sta bunit
        jsr lpbuf
        lda #0                  ; STATUS
        jsr pdcall
        bcc lpgot
        jsr issider             ; a Sider's STATUS fails until the drive's
        bcs lpnext              ; first READ, so block 0 is read and STATUS
        jsr lpbuf               ; called again
        lda #1
        jsr pdcall
        bcs lpnext
        lda #0
        jsr pdcall
        bcs lpnext
lpgot:  stx bcnt
        sty bcnt+1
        txa
        ora bcnt+1
        bne lpadd
        jsr issider             ; a Sider's drive with no table has no blocks
        jsr lpbuf
        bcc lpnext
lpadd:  lda #0
        sta bcnt+2
        lda #$FF
        sta bkind
        jsr addunit
        jsr addid
        jsr addname
lpnext: inc bdrv
        lda bdrv
        cmp #3
        beq lpdone
        lda bn
        cmp #MAXUNITS
        bne lpdrv
lpdone: rts

; lpbuf: bptr at BLKBUF.
lpbuf:  lda #<BLKBUF
        sta bptr
        lda #>BLKBUF
        sta bptr+1
        rts

; listsid: bslot's whole drive as unit 0, kind $FE, when its firmware is the
; Sider Multi-OS ROM's. Block 0 is sectors 0 and 1: the size is 0 unless
; sector 0 has the Sider's text, and then sector 1's cylinders times its
; heads times 16.
listsid: lda bn
        cmp #MAXUNITS
        beq lxdone
        jsr issider
        bcs lxdone
        lda #0
        sta bsp
        sta bunit
        sta bblk
        sta bblk+1
        sta bblk+2
        sta bcnt
        sta bcnt+1
        sta bcnt+2
        lda #<BLKBUF
        sta bptr
        lda #>BLKBUF
        sta bptr+1
        lda #1
        jsr devio
        bcs lxadd
        ldx #SIDTXTLEN-1
lxtxt:  lda BLKBUF+$D0,x
        cmp sidtxt,x
        bne lxadd
        dex
        bpl lxtxt
        ldy BLKBUF+$11B         ; the heads, 1 to 8
        beq lxadd
        cpy #9
        bcs lxadd
lxmul:  clc                     ; the cylinders, high byte first, for each head
        lda bcnt
        adc BLKBUF+$11A
        sta bcnt
        lda bcnt+1
        adc BLKBUF+$119
        sta bcnt+1
        bcc lxhead
        inc bcnt+2
lxhead: dey
        bne lxmul
        ldx #4                  ; 16 blocks a track
lxshift: asl bcnt
        rol bcnt+1
        rol bcnt+2
        dex
        bne lxshift
lxadd:  lda #$FE
        sta bkind
        jsr addunit
        ldy #7
        lda #0
lxzero: sta (bdev),y
        iny
        cpy #ENTRYLEN
        bne lxzero
        jmp annext
lxdone: rts

; issider: C clear when bslot's firmware is the Sider Multi-OS ROM's.
issider: lda bslot
        ora #$C0
        sta bptr+1
        lda #0
        sta bptr
        ldy #$FF
        lda (bptr),y
        cmp #$59
        bne isno
        ldy #$50+SIDROMLEN-1
        ldx #SIDROMLEN-1
isrom:  lda (bptr),y
        cmp sidrom,x
        bne isno
        dey
        dex
        bpl isrom
        clc
        rts
isno:   sec
        rts

; addunit: the entry at bdev of bslot's bunit, with bsp, bcnt and bkind;
; bn counted. The name is addname's.
addunit: ldy #0
        lda bslot
        sta (bdev),y
        iny
        lda bunit
        sta (bdev),y
        iny
        lda bsp
        sta (bdev),y
        iny
        lda bcnt
        sta (bdev),y
        iny
        lda bcnt+1
        sta (bdev),y
        iny
        lda bcnt+2
        sta (bdev),y
        iny
        lda bkind
        sta (bdev),y
        inc bn
        rts

; addid: a SmartPort unit's name and subtype from its device information
; block in STBUF into the entry at bdev, the name as SOS has a device's: its
; length, then 15 characters. A ProDOS driver's drive has zeros.
addid:  ldy #IDSTART
        lda bsp
        beq aizero
        lda STBUF+4             ; the name's length
        cmp #16
        bcc ailen
        lda #15
ailen:  sta (bdev),y
        ldx #0
aicopy: iny
        lda STBUF+5,x
        sta (bdev),y
        inx
        cpx #15
        bne aicopy
        iny
        lda STBUF+22            ; the subtype
        sta (bdev),y
        rts
aizero: lda #0
aiz:    sta (bdev),y
        iny
        cpy #ENTRYLEN
        bne aiz
        rts

; addname: block 2's volume name into the entry at bdev, or zeros when the
; block can't be read or isn't a volume header; then bdev past the entry.
addname: lda #2
        sta bblk
        lda #0
        sta bblk+1
        sta bblk+2
        lda #<BLKBUF
        sta bptr
        lda #>BLKBUF
        sta bptr+1
        lda #1
        jsr devio
        ldy #7
        bcs anzero
        lda BLKBUF+4            ; storage type $F: a volume header
        and #$F0
        cmp #$F0
        bne anzero
        lda BLKBUF+4
        and #$0F
        sta (bdev),y
        ldx #0
ancopy: iny
        lda BLKBUF+5,x
        sta (bdev),y
        inx
        cpx #15
        bne ancopy
        jmp annext
anzero: lda #0
anz:    sta (bdev),y
        iny
        cpy #IDSTART
        bne anz
annext: lda bdev
        clc
        adc #ENTRYLEN
        sta bdev
        bcc andone
        inc bdev+1
andone: rts

; senddevs: Block devices with bn entries from DEVTAB.
senddevs: lda #0
        sta blen
        sta blen+1
        ldx bn
        beq sdlen
sdmul:  lda blen
        clc
        adc #ENTRYLEN
        sta blen
        bcc sdnext
        inc blen+1
sdnext: dex
        bne sdmul
sdlen:  lda blen                ; and the count and RUNMAX
        clc
        adc #2
        sta blen
        bcc sdhdr
        inc blen+1
sdhdr:  lda #$C1
        jsr p_putb
        lda blen
        jsr p_putb
        lda blen+1
        jsr p_putb
        lda #CMDBLKDEVS
        jsr p_putb
        lda #$C1 ^ CMDBLKDEVS
        eor blen
        eor blen+1
        jsr p_putb
        lda #0
        sta p_peor
        lda bn
        jsr p_putpe
        lda #<DEVTAB
        sta bdev
        lda #>DEVTAB
        sta bdev+1
        ldx bn
        beq sdend
sdunit: ldy #0
sdbyte: lda (bdev),y
        jsr p_putpe
        iny
        cpy #ENTRYLEN
        bne sdbyte
        lda bdev
        clc
        adc #ENTRYLEN
        sta bdev
        bcc sdunext
        inc bdev+1
sdunext: dex
        bne sdunit
sdend:  lda #RUNMAX
        jsr p_putpe
        lda p_peor
        jmp p_putb

; ---------------------------------------------------------------------------
; Read and write blocks
; ---------------------------------------------------------------------------

bread:  lda #p_OPREAD
        jsr bargs
        bcs brdone
        lda #0
        sta brun
brloop: lda p_index
        cmp p_count
        beq brdone
        jsr readrun
        jsr sendrun
        lda berr
        beq brloop
brfail: sta p_err
brdone: jmp bdone

bwrite: lda #p_OPWRITE
        jsr bargs
        bcs bwdone
bwloop: lda p_index
        cmp p_count
        beq bwdone
        jsr runsize
        jsr getrunblks
        lda #p_ERRLINK
        bcs bwfail
        lda #2
        jsr runop
        lda bvfy
        beq bwnext
        jsr runcheck
bwnext: ldx bgot
        beq bwerr
bwadd:  jsr incblk
        inc p_index
        dex
        bne bwadd
        jsr setbar
        jsr p_showprog
bwerr:  lda berr
        beq bwloop
bwfail: sta p_err
bwdone: jmp bdone

; getrunblks: the run's blocks from the host into RUNBUF, each requested with
; an Acknowledge of its index in the request, or a NAK for another copy. C is
; set when one doesn't arrive whole in TRIES. bblk is the run's first block
; after. The bytes received so far are dropped first, as the PC may have sent
; a resync during the last run's write.
getrunblks: jsr p_pollcancel
        lda #0
        sta bidx
grnext: lda #TRIES
        sta btry
        lda #p_ACK
grask:  pha
        jsr runblk
        lda p_index
        clc
        adc bidx
        tax
        pla
        ldy #0
        jsr p_sendack
        jsr getblk
        bcc grgot
        ifdef p_CASSETTE
        jsr p_drain
        endif
        lda #p_NAK
        dec btry
        bne grask
        sec
        rts
grgot:  inc bidx
        lda bidx
        cmp brn
        bne grnext
        jsr runfirst
        clc
        rts

; bargs: the request's fields, for the operation in A; C set, with
; ERRDRIVE, when the slot's firmware isn't a block device's. Errors aren't
; drawn on the Apple, as the PC reports them in words.
bargs:  sta p_op
        lda #0
        sta p_err
        sta p_index
        sta p_wpbit
        sta p_misses
        lda #1
        sta p_quiet
        lda p_PKTBUF
        sta bslot
        sta p_drive
        lda p_PKTBUF+1
        sta bunit
        sta p_track
        lda p_PKTBUF+2
        sta bsp
        lda p_PKTBUF+3
        sta bblk
        lda p_PKTBUF+4
        sta bblk+1
        lda p_PKTBUF+5
        sta bblk+2
        lda p_PKTBUF+6
        sta p_count
        lda p_PKTBUF+7
        and #1
        sta bvfy
        lda p_PKTBUF+7
        and #2
        sta bnocrc
        lda #$2C                ; BIT abs: each CRC update is run
        ldx bnocrc
        beq bacrc
        lda #$4C                ; JMP abs: and with no CRC, passed over
bacrc:  sta srfcrc
        sta srecrc
        lda p_PKTBUF+8
        sta p_plo
        lda p_PKTBUF+9
        sta p_phi
        lda p_PKTBUF+10
        sta p_bardrv
        ldx p_PKTBUF+11         ; the order's length, and its blocks
        cpx #RUNMAX+1
        bcc baorder
        ldx #0
baorder: stx bon
        txa
        beq babar
bacopy: lda p_PKTBUF+11,x
        sta bord-1,x
        dex
        bne bacopy
babar:
        jsr setbar
        jsr p_showop
        lda bslot
        beq badrive
        cmp #8
        bcs badrive
        jsr isblock
        bcs badrive
        jsr entry
        clc
        rts
badrive: lda #p_ERRDRIVE
        sta p_err
        sec
        rts

; readrun: up to RUNMAX of the request's blocks left read into RUNBUF, bgot
; of them, and berr the error of the block that ended the run, or 0.
readrun: jsr runsize
        lda #1
        jsr runop
        lda bvfy
        beq rnread
        jsr runcheck
rnread: jmp runstart

; runsize: brn, the blocks of the next run, and bfirst, its first.
runsize: lda p_count
        sec
        sbc p_index
        cmp #RUNMAX
        bcc rzset
        lda #RUNMAX
rzset:  sta brn
        lda bblk
        sta bfirst
        lda bblk+1
        sta bfirst+1
        lda bblk+2
        sta bfirst+2
        rts

; runblk: block bidx of the run: bblk, and bsrc and bptr at its place in
; RUNBUF.
runblk: lda bidx
        clc
        adc bfirst
        sta bblk
        lda bfirst+1
        adc #0
        sta bblk+1
        lda bfirst+2
        adc #0
        sta bblk+2
        lda #<RUNBUF
        sta bsrc
        sta bptr
        lda bidx
        asl a
        clc
        adc #>RUNBUF
        sta bsrc+1
        sta bptr+1
        rts

; runcheck: the run's bgot blocks read again and compared with RUNBUF. bgot
; is then the blocks before the first that differs, with ERRVERIFY or its
; read's error in berr; with none, berr is the one runcheck was called with.
runcheck: lda bgot
        sta brn
        lda berr
        pha
        lda #3
        jsr runop
        pla
        ldx berr
        bne rcdone
        sta berr
rcdone: rts

; runop: the run's brn blocks read into RUNBUF (A = 1), written from it (2),
; or read again and compared with it (3), in the request's order when it is
; for as many blocks. When one fails, the run is started again with the
; blocks as they are numbered, so bgot is the blocks before the one that
; fails, and berr its error, or 0. bblk is the run's first block after. A
; Sider's zero page is saved once for the run, as sidcall has it with zplazy
; set.
runop:  sta bop
        lda #1
        sta zplazy
        lda bon
        cmp brn
        beq rosort
        lda #0
rosort: sta bsort
roagain: lda #0
        sta bgot
        sta berr
roloop: lda bgot
        cmp brn
        beq roend
        ldx bsort
        beq roplace
        tax
        lda bord,x
roplace: sta bidx
        jsr runblk
        lda bop
        cmp #3
        beq rocmp
        jsr devio
        bcs rofail
        bcc rodone              ; always
rocmp:  jsr reread
        bcs rofail
rodone: inc bgot
        bne roloop              ; always
rofail: ldx bsort
        beq roerr
        ldx #0
        stx bsort
        beq roagain             ; always
roerr:  sta berr
roend:  lda #0
        sta zplazy
        jsr zpback
        ; falls through

; runfirst: bblk at the run's first block.
runfirst: lda bfirst
        sta bblk
        lda bfirst+1
        sta bblk+1
        lda bfirst+2
        sta bblk+2
        rts

bord:   .ds RUNMAX              ; the request's order
; runstart: bsrc at the first block of RUNBUF.
runstart: lda #<RUNBUF
        sta bsrc
        lda #>RUNBUF
        sta bsrc+1
        rts

; sendrun: the bgot blocks of RUNBUF sent, each into the datagram except
; with verify or after a block with runs, as the next likely has them, and
; otherwise from RUNBUF as it is.
sendrun: jsr runstart
        lda #0
        sta brn
snloop: lda brn
        cmp bgot
        beq sndone
        lda bvfy
        ora brun
        bne snbuf
        jsr p_rawbeg
        bcs snbuf
        sta rbase
        sty rbase+1
        clc
        adc #8                  ; past the envelope and the block number
        sta bptr
        tya
        adc #0
        sta bptr+1
        jsr cprun
        jsr sendraw
        jmp snnext
snbuf:  lda bsrc                ; sent from RUNBUF where it is
        ldy bsrc+1
        jsr setsrc
        jsr sendrle
snnext: jsr p_pollcancel
        jsr nextblk
        inc bsrc+1
        inc bsrc+1
        inc brn
        jmp snloop
sndone: rts

; cprun: the block at bsrc copied to bptr.
cprun:  ldy #0
cprlo:  lda (bsrc),y
        sta (bptr),y
        iny
        bne cprlo
        inc bsrc+1
        inc bptr+1
cprhi:  lda (bsrc),y
        sta (bptr),y
        iny
        bne cprhi
        dec bsrc+1
        dec bptr+1
        rts

; nextblk: the next block, and the request's progress drawn every eighth
; block and at the request's last, as drawing it costs about a tenth of a
; Sider's block; incblk: the next block alone.
nextblk: jsr incblk
        inc p_index
        lda bblk
        and #7
        beq nbshow
        lda p_index
        cmp p_count
        bne nbdone
nbshow: jsr setbar
        jmp p_showprog
nbdone: rts

; setbar: the block over the progress, bblk.
setbar: lda bblk
        sta p_barblk
        lda bblk+1
        sta p_barblk+1
        rts

; bdone: the request's Status, and no Full Send drive's progress after it.
bdone:  lda #0
        sta p_bardrv
        jmp p_opdone
incblk: inc bblk
        bne ibdone
        inc bblk+1
        bne ibdone
        inc bblk+2
ibdone: rts

; reread: the block read again into VFYBUF and compared with the one at
; bsrc; the C set with the firmware's error or ERRVERIFY in A.
reread: lda #<VFYBUF
        sta bptr
        lda #>VFYBUF
        sta bptr+1
        lda #1
        jsr devio
        bcs rrdone
        ldy #0
rrlo:   lda (bsrc),y
        cmp VFYBUF,y
        bne rrbad
        iny
        bne rrlo
        inc bsrc+1
rrhi:   lda (bsrc),y
        cmp VFYBUF+256,y
        bne rrhbad
        iny
        bne rrhi
        dec bsrc+1
        clc
rrdone: rts
rrhbad: dec bsrc+1
rrbad:  lda #p_ERRVERIFY
        sec
        rts

; sendblk: Block plain with bblk, the block's 512 bytes and their CRC, or 0 for
; a read with no CRC. The CRC is found two bytes a round, by the tables
; inline. Block plain's EOR isn't checked, so it is 0, and the block is put
; whole by putblk.
sendblk: lda #0
        sta p_crclo
        sta p_crchi
        lda bnocrc
        bne sbsend
        jsr blkcrc
        jmp sbsend

; blkcrc: the CRC of the block at the address setsrc set, two bytes a round,
; into crclo and crchi.
blkcrc: ldy #0
sblo:
sbl0:   lda BLKBUF,y
        eor p_crchi
        tax
        lda p_CRCLO,x
        sta btmp
        lda p_crclo
        eor p_CRCHI,x
sbl1:   eor BLKBUF+1,y
        tax
        lda btmp
        eor p_CRCHI,x
        sta p_crchi
        lda p_CRCLO,x
        sta p_crclo
        iny
        iny
        bne sblo
sbhi:
sbh0:   lda BLKBUF+256,y
        eor p_crchi
        tax
        lda p_CRCLO,x
        sta btmp
        lda p_crclo
        eor p_CRCHI,x
sbh1:   eor BLKBUF+257,y
        tax
        lda btmp
        eor p_CRCHI,x
        sta p_crchi
        lda p_CRCLO,x
        sta p_crclo
        iny
        iny
        bne sbhi
        rts
sbsend: lda bblk
        sta bknum
        lda bblk+1
        sta bknum+1
        lda bblk+2
        sta bknum+2
        ldx #0
sbhdr:  lda blkhdr,x
        jsr p_putb
        inx
        cpx #8
        bne sbhdr
        lda bpage
        jsr p_putblk
        lda p_crclo
        jsr p_putb
        lda p_crchi
        jsr p_putb
        lda #0
        jmp p_putb

; blkhdr: Block plain's envelope, then the block number, which sendblk
; writes into it.
blkhdr: .byte $C1, <517, >517, CMDBLKPLAIN, $C1 ^ <517 ^ >517 ^ CMDBLKPLAIN
bknum:  .byte 0, 0, 0

; setsrc: the block's bytes at A (low) and Y (high) for hasruns and blkcrc,
; set in their code, and its first page in bpage for the others.
setsrc: sty bpage
        sta smp0+1
        sta sbl0+1
        sty smp0+2
        sty sbl0+2
        iny
        sta smp2+1
        sta sbh0+1
        sty smp2+2
        sty sbh0+2
        dey
        clc
        adc #1
        bcc ssnext
        iny
ssnext: sta smp1+1
        sta sbl1+1
        sty smp1+2
        sty sbl1+2
        iny
        sta smp3+1
        sta sbh1+1
        sty smp3+2
        sty sbh1+2
        rts

; sendraw: the block read into the datagram at rbase, past its envelope and
; number, sent there as Block plain. With runs where hasruns looks, it is
; copied to BLKBUF and sent as sendrle sends it.
sendraw: lda bptr
        ldy bptr+1
        jsr setsrc
        jsr hasruns
        bcc srwhole
        lda #1
        sta brun
        jsr cpblk
        lda #<BLKBUF
        ldy #>BLKBUF
        jsr setsrc
        jmp srtry
srwhole: lda #0
        sta p_crclo
        sta p_crchi
        lda bnocrc
        bne srwnum
        jsr blkcrc
srwnum: lda bblk
        sta bknum
        lda bblk+1
        sta bknum+1
        lda bblk+2
        sta bknum+2
        ldy #7
srwhdr: lda blkhdr,y
        sta (rbase),y
        dey
        bpl srwhdr
        inc bptr+1              ; the CRC and EOR after the block's 512 bytes
        inc bptr+1
        ldy #0
        lda p_crclo
        sta (bptr),y
        iny
        lda p_crchi
        sta (bptr),y
        iny
        lda #0
        sta (bptr),y
        dec bptr+1
        dec bptr+1
        lda #<523
        sta p_rletot
        lda #>523
        sta p_rletot+1
        jmp p_rleend

; cpblk: the block at bptr copied to BLKBUF.
cpblk:  ldy #0
cplo:   lda (bptr),y
        sta BLKBUF,y
        iny
        bne cplo
        inc bptr+1
cphi:   lda (bptr),y
        sta BLKBUF+256,y
        iny
        bne cphi
        dec bptr+1
        rts

; sendrle: Block runs with bblk and the block's bytes, the packet written whole
; where rlebeg returns, or at PKTMEM and sent through putb where it offers no
; place. Each byte is sent as it is, a run of n + 4 of a byte
; within a page as RESC, n and the byte, and a RESC alone as RESC, $FF. The CRC
; is of the block number and the bytes as sent, and the packet's EOR is 0,
; which the PC doesn't check for Block runs. One pass finds the runs and the
; CRC and writes the packet, with each store's address set in the code. With a
; packet that would pass three pages, the block is sent
; as Block data instead. So is a block with no two bytes alike at any of 32
; places 16 bytes apart, since looking for runs in it would cost more than
; they save.
sendrle: jsr hasruns
        lda #0
        rol a
        sta brun
        bne srtry
        jmp sendblk

; hasruns: the carry set when the block at the address setsrc set has two
; bytes alike at any of 32 places 16 bytes apart.
hasruns: ldx #0
srsamp:
smp0:   lda BLKBUF,x
smp1:   cmp BLKBUF+1,x
        beq srhas
smp2:   lda BLKBUF+256,x
smp3:   cmp BLKBUF+257,x
        beq srhas
        txa
        clc
        adc #16
        tax
        bne srsamp
        clc
        rts
srhas:  sec
        rts
srtry:  ldx #0
        stx rlocal
        jsr p_rlebeg
        bcc srgo
        inc rlocal              ; no place offered: PKTMEM, sent through putb
        lda #<PKTMEM
        ldy #>PKTMEM
        ldx #0
srgo:   sta rbase
        sty rbase+1
        stx rmode
        sta srst+1
        sty srst+2
        sta srfast+1
        sty srfast+2
        lda #$9D                ; STA abs,X: up from the address
        cpx #0
        beq srop
        lda #$8D                ; STA abs: the one address
srop:   sta srst
        sta srfast
        tsx
        stx rsp
        lda #0
        sta rpages
        sta p_crclo
        sta p_crchi
        tax
        lda #$C1                ; the envelope, its length and check set after
        jsr srout
        lda #0
        jsr srout
        jsr srout
        lda #CMDBLKRUNS
        jsr srout
        lda #0
        jsr srout
        lda bblk
        jsr sremit
        lda bblk+1
        jsr sremit
        lda bblk+2
        jsr sremit
        lda bpage
        jsr srpagein
        lda bpage
        clc
        adc #1
        jsr srpagein
        lda p_crclo
        jsr srout
        lda p_crchi
        jsr srout
        lda #0
        jsr srout
        stx p_rletot
        lda rpages
        sta p_rletot+1
        txa                     ; the payload: all but the envelope and EOR
        sec
        sbc #6
        sta p_rlehdr
        lda rpages
        sbc #0
        sta p_rlehdr+1
        lda #CMDBLKRUNS
        sta p_rlehdr+2
        eor #$C1
        eor p_rlehdr
        eor p_rlehdr+1
        sta p_rlehdr+3
        lda rmode
        bne srsend
        ldy #1
        lda p_rlehdr
        sta (rbase),y
        iny
        lda p_rlehdr+1
        sta (rbase),y
        ldy #4
        lda p_rlehdr+3
        sta (rbase),y
srsend: lda rlocal
        bne srlsize
        jmp p_rleend
srlsize: lda rpages              ; with no bytes saved, Block data
        cmp #2
        bcc srlocal
        jmp sendblk

; srlocal: the packet at PKTMEM, rletot bytes, through putb, which keeps X.
srlocal: lda #>PKTMEM
        sta srlget+2
        clc
        adc rpages
        sta rfrom               ; the packet's last page
        ldx #0
srlloop: lda srlget+2
        cmp rfrom
        bne srlget
        cpx p_rletot
        beq srldone
srlget: lda PKTMEM,x
        jsr p_putb
        inx
        bne srlloop
        inc srlget+2
        bne srlloop             ; always
srldone: rts

; srpagein: the page in A of the block, as its bytes and runs.
srpagein: sta srsrc+2
        sta srnext+2
        sta srrcmp+2
        ldy #0
srloop:
srsrc:  lda BLKBUF,y
srnext: cmp BLKBUF+1,y
        beq srrun
        cmp #RESC
        beq sresc
srfast: sta $FFFF,x             ; a byte as it is, with its CRC inline
srfcrc: bit srfnext               ; a JMP with no CRC
        eor p_crchi
        sta srfh+1
        sta srfl+1
        lda p_crclo
srfh:   eor p_CRCHI
        sta p_crchi
srfl:   lda p_CRCLO
        sta p_crclo
srfnext: inx
        bne srfx
        jsr srpage
srfx:   iny
        bne srloop
        rts
sresc:  jsr sremit
        lda #$FF
        jsr sremit
        jmp srfx
srrun:  sta rbyte
        sty rfrom
srrl:   iny
        beq srrend
srrcmp: cmp BLKBUF,y
        beq srrl
srrend: tya                     ; the run's length, 0 for the whole page
        sec
        sbc rfrom
        beq srlong
        cmp #4
        bcs srlong
        sta rfrom               ; under 4: each byte as it is
srshort: lda rbyte
        cmp #RESC
        bne srsone
        jsr sremit
        lda #$FF
srsone: jsr sremit
        dec rfrom
        bne srshort
        beq srrdone             ; always
srlong: sec
        sbc #4
        pha
        lda #RESC
        jsr sremit
        pla
        jsr sremit
        lda rbyte
        jsr sremit
srrdone: cpy #0
        bne srloop
        rts

; sremit: A at the packet's next byte, with its CRC. Y is kept.
sremit:
srecrc: bit srout                 ; a JMP with no CRC
        pha
        eor p_crchi
        sta srch+1
        sta srcl+1
        lda p_crclo
srch:   eor p_CRCHI
        sta p_crchi
srcl:   lda p_CRCLO
        sta p_crclo
        pla
        ; falls through

; srout: A at the packet's next byte. Y is kept.
srout:
srst:   sta $FFFF,x
        inx
        bne sroret
        jsr srpage
sroret: rts

; srpage: a page of the packet written. Past three, the block is sent as
; Block data, from sendrle's caller.
srpage: inc rpages
        lda rpages
        cmp #3
        bcs srtoo
        lda rmode
        bne srpgret
        inc srst+2
        inc srfast+2
srpgret: rts
srtoo:  ldx rsp
        txs
        jmp sendblk

; getblk: the host's Block data for bblk into the 512 bytes at bsrc. C is set
; on a failed CRC, and in the cassette build on a timeout. Any other packet,
; or one for another block, is dropped. The bytes are stored as they arrive
; and checked after, as at the line's speed there are too few cycles a byte
; for the CRC as well.
getblk: jsr p_getenvt
        ifdef p_CASSETTE
        bcs gbfail
        cmp #CMDCANCEL
        bne gbcmd
        jmp p_cancel
gbcmd:
        endif
        cmp #CMDBLKDATA
        bne gbother
        ldx #0
gbnum:  jsr p_getbtq
        bcs gbfail
        cmp bblk,x
        bne gbother
        inx
        cpx #3
        bne gbnum
        beq gbdata              ; always
gbother:
        ifndef p_CASSETTE
        jmp getblk
        endif
gbfail: sec
        rts
gbdata: ldy #0
        ifdef p_W5100
        lda bsrc
        sta p_ptr
        lda bsrc+1
        sta p_ptr+1
        tya
        jsr p_getrun
        inc p_ptr+1
        tya
        jsr p_getrun
        else
gblo:   jsr p_getbtq
        bcs gbfail
        sta (bsrc),y
        iny
        bne gblo
        inc bsrc+1
gbhi:   jsr p_getbtq
        bcs gbfail
        sta (bsrc),y
        iny
        bne gbhi
        dec bsrc+1
        endif
        jsr p_getbtq
        bcs gbfail
        sta blen
        jsr p_getbtq
        bcs gbfail
        sta blen+1
        jsr p_getbtq            ; the payload's EOR; the CRC checks the block
        bcs gbfail
        lda bsrc
        ldy bsrc+1
        jsr setsrc
        lda #0
        sta p_crclo
        sta p_crchi
        jsr blkcrc
        lda p_crclo
        cmp blen
        bne gbfail
        lda p_crchi
        cmp blen+1
        bne gbfail
        clc
        rts

; ---------------------------------------------------------------------------
; Eject, and Wait for a disk or a key
; ---------------------------------------------------------------------------

beject: lda #p_OPREAD
        jsr bargs
        bcs bedone
        lda bsp
        bne bego
        lda #p_ERRDRIVE
        bne befail              ; always
bego:   lda #3
        sta splist
        lda bunit
        sta splist+1
        lda #<ejlist
        sta splist+2
        lda #>ejlist
        sta splist+3
        lda #4                  ; the control code: eject
        sta splist+4
        lda #4                  ; CONTROL
        jsr spcall
        bcc bedone
befail: sta p_err
bedone: jmp bdone

ejlist: .byte 0, 0              ; the control list: its length, none

bwait:  jsr p_motoroff
        lda #p_OPDISK
        sta p_op
        jsr p_showop
        sta $C010
        lda p_PKTBUF
        sta bwn
        asl a
        clc
        adc #1
        sta p_left
        lda #p_FSPROMPT
        sta p_sbyte
wdline: ldx p_sbyte
        jsr p_fsrow
wdchar: ldx p_left
        cpx p_lenlo
        bcs wdround
        inc p_left
        lda p_PKTBUF,x
        beq wdnext
        jsr p_putch
        jmp wdchar
wdnext: inc p_sbyte
        jmp wdline
wdround: lda #p_WKROUNDS / 2
        sta p_tries
wdpoll: jsr p_wkwait
        bcc wdtick
        jsr keymap
        bne wdsend
        jmp wdpoll
wdtick: jsr hasdisk
        bcc wdsend
        lda #0
        jsr p_sendkey
        ifdef p_BUFFERED
        jsr p_flush
        endif
        jmp wdround
wdsend: jsr p_sendkey
        jsr p_fsclear
        jmp p_main

; keymap: the key in A as Wait for a disk or a key sends it, with Z clear,
; or 0 with Z set for a key it passes over. Lower case is upper case.
keymap: cmp #$A0
        beq kmok
        cmp #$B1
        bcc kmno
        cmp #$B9
        bcc kmok
        and #$DF
        cmp #$D6
        beq kmok
        cmp #$D0
        beq kmok
        cmp #$D1
        beq kmok
kmno:   lda #0
        rts
kmok:   ora #0
        rts

; hasdisk: C clear with A the place from 1 of the first unit in the request
; whose STATUS has a disk in the drive; C set when none has.
hasdisk: lda #0
        sta bwi
hdloop: lda bwi
        cmp bwn
        beq hdnone
        asl a
        tax
        lda p_PKTBUF+1,x
        sta bslot
        lda p_PKTBUF+2,x
        sta bunit
        jsr isblock
        bcs hdnext
        cmp #0
        bne hdnext              ; a ProDOS driver alone, with no STATUS
        jsr entry
        jsr spstatus
        bcs hdnext
        lda STBUF
        and #$10                ; the disk in the drive
        bne hdhas
hdnext: inc bwi
        jmp hdloop
hdhas:  lda bwi
        clc
        adc #1
        clc
        rts
hdnone: sec
        rts

; ---------------------------------------------------------------------------
; Firmware
; ---------------------------------------------------------------------------

; isblock: C clear when bslot's firmware is a block device's, with A
; 0 for a SmartPort and nonzero for a ProDOS driver alone. A //c's slot 4 is
; its memory card's RAM disk, and is passed over until the RAM disk is set
; up: the firmware's first call sizes the card and formats the RAM disk, and
; with no card that format never ends.
isblock: lda bslot
        ora #$C0
        sta bptr+1
        lda #0
        sta bptr
        ldy #1
        lda (bptr),y
        cmp #$20
        bne ibno
        ldy #3
        lda (bptr),y
        bne ibno
        ldy #5
        lda (bptr),y
        cmp #$03
        bne ibno
        ldy #$FF
        lda (bptr),y
        beq ibno                ; a Disk II
        cmp #$FF
        beq ibno                ; a 13-sector Disk II
        lda bslot
        cmp #4
        bne ibfw
        lda p_readyrom          ; a //c has $06 at $FBB3 and $00 at $FBC0
        cmp #$06
        bne ibfw
        lda p_readyrom+1
        bne ibfw
        lda RAMREADY
        cmp #$A5
        bne ibno                ; a //c's RAM disk that isn't set up
ibfw:   ldy #7
        lda (bptr),y
        beq ibsp
        lda #1
ibsp:   clc
        rts
ibno:   sec
        rts

; entry: pdjmp at bslot's ProDOS entry, $Cn00 plus the byte at $CnFF, and
; spjsr at its SmartPort dispatch, three bytes past it. On a IIgs, fwslow is
; nonzero for a SmartPort whose ID byte at $CnFB is 0, a UniDisk 3.5 card's:
; its ROM times the drive with counted loops, so it is called at 1 MHz. A
; IIgs's built-in SmartPort and a SCSI card's have bits set there.
entry:  lda bslot
        ora #$C0
        sta bptr+1
        sta pdjmp+2
        sta spjsr+2
        lda #$FF
        sta bptr
        ldy #0
        lda (bptr),y
        sta pdjmp+1
        clc
        adc #3
        sta spjsr+1
        sty fwslow
        bit p_fastm
        bpl endone
        ldy #$FC                ; $CnFB, from $CnFF in the page before
        dec bptr+1
        lda (bptr),y
        ldy #$08                ; and $CnFF+8 less a page, $Cn07
        ora (bptr),y
        bne endone
        inc fwslow
endone: rts

; fwspeed: 1 MHz ahead of a call when fwslow is set; fwdone ends it.
fwspeed: lda fwslow
        beq endone
        jmp p_slow

; devio: block bblk of the unit read (A = 1) or written (A = 2) at bptr,
; through its SmartPort or its ProDOS driver, whose commands have the same
; numbers, or for unit 0 through the Sider ROM's command block call. C is
; set with the error in A.
devio:  ldx bsp
        bne dvsp
        ldx bunit
        bne dvpd
        jmp sidcall             ; unit 0: a Sider's whole drive
dvpd:   jmp pdcall
dvsp:   sta spcmd
        lda #3
        sta splist
        lda bunit
        sta splist+1
        lda bptr
        sta splist+2
        lda bptr+1
        sta splist+3
        lda bblk
        sta splist+4
        lda bblk+1
        sta splist+5
        lda bblk+2
        sta splist+6
        lda spcmd
        jmp spcall

; spstatus: STATUS of bunit's count of units, code 0, into STBUF; spstat:
; STATUS with the code in A. C is set with the error in A.
spstatus: lda #0
spstat: sta splist+4
        lda #3
        sta splist
        lda bunit
        sta splist+1
        lda #<STBUF
        sta splist+2
        lda #>STBUF
        sta splist+3
        lda #0
        jmp spcall

; pdcall: the ProDOS driver's command A for bunit's drive, block bblk, at
; bptr. C is set with the error in A; after STATUS, X and Y have
; the block count, low byte first.
pdcall: sta fwcmd
        jsr p_motoroff
        jsr zpsave
        lda fwcmd
        sta $42
        lda bslot               ; the unit: drive 2 in bit 7, the slot in bits 4 to 6
        asl a
        asl a
        asl a
        asl a
        ldx bunit
        cpx #2
        bne pdunit
        ora #$80
pdunit: sta $43
        lda bptr
        sta $44
        lda bptr+1
        sta $45
        lda bblk
        sta $46
        lda bblk+1
        sta $47
        jsr fwspeed
        php
        sei
        jsr pdjmp
        jmp fwdone
pdjmp:  jmp $C000               ; patched: the ProDOS entry

; sidcall: block bblk of bslot's Sider read (A = 1) or written (A = 2) at
; bptr: two sectors from sector 2 x bblk, through the ROM's command block
; call. C is set with $27 in A when the ROM returns with C set. With zplazy
; set, the whole zero page is saved at the first call alone and put back by
; zpback, and each call saves and restores the module's part, $50 to $7F.
sidcall: tax
        lda sidops-1,x
        sta sidcmd
        jsr p_motoroff
        lda zplazy
        beq sdfull
        lda zpheld
        bne sdmod
        jsr zpsave
        inc zpheld
sdmod:  jsr mzsave
        jmp sdcmd
sdfull: jsr zpsave
sdcmd:  lda bblk                ; the sector, 21 bits, high byte first
        asl a
        sta sidcmd+3
        lda bblk+1
        rol a
        sta sidcmd+2
        lda bblk+2
        rol a
        and #$1F
        sta sidcmd+1
        lda bptr
        sta sidcmd+6
        lda bptr+1
        sta sidcmd+7
        lda bslot
        ora #$C0
        sta sidjsr+2
        php
        sei
        jsr p_slow              ; the ROM counts loops while it waits
        lda #>sidcmd
        ldy #<sidcmd
sidjsr: jsr $C01A               ; patched: $Cn1A, the command block call
        jsr p_fast
        lda #0
        bcc sidok
        lda #$27
sidok:  ldx zplazy
        bne sdlazy
        jmp fwdone
sdlazy: sta fwres
        php
        pla
        sta fwflags
        jsr mzrest
        plp
        lda fwflags
        lsr a                   ; the call's carry
        lda fwres
        rts

; zpback: with the zero page saved by sidcall, the whole page put back and
; then the module's part as it is now.
zpback: lda zpheld
        beq zbdone
        jsr mzsave
        jsr zprest
        jsr mzrest
        lda #0
        sta zpheld
zbdone: rts

; mzsave and mzrest: the module's zero page, $50 to $7F, into MZBUF and back.
mzsave: ldx #MZLEN-1
mzsl:   lda $50,x
        sta MZBUF,x
        dex
        bpl mzsl
        rts
mzrest: ldx #MZLEN-1
mzrl:   lda MZBUF,x
        sta $50,x
        dex
        bpl mzrl
        rts

; spcall: the SmartPort command A with splist.
spcall: sta spcmd
        jsr p_motoroff
        jsr zpsave
        jsr fwspeed
        php
        sei
spjsr:  jsr $C000               ; patched: the SmartPort dispatch
spcmd:  .byte 0
        .word splist
; fwdone: a call's results saved, the zero page put back, and the interrupt
; flag restored; C is the call's, with its error in A and X and Y.
fwdone: sta fwres
        stx fwx
        sty fwy
        php
        pla
        sta fwflags
        lda fwslow
        beq fwrest
        jsr p_fast
fwrest: jsr zprest
        plp
        lda fwflags
        lsr a                   ; the call's carry
        lda fwres
        ldx fwx
        ldy fwy
        rts

; zpsave and zprest: the zero page into ZPBUF and back, four bytes a round.
zpsave: ldx #0
zsloop: lda $00,x
        sta ZPBUF,x
        lda $01,x
        sta ZPBUF+1,x
        lda $02,x
        sta ZPBUF+2,x
        lda $03,x
        sta ZPBUF+3,x
        inx
        inx
        inx
        inx
        bne zsloop
        rts
zprest: ldx #0
zrloop: lda ZPBUF,x
        sta $00,x
        lda ZPBUF+1,x
        sta $01,x
        lda ZPBUF+2,x
        sta $02,x
        lda ZPBUF+3,x
        sta $03,x
        inx
        inx
        inx
        inx
        bne zrloop
        rts

fwcmd:   .byte 0
fwres:   .byte 0
fwx:     .byte 0
fwy:     .byte 0
fwflags: .byte 0
fwslow:  .byte 0                ; nonzero to call the slot's ROM at 1 MHz
zplazy:  .byte 0                ; nonzero for sidcall to save the zero page once
zpheld:  .byte 0                ; nonzero once it has, until zpback
bpage:   .byte 0                ; the block's first page, as setsrc set it
rlocal:  .byte 0                ; nonzero when Block runs is written at PKTMEM
splist: .byte 3, 0, 0, 0, 0, 0, 0
sidops:  .byte $08, $0A         ; READ and WRITE
sidcmd:  .byte 0, 0, 0, 0, 2, 0 ; the command, its sector and a count of 2
         .word 0                ; and the buffer
SIDROMLEN = 9
sidrom:  .byte $28, $43, $29, $20, $58, $45, $42, $45, $43 ; "(C) XEBEC"
SIDTXTLEN = 24
sidtxt:  .byte $46, $49, $52, $53, $54, $20, $43, $4C, $41, $53, $53, $20 ; "FIRST CLASS "
         .byte $50, $45, $52, $49, $50, $48, $45, $52, $49, $41, $4C, $53 ; "PERIPHERIALS"

modend:
