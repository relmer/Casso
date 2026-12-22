; Casso's CassoLink: the slot finder.
;
; Typed in, or read from tape, ahead of the 6551 shim, and run in its place.
; It writes the 6551's slot into the shim's header at $3A38 and starts the
; shim at $3A00. The slot is the input hook's when IN# set it to a slot's
; firmware, which a bootstrap typed in through the Apple's serial input has,
; or DOS 3.3's copy of the hook when the hook is DOS's input handler;
; otherwise the first slot, from 7 down, whose firmware has the Super Serial
; Card's identification bytes, as after a bootstrap from tape; otherwise the
; slot the shim is assembled with. On a //c, IN#1 and IN#2 select ports 1
; and 2, whose 6551s are where slots 1's and 2's would be.
;
; The shim saves the machine's zero page at $3900 when it starts, over this
; code, which has then run.
;
; Built with SERIALLOAD, it is typed in alone, at $3950, and reads the shim
; from the 6551 as raw bytes rather than as typed lines. It sets the 6551
; to 9,600 baud with one stop bit, as a //c's port 1 starts with two, and
; turns its transmitter on. It sends $A5 when it is ready, then takes a
; page count, that many pages for $3A00 up, and the XOR of every byte. With the right XOR it writes the slot and starts the
; shim; otherwise it jumps to Applesoft's prompt, where the bootstrap was
; typed, and the PC's wait for Ready ends in an error. The warm start doesn't
; reset the input hook that IN# set, and the PC's prompt probe is a BASIC
; line, so the Apple runs the probe there.
; It doesn't touch the zero page, so the shim saves the zero page as the
; user left it. Interrupts are off while it reads, so the
; firmware's interrupt handler doesn't take any of the bytes.
;
; Built with SCCLOAD as well, for a IIgs's modem port, it is the same
; loader on the port's 8530, channel B, in place of a 6551 and with no slot
; to find: the port is port 2. It keeps the speed the port's firmware set,
; which Ctrl+A 14B sets to 9,600 baud. Its writes are absolute, as an
; indexed store reads its address first, which reads a byte received.
;
; Read from tape, it runs only when the tape was read whole. The monitor's
; command reads the tape and runs this on one line, so a read that fails its
; checksum prints ERR and runs this anyway. The PC sets the last byte before
; the shim so the monitor's XOR of the record, which starts at $FF, ends at
; 0; any other value is a damaged read. The monitor then runs the line in its
; input buffer again, the command that read the tape, so the tape is read
; again when the PC sends the audio again, with nothing typed.

SHIM     = $3A00
SHIMSLOT = $3A38                ; the shim's 6551 slot
KSWH     = $39                  ; the input hook's high byte
DOSKSW   = $9E81                ; DOS 3.3's input handler
DOSKSWH  = $AA56                ; DOS 3.3's copy of the input hook's high byte
MLI      = $BF00                ; ProDOS's entry, a JMP when ProDOS is loaded
PDKSWH   = $BE33                ; BASIC.SYSTEM's copy of the input hook's high byte
CHKSUM   = $2E                  ; the monitor's XOR of the bytes it read from tape
REPARSE  = $FF70                ; the monitor's prompt, past reading a line: the line read last is run again
BASIC    = $E003                ; Applesoft's warm start, which doesn't clear the program or reset the hooks

        ifdef SERIALLOAD
ORIGIN   = $3950
        else
ORIGIN   = $39A0
        endif

        .org ORIGIN

        ifdef SCCLOAD
SCCBCMD  = $C038                ; the 8530's channel B, the modem port
SCCBDATA = $C03A
        php
        sei
        lda SCCBCMD             ; register 0 selected
        lda SCCBDATA            ; a byte left in the 8530 is dropped
gtxw:   lda SCCBCMD
        and #$04                ; register 0, bit 2: the transmit buffer empty
        beq gtxw
        lda #$A5                ; ready for the shim
        sta SCCBDATA
        jsr ggetb
        sta gpages
        ldy #0
        sty gsum
gload:  jsr ggetb
gstore: sta SHIM,y
        eor gsum
        sta gsum
        iny
        bne gload
        inc gstore+2
        dec gpages
        bne gload
        jsr ggetb               ; the PC's XOR
        cmp gsum
        bne gbad
        plp
        lda #2                  ; port 2
        sta SHIMSLOT
        jmp SHIM
gbad:   plp
        jmp BASIC               ; back to the prompt
ggetb:  lda SCCBCMD
        lsr a                   ; register 0, bit 0: a byte received
        bcc ggetb
        lda SCCBDATA
        rts
gpages: .byte 0
gsum:   .byte 0
        else

        ifndef SERIALLOAD
        lda CHKSUM              ; 0 when the tape was read whole
        beq whole
        jmp REPARSE
whole:
        endif
        lda KSWH                ; $C1 to $C7: IN# and a slot
        cmp #>DOSKSW            ; DOS 3.3's input handler: its copy of the hook
        bne prodos
        lda DOSKSWH
        bne hook                ; always taken
prodos: ldx MLI                 ; ProDOS loaded: BASIC.SYSTEM's copy of the hook
        cpx #$4C
        bne hook
        lda PDKSWH
hook:   cmp #$C1
        bcc scan
        cmp #$C8
        bcs scan
        and #$07
        bne found               ; always taken

scan:   ldy #7
next:   tya                     ; the slot's firmware page, $Cn
        ora #$C0
        sta id1+2
        sta id4+2
id1:    lda $C005
        cmp #$38
        bne skip
id4:    lda $C00C
        cmp #$31
        bne skip
        tya
        bne found               ; always taken
skip:   dey
        bne next
        lda SHIMSLOT            ; no card found: the shim's own slot

found:  bit $CFFF               ; no card's expansion ROM left selected
        ifdef SERIALLOAD
        sta slotn
        asl a                   ; the 6551's index, slot * 16
        asl a
        asl a
        asl a
        tax
        php
        sei
        lda #$0B                ; the transmitter on, after a Ctrl+Reset cleared it
        sta $C08A,x
        lda #$1E                ; 9,600 baud, 8 data bits, one stop bit
        sta $C08B,x
        lda $C088,x             ; a byte left in the 6551 is dropped
txwait: lda $C089,x
        and #$10
        beq txwait
        lda #$A5                ; ready for the shim
        sta $C088,x
        jsr getb
        sta pages
        ldy #0
        sty sum
load:   jsr getb
store:  sta SHIM,y
        eor sum
        sta sum
        iny
        bne load
        inc store+2
        dec pages
        bne load
        jsr getb                ; the PC's XOR
        cmp sum
        bne bad
        plp
        lda slotn
        sta SHIMSLOT
        jmp SHIM
bad:    plp
        jmp BASIC               ; back to the prompt
getb:   lda $C089,x
        and #$08
        beq getb
        lda $C088,x
        rts
slotn:  .byte 0
pages:  .byte 0
sum:    .byte 0
        else
        sta SHIMSLOT
        jmp SHIM
        endif
        endif
