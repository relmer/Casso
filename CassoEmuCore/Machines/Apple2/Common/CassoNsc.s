; Casso's no-slot clock driver for ProDOS 8, CASSONSC.SYSTEM.
;
; ProDOS loads it at $2000 as the first system file on the boot volume. It
; copies itself to $1000 and continues there, so the next system file can be
; loaded at $2000. On a //e or //c with a no-slot clock under the internal ROM,
; and no clock driver installed, it copies the resident routine into the
; language card at the address in DATETIME+1, writes a JMP at DATETIME, and
; sets MACHID bit 0. It then runs the next system file after its own entry in
; the boot volume directory, or quits through the MLI with none.
;
; It doesn't write to the screen, read the keyboard, or click the speaker, so
; a boot without a clock looks like a boot without this file.
;
; The clock is a DS1216 SmartWatch under the //e or //c internal ROM. A read
; with address bit 2 clear sends address bit 0 to the chip; a read with
; address bit 2 set returns the chip's next bit in data bit 0. The chip
; ignores both until it receives a 64-bit pattern, then returns 64 bits:
; hundredths, seconds, minutes, hours, day of week, day of month, month, and
; year, each a BCD byte, bit 0 first.

MLI      = $BF00                ; ProDOS's entry
DATETIME = $BF06                ; the clock hook: RTS, or JMP to the routine
DEVNUM   = $BF30                ; the unit last accessed, the boot unit here
DATELO   = $BF90                ; month (low 3 bits) and day
DATEHI   = $BF91                ; year and month (high bit)
TIMELO   = $BF92                ; minute
TIMEHI   = $BF93                ; hour
MACHID   = $BF98                ; machine type; bit 0 set when a clock is installed

RDCXROM  = $C015                ; bit 7 set while internal ROM is at $C100-$CFFF
SLOTCXRM = $C006                ; written, maps slot ROM at $C100-$CFFF
INTCXROM = $C007                ; written, maps internal ROM at $C100-$CFFF
CLKSEND0 = $C300                ; read, sends a 0 bit to the clock
CLKSEND1 = $C301                ; read, sends a 1 bit to the clock
CLKREAD  = $C304                ; read, returns the next clock bit in bit 0
LCBANK1  = $C08B                ; read twice, language card bank 1 read and write
ROMIN    = $C082                ; read, ROM read, language card write protected

CLKBUF   = $0200                ; the clock's 8 bytes, which ProDOS lets a driver use
SRC      = $3C                  ; copy source pointer
DST      = $3E                  ; copy destination pointer
NAMEPTR  = $3C                  ; directory entry pointer while scanning

LOADADDR = $2000                ; where ProDOS loads a system file
RUNADDR  = $1000                ; where this program runs
RUNPAGES = 4                    ; pages copied from LOADADDR to RUNADDR
DIRBUF   = $0800                ; one directory block
IOBUF    = $0C00                ; the MLI's 1,024-byte file buffer
PATHBUF  = $0A00                ; a counted pathname
MAXSYS   = $9F00                ; the most bytes a system file can have

OPGETPFX = $C7                  ; MLI GET_PREFIX
OPONLINE = $C5                  ; MLI ON_LINE
OPOPEN   = $C8                  ; MLI OPEN
OPREAD   = $CA                  ; MLI READ
OPCLOSE  = $CC                  ; MLI CLOSE
OPQUIT   = $65                  ; MLI QUIT

ENTLEN   = $23                  ; directory header: entry length
ENTPER   = $24                  ; directory header: entries per block
FTYPE    = $10                  ; directory entry: file type
SYSTYPE  = $FF                  ; ProDOS file type SYS

        .org RUNADDR

; Runs at LOADADDR until the JMP: everything ahead of it uses no label.
        lda #<LOADADDR
        sta SRC
        sta DST
        lda #>LOADADDR
        sta SRC+1
        lda #>RUNADDR
        sta DST+1
        ldx #RUNPAGES
        ldy #0
copy:   lda (SRC),y
        sta (DST),y
        iny
        bne copy
        inc SRC+1
        inc DST+1
        dex
        bne copy
        jmp main

; ---------------------------------------------------------------------------
; Install the clock if there is one and no clock driver yet.

main:   lda MACHID
        lsr a                   ; bit 0: a clock driver is installed
        bcc noclkdrv
        jmp chain
noclkdrv:
        lda MACHID
        and #$C0
        cmp #$80                ; //e or //c
        beq ise
        jmp chain
ise:
        lda MACHID
        and #$08                ; //c: no INTCXROM switch, and $C015 resets the mouse
        beq probe
        ldx #2
c2fix:  lda c2code,x
        sta rdcx,x
        lda #$EA                ; NOP
        sta intcx,x
        dex
        bpl c2fix

probe:  ldx #3
save:   lda DATELO,x
        sta saved,x
        dex
        bpl save
        jsr resident
        jsr valid
        bcs noclock
        jsr resident
        jsr valid
        bcs noclock
        jsr install
        jmp chain

noclock: ldx #3
restore: lda saved,x
        sta DATELO,x
        dex
        bpl restore
        jmp chain

; Carry clear when the clock's minute, hour, day, and month are in range.
valid:  lda CLKBUF+6            ; month
        beq bad
        cmp #13
        bcs bad
        lda CLKBUF+5            ; day
        beq bad
        cmp #32
        bcs bad
        lda CLKBUF+3            ; hour
        cmp #24
        bcs bad
        lda CLKBUF+2            ; minute
        cmp #60
        bcs bad
        clc
        rts
bad:    sec
        rts

; Copy the resident routine to the address at DATETIME+1, point its pattern
; operand at the copied table, and hook DATETIME.
install: lda LCBANK1
        lda LCBANK1
        lda DATETIME+1
        sta DST
        lda DATETIME+2
        sta DST+1
        ldy #0
icopy:  lda resident,y
        sta (DST),y
        iny
        cpy #resend-resident
        bne icopy
        ldy #patref+1-resident
        lda DST                 ; the copied table, less $F8 for the X offset
        clc
        adc #pattern-resident
        tax
        lda DST+1
        adc #0
        pha
        txa
        sec
        sbc #$F8
        sta (DST),y
        iny
        pla
        sbc #0
        sta (DST),y
        lda #$4C                ; JMP
        sta DATETIME
        lda MACHID
        ora #1
        sta MACHID
        lda ROMIN
        rts

c2code: lda #$80                ; //c: internal ROM, so no switch to restore
        nop

saved:  .byte 0, 0, 0, 0

; ---------------------------------------------------------------------------
; The resident routine: at most 125 bytes, and the only absolute reference
; to itself is the pattern operand at patref, which install relocates.

resident: php
        sei                     ; decimal mode below; no interrupt handler runs with D set
rdcx:   lda RDCXROM
        pha
intcx:  sta INTCXROM
        lda CLKREAD             ; restart the chip's pattern matching

        ldx #$F8                ; 8 pattern bytes, X counting up to 0
sendb:
patref: lda pattern-$F8,x
        ldy #8
sendbit: lsr a
        bcs send1
        bit CLKSEND0
        bcc sent
send1:  bit CLKSEND1
sent:   dey
        bne sendbit
        inx
        bne sendb

        ldx #$F8                ; 8 clock bytes into CLKBUF, X counting up to 0
readb:  ldy #8
readbit: lda CLKREAD
        lsr a
        ror CLKBUF-$F8,x
        dey
        bne readbit
        inx
        bne readb

        pla
        bmi wasint
        sta SLOTCXRM
wasint:
        ldx #5                  ; BCD to binary for CLKBUF+2 through CLKBUF+7
        sed
bcdb:   ldy #0
        lda CLKBUF+2,x
        sec
bcdcnt: beq bcddone             ; Z from the LDA or the SBC
        iny
        sbc #1
        bcs bcdcnt              ; always: no borrow while A is above 0
bcddone: tya
        sta CLKBUF+2,x
        dex
        bpl bcdb
        cld
        plp

        lda CLKBUF+6            ; month: low 3 bits to DATELO, bit 3 to DATEHI
        asl a
        asl a
        asl a
        asl a
        asl a                     ; carry is month bit 3
        ora CLKBUF+5            ; day
        sta DATELO
        lda CLKBUF+7            ; year
        rol a
        sta DATEHI
        ldx #1                  ; minute and hour to TIMELO and TIMEHI
time:   lda CLKBUF+2,x
        sta TIMELO,x
        dex
        bpl time
        rts

pattern: .byte $C5, $3A, $A3, $5C, $C5, $3A, $A3, $5C
resend:

; ---------------------------------------------------------------------------
; Run the next system file after this one in the boot volume directory.

toquit: jmp quit

chain:  jsr MLI
        .byte OPGETPFX
        .word pfxparm
        lda PATHBUF
        bne havepfx
        lda DEVNUM
        sta onunit
        jsr MLI
        .byte OPONLINE
        .word onparm
        bcs toquit
        lda PATHBUF+1
        and #$0F
        tax
        inx                     ; the name plus the leading slash
        stx PATHBUF
        lda #$2F                ; /
        sta PATHBUF+1
        inx
        lda #$2F                ; /
        sta PATHBUF,x
        stx PATHBUF
havepfx: lda PATHBUF
        sta dirlen
        dec PATHBUF             ; open the directory without its trailing slash

        jsr MLI
        .byte OPOPEN
        .word openparm
        bcs toquit
        lda openref
        sta readref
        sta closeref
        lda #0
        sta found
        lda #1
        sta first

nextblk: lda #<DIRBUF
        sta readbuf
        lda #>DIRBUF
        sta readbuf+1
        lda #<512
        sta readlen
        lda #>512
        sta readlen+1
        jsr MLI
        .byte OPREAD
        .word readparm
        bcs nofile
        lda #<(DIRBUF+4)
        sta NAMEPTR
        lda #>(DIRBUF+4)
        sta NAMEPTR+1
        lda first
        beq notfirst
        lda #0
        sta first
        lda DIRBUF+4+ENTPER     ; the key block's header has the entry size and count
        sta entper
        lda DIRBUF+4+ENTLEN
        sta entlen
notfirst: lda entper
        sta entleft

nextent: ldy #0
        lda (NAMEPTR),y
        and #$F0
        beq skipent             ; inactive
        cmp #$E0
        bcs skipent             ; a directory header
        lda found
        bne isnext
        jsr isself
        bcs skipent
        lda #1
        sta found
        jmp skipent
isnext: jsr issys
        bcc run
skipent: lda NAMEPTR
        clc
        adc entlen
        sta NAMEPTR
        bcc entok
        inc NAMEPTR+1
entok:  dec entleft
        bne nextent
        jmp nextblk

nofile: jsr closedir
quit:   jsr MLI
        .byte OPQUIT
        .word quitparm
        brk

; Carry clear when the entry at NAMEPTR is this file.
isself: ldy #0
        lda (NAMEPTR),y
        and #$0F
        cmp #selfname_end-selfname
        bne notself
        tay                     ; Y indexes the name's last character
        tax
        dex                     ; X indexes selfname's last character
selfcmp: lda (NAMEPTR),y
        cmp selfname,x
        bne notself
        dey
        dex
        bpl selfcmp
        clc
        rts
notself: sec
        rts

; Carry clear when the entry at NAMEPTR is a system file, type SYS with a
; name ending .SYSTEM.
issys:  ldy #FTYPE
        lda (NAMEPTR),y
        cmp #SYSTYPE
        bne notsys
        ldy #0
        lda (NAMEPTR),y
        and #$0F
        cmp #sysext_end-sysext+1
        bcc notsys
        tay                     ; Y indexes the name's last character
        ldx #sysext_end-sysext-1
syscmp: lda (NAMEPTR),y
        cmp sysext,x
        bne notsys
        dey
        dex
        bpl syscmp
        clc
        rts
notsys: sec
        rts

; Append the entry's name to the directory path, then load and run it.
run:    ldy #0
        lda (NAMEPTR),y
        and #$0F
        sta namelen
        ldx dirlen
        iny
runname: lda (NAMEPTR),y
        inx
        sta PATHBUF,x
        iny
        dec namelen
        bne runname
        stx PATHBUF
        jsr closedir
        jsr MLI
        .byte OPOPEN
        .word openparm
        bcs runquit
        lda openref
        sta readref
        sta closeref
        lda #<LOADADDR
        sta readbuf
        lda #>LOADADDR
        sta readbuf+1
        lda #<MAXSYS
        sta readlen
        lda #>MAXSYS
        sta readlen+1
        jsr MLI
        .byte OPREAD
        .word readparm
        bcs runquit
        jsr closedir
        jmp LOADADDR
runquit: jmp quit

closedir: jsr MLI
        .byte OPCLOSE
        .word closeparm
        rts

pfxparm: .byte 1
        .word PATHBUF
onparm: .byte 2
onunit: .byte 0
        .word PATHBUF+1
openparm: .byte 3
        .word PATHBUF
        .word IOBUF
openref: .byte 0
readparm: .byte 4
readref: .byte 0
readbuf: .word 0
readlen: .word 0
        .word 0
closeparm: .byte 1
closeref: .byte 0
quitparm: .byte 4, 0, 0, 0, 0, 0, 0

dirlen: .byte 0
found:  .byte 0
entlen: .byte 0
entleft: .byte 0
entper: .byte 0
first:  .byte 0
namelen: .byte 0

selfname: .text "CASSONSC.SYSTEM"
selfname_end:
sysext: .text ".SYSTEM"
sysext_end:
