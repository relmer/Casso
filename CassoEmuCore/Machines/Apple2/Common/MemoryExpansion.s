; Casso's firmware for the memory expansion card in a slot of the ][, ][+ or
; //e. It is written from Apple's Memory Expansion Card technical note, the
; AE RamFactor manual, and Apple's ProDOS and SmartPort definitions.
;
; The card has the address in three registers and one data register:
;
;   $C0n0   address, low byte
;   $C0n1   address, middle byte
;   $C0n2   address, high byte
;   $C0n3   the byte at the address; each access adds 1 to the address
;
; When bit 7 of the low or middle byte goes from 1 to 0, the card adds 1 to the
; next byte up, so an address is always written low, middle, high.
;
; The slot page has the ID bytes, the boot entry at $Cn00, and the ProDOS and
; SmartPort entries. The rest runs from the shared ROM space at $C800.
;
; SLOT and BANKS, the card's memory in 64 KB banks, are assigned ahead of this
; source. Every instruction runs on a 6502.

IO      = $C080 + SLOT * 16
ALO     = IO + 0                ; address, low byte
AMID    = IO + 1
AHI     = IO + 2
DATA    = IO + 3
BASE    = $C000 + SLOT * 256

BLOCKS  = BANKS * 128           ; 512-byte blocks
MAPBLKS = (BANKS + 31) / 32     ; blocks in the volume's bitmap
USED    = 6 + MAPBLKS           ; boot blocks, directory and bitmap
MAPBITS = $FFFF >> USED         ; the bitmap's first 16 bits, 1 for free

; ProDOS's call, at $42 to $47. A SmartPort call uses $42 to $4F and restores
; them before it returns.
CMD     = $42
UNIT    = $43
BUF     = $44
BLK     = $46

LIST    = $42                   ; the SmartPort parameter list
COUNT   = $46                   ; bytes to copy
PCALL   = $48                   ; the SmartPort call number
PUNIT   = $49
XOUT    = $4A                   ; X and Y at the return
YOUT    = $4B
FROM    = $4C                   ; an address on the card, three bytes
SWITCH  = $4F                   ; an auxiliary memory switch's setting
SAVED   = 14                    ; bytes of zero page a SmartPort call uses

; The slot's screen holes. HBANKS and HPOWER have these values after the
; volume is checked.
HBANKS  = $0478 + SLOT          ; BANKS
HPOWER  = $04F8 + SLOT          ; POWERED
POWERED = $A5

MSLOT   = $07F8                 ; the slot whose ROM is at $C800, as $Cn
ROMOFF  = $CFFF                 ; turns off every card's ROM at $C800
SCAN    = $FABA                 ; the boot ROM's scan, at the next slot down
SETKBD  = $FE89
SETVID  = $FE93
BASIC   = $E003                 ; BASIC's warm start

BADCALL  = $01
BADCOUNT = $04
BADUNIT  = $11
BADCODE  = $21
IOERROR  = $27
NODEVICE = $28
BADBLOCK = $2D

; ---------------------------------------------------------------------------
; The slot page.

        .org BASE
        cmp #$20                ; $Cn01 = $20
        cmp #$00                ; $Cn03 = $00
        cmp #$03                ; $Cn05 = $03
        cmp #$00                ; $Cn07 = $00: a SmartPort device

        jsr select
        jmp boot

prodos  clc                     ; the ProDOS entry
        bcc enter
smart   sec                     ; the SmartPort entry, 3 bytes past it
enter   jsr select
        bcs tosmart
        jmp driver
tosmart jmp smcall

; Maps the card's ROM at $C800. C is the same at the return.
select  lda #>BASE
        sta MSLOT
        lda ROMOFF
        rts

        .ds BASE + $FA - *
        .byte $00               ; the maker: neither Apple nor AE
        .byte $01               ; a RAM card
        .word 0                 ; a status call returns the size
        .byte $4F               ; one volume; status, read, write and format
        .byte <prodos

        .ds $C800 - *

; ---------------------------------------------------------------------------
; Boot. A first byte of 1 and a second that isn't 0 is a boot block. It is
; checked on the card, so a card that can't boot doesn't overwrite a program.

boot    jsr prepare
        ldx #0
        txa
        jsr setaddr
        lda DATA
        cmp #1
        bne noboot
        lda DATA
        beq noboot
        lda #1
        sta CMD
        lda #SLOT * 16
        sta UNIT
        lda #0
        sta BUF
        sta BLK
        sta BLK + 1
        lda #$08
        sta BUF + 1
        jsr rdblock
        ldx #SLOT * 16
        jmp $0801

; $00 and $01 point at this slot's page only during the boot ROM's scan.
; Otherwise a PR#n or IN#n ran the card.
noboot  lda $00
        bne tobasic
        lda $01
        cmp #>BASE
        bne tobasic
        jmp SCAN
tobasic jsr SETKBD
        jsr SETVID
        jmp BASIC

; ---------------------------------------------------------------------------
; The ProDOS driver.

driver  lda UNIT
        bmi nodrive2
        jsr prepare
        lda CMD
        beq status
        cmp #2
        bcc read
        beq write
        cmp #3
        beq erase
        lda #BADCALL
        sec
        rts

nodrive2 lda #NODEVICE
        sec
        rts

status  ldx #<BLOCKS
        ldy #>BLOCKS
        clc
        rts

read    jsr rdblock
        bcs ioerr
        rts

write   jsr wrblock
        bcs ioerr
        rts

erase   jsr format
        lda #0
        clc
        rts

ioerr   lda #IOERROR
        rts

; ---------------------------------------------------------------------------
; Copies block BLK to BUF or from it. C is set, and nothing is copied, for a
; block past the end. A is 0 otherwise.

rdblock jsr seek
        bcs rbdone
        ldy #0
rb1     lda DATA
        sta (BUF),y
        iny
        bne rb1
        inc BUF + 1
rb2     lda DATA
        sta (BUF),y
        iny
        bne rb2
        dec BUF + 1
        tya
        clc
rbdone  rts

wrblock jsr seek
        bcs wbdone
        ldy #0
wb1     lda (BUF),y
        sta DATA
        iny
        bne wb1
        inc BUF + 1
wb2     lda (BUF),y
        sta DATA
        iny
        bne wb2
        dec BUF + 1
        tya
        clc
wbdone  rts

; Sets the address to block BLK. BLOCKS is a multiple of 256.
seek    lda BLK + 1
        cmp #>BLOCKS
        bcs skdone
        lda #0
        sta ALO
        lda BLK
        asl a
        sta AMID
        lda BLK + 1
        rol a
        sta AHI
        clc
skdone  rts

; Sets the address to A * 256 + X.
setaddr stx ALO
        sta AMID
        lda #0
        sta AHI
        rts

; ---------------------------------------------------------------------------
; Formats the card the first time it is used after the power comes on. The
; screen holes are the quick check. A program can clear them, so the card is
; formatted only when it has no ProDOS volume either.

prepare lda HBANKS
        cmp #BANKS
        bne check
        lda HPOWER
        cmp #POWERED
        beq ready
check   jsr isvolume
        beq mark
        jsr format
mark    lda #BANKS
        sta HBANKS
        lda #POWERED
        sta HPOWER
ready   rts

; Z is set when block 2 is the directory of a volume of this card's size.
isvolume ldy #CHECKS - 1
iv1     ldx checkat,y
        lda #>VOLDIR
        jsr setaddr
        lda DATA
        cmp checkval,y
        bne ivdone
        dey
        bpl iv1
        ldx #4
        lda #>VOLDIR
        jsr setaddr
        lda DATA
        and #$F0
        cmp #$F0                ; a volume directory's storage type
ivdone  rts

VOLDIR  = $0400                 ; block 2
BITMAP  = $0C00                 ; block 6

checkat .byte $00, $01, $23, $24, $29, $2A
checkval .byte 0, 0, $27, $0D, <BLOCKS, >BLOCKS
CHECKS  = checkval - checkat

; Writes an empty ProDOS volume, /RAMn, on the card.
format  ldx #0
        txa
        jsr setaddr
        ldx #USED * 2           ; pages
        ldy #0
fm1     sta DATA
        iny
        bne fm1
        dex
        bne fm1

        ldy #0
fm2     ldx linkat,y            ; the directory's links
        lda linkpage,y
        jsr setaddr
        lda linkval,y
        sta DATA
        iny
        cpy #LINKS
        bne fm2

        ldx #4
        lda #>VOLDIR
        jsr setaddr
        ldy #0
fm3     lda header,y
        sta DATA
        iny
        cpy #HEADLEN
        bne fm3

        ldx #0
        lda #>BITMAP
        jsr setaddr
        ldx #BANKS              ; 16 bytes of bitmap for each bank
        lda #$FF
fm4     ldy #16
fm5     sta DATA
        dey
        bne fm5
        dex
        bne fm4
        ldx #0
        lda #>BITMAP
        jsr setaddr
        lda #>MAPBITS
        sta DATA
        lda #<MAPBITS
        sta DATA
        rts

; The directory is blocks 2 to 5. Each block has the previous one at 0 and
; the next one at 2.
linkpage .byte $04, $06, $06, $08, $08, $0A
linkat  .byte $02, $00, $02, $00, $02, $00
linkval .byte 3, 2, 4, 3, 5, 4
LINKS   = linkval - linkat

; The volume directory header, from byte 4 of block 2.
header  .byte $F4, "RAM", $30 + SLOT
        .byte 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
        .byte 0, 0, 0, 0, 0, 0, 0, 0    ; reserved
        .byte 0, 0, 0, 0        ; creation date and time
        .byte 0, 0              ; versions
        .byte $C3               ; read, write, rename and delete
        .byte $27, $0D          ; entry length, entries in a block
        .word 0                 ; files
        .word 6                 ; the bitmap's block
        .word BLOCKS
HEADLEN = * - header

; ---------------------------------------------------------------------------
; A SmartPort call. The return address is the last byte of the caller's JSR.
; The call number and the parameter list's address follow it.
;
; The stack, from S + 1: the saved zero page, then Y, X and A for the return,
; then the return address.

RESULT  = $0101 + SAVED
RETURN  = RESULT + 3

smcall  pha
        pha
        pha
        ldx #SAVED - 1
sm1     lda LIST,x
        pha
        dex
        bpl sm1
        tsx
        lda RETURN,x
        sta LIST
        clc
        adc #3
        sta RETURN,x
        lda RETURN + 1,x
        sta LIST + 1
        adc #0
        sta RETURN + 1,x

        ldy #1
        lda (LIST),y
        sta PCALL
        iny
        lda (LIST),y
        pha
        iny
        lda (LIST),y
        sta LIST + 1
        pla
        sta LIST
        lda #0
        sta XOUT
        sta YOUT
        jsr runcall             ; A is the error, 0 for none

        tsx
        sta RESULT + 2,x
        lda XOUT
        sta RESULT + 1,x
        lda YOUT
        sta RESULT,x
        ldx #0
sm2     pla
        sta LIST,x
        inx
        cpx #SAVED
        bne sm2
        pla
        tay
        pla
        tax
        pla
        cmp #1                  ; C is set for an error
        rts

; Checks the call number, the parameter count and the unit, copies the
; buffer's address and the next two bytes of the list to BUF and BLK, and
; runs the call.
runcall ldx PCALL
        cpx #CALLS
        bcs badcall
        lda counts,x
        beq badcall             ; open and close are for character devices
        ldy #0
        cmp (LIST),y
        bne badcount
        iny
        lda (LIST),y
        sta PUNIT
        cmp #2
        bcs badunit
        ora anyunit,x
        beq badunit
        ldy #5
rc1     lda (LIST),y
        sta LIST,y
        dey
        cpy #1
        bne rc1
        jsr prepare
        lda PCALL
        asl a
        tax
        lda calls + 1,x
        pha
        lda calls,x
        pha
        rts                     ; to the call

badcall lda #BADCALL
        rts
badcount lda #BADCOUNT
        rts
badunit lda #BADUNIT
        rts

;             status, read, write, format, control, init, open, close, read
;             bytes, write bytes
counts  .byte 3, 3, 3, 1, 3, 1, 0, 0, 4, 4
anyunit .byte 1, 0, 0, 0, 1, 1, 0, 0, 0, 0      ; 1 when unit 0 is allowed
CALLS   = anyunit - counts
calls   .word pstatus - 1, pread - 1, pwrite - 1, pnothing - 1, pcontrol - 1
        .word pnothing - 1, badcall - 1, badcall - 1, prdbytes - 1, pwrbytes - 1

; Status. BLK is the status code. Unit 0 is the card, which has one device.
pstatus lda PUNIT
        bne psunit
        ldx #cardinfo - replies
        ldy #8
        lda BLK
        beq reply
        bne badcode
psunit  ldx #devinfo - replies
        ldy #4
        lda BLK
        beq reply
        ldy #25
        cmp #3
        bne badcode

; Copies Y bytes from replies + X to the buffer.
reply   sty XOUT
        ldy #0
rp1     lda replies,x
        sta (BUF),y
        inx
        iny
        cpy XOUT
        bne rp1
pnothing lda #0                 ; format and init return no error
        rts

pcontrol lda BLK
        bne badcode
        rts

pread   jsr highblk
        bne badblock
        jsr rdblock
        bcs badblock
        ldy #2                  ; $0200 bytes
        sty YOUT
        rts

pwrite  jsr highblk
        bne badblock
        jsr wrblock
        bcs badblock
        ldy #2
        sty YOUT
        rts

; Returns the block number's third byte.
highblk ldy #6
        lda (LIST),y
        rts

badcode lda #BADCODE
        rts
badblock lda #BADBLOCK
        rts

; Read bytes and write bytes. The count is in COUNT, and the card's address
; is in the last three bytes of the list. Bit 7 of its high byte selects a
; buffer in the //e's auxiliary memory.
prdbytes jsr range
        bcs badblock
        bit FROM + 2
        bpl rdcopy
        lda $C014               ; RAMWRT
        sta SWITCH
        sta $C005
        jsr rdcopy
        bit SWITCH
        bmi rddone
        sta $C004
rddone  rts

rdcopy  jsr remain
        beq cpdone
        ldy #0
rd1     lda DATA
        sta (BUF),y
        iny
        bne rd2
        inc BUF + 1
rd2     jsr countdn
        bne rd1
cpdone  rts                     ; A is 0

pwrbytes jsr range
        bcs badblock
        bit FROM + 2
        bpl wrcopy
        lda $C013               ; RAMRD
        sta SWITCH
        sta $C003
        jsr wrcopy
        bit SWITCH
        bmi wrdone
        sta $C002
wrdone  rts

wrcopy  jsr remain
        beq cpdone
        ldy #0
wr1     lda (BUF),y
        sta DATA
        iny
        bne wr2
        inc BUF + 1
wr2     jsr countdn
        bne wr1
        rts

; Subtracts 1 from COUNT. Z is set, and A is 0, at the end.
countdn lda COUNT
        bne cd1
        dec COUNT + 1
cd1     dec COUNT
remain  lda COUNT
        ora COUNT + 1
        rts

; Sets the address for a byte copy and the count for the return. C is set
; when the last byte is past the end of the card.
range   lda COUNT
        sta XOUT
        lda COUNT + 1
        sta YOUT
        ldy #6
        lda (LIST),y
        sta FROM
        iny
        lda (LIST),y
        sta FROM + 1
        iny
        lda (LIST),y
        sta FROM + 2
        clc
        lda FROM
        adc COUNT
        tax
        lda FROM + 1
        adc COUNT + 1
        tay
        lda FROM + 2
        and #$7F
        adc #0
        cmp #BANKS
        bcc inrange
        bne toofar
        txa
        bne toofar
        tya
        bne toofar
inrange lda FROM
        sta ALO
        lda FROM + 1
        sta AMID
        lda FROM + 2
        and #$7F
        sta AHI
        clc
        rts
toofar  lda #0
        sta XOUT
        sta YOUT
        sec
        rts

; The replies to a status call.
replies
cardinfo .byte 1, 0, 0, 0, 0, 0, 0, 0
devinfo .byte $F8, <BLOCKS, >BLOCKS, 0  ; a block device: reads, writes, formats, on line
        .byte 7, "RAMCARD         "
        .byte 0, 0, 0, 0        ; type, subtype and version

        .ds $CF00 - *
