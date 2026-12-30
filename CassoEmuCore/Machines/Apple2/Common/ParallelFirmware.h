#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ParallelFirmware
//
//  Original slot firmware for the parallel printer card, generated from
//  Machines/Apple2/Common/ParallelFirmware.a65. This header embeds BOTH the assembled
//  bytes and the exact source text; FirmwareParityTests re-assembles the
//  source with the in-repo assembler and asserts equality with the byte
//  array, so the two can never silently drift (FR-003 provenance).
//
//  The card installs s_kParallelFirmwareBytes at $Cn00 for its configured
//  slot and pads the rest of the page. s_kParallelFirmwareOrigin is the fixed
//  assembly origin (default slot 1); the routine itself is slot-independent.
//
//  To regenerate after editing the .a65: assemble it with CassoCli, extract
//  the bytes at the $C100 page, and update both arrays below.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr Word   s_kParallelFirmwareOrigin = 0xC100;

static constexpr Byte   s_kParallelFirmwareBytes[] =
{
    0x18, 0x90, 0x0A, 0x00, 0x00, 0x48, 0x00, 0x48, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x48, 0x98, 0x48, 0x8A, 0x48, 0x08, 0x78, 0xAD, 0xF8, 0x07, 0x48,
    0xA9, 0x60, 0x8D, 0xF8, 0x07, 0x20, 0xF8, 0x07, 0xBA, 0xBD, 0x00, 0x01,
    0xA8, 0x68, 0x8D, 0xF8, 0x07, 0x28, 0x68, 0xAA, 0x98, 0x29, 0x0F, 0xA8,
    0x68, 0x99, 0xF8, 0x06, 0x98, 0x0A, 0x0A, 0x0A, 0x0A, 0xA8, 0xB9, 0x81,
    0xC0, 0x10, 0xFB, 0x68, 0x48, 0x99, 0x80, 0xC0, 0xC9, 0x8D, 0xF0, 0x10,
    0xC9, 0x0D, 0xF0, 0x0C, 0x98, 0x4A, 0x4A, 0x4A, 0x4A, 0xA8, 0xB9, 0xF8,
    0x06, 0xA8, 0x68, 0x60, 0xB9, 0x81, 0xC0, 0x10, 0xFB, 0xA9, 0x0A, 0x99,
    0x80, 0xC0, 0xD0, 0xE8,
};

static constexpr const char *   s_kParallelFirmwareSource = R"ASM(; ============================================================================
;  ParallelFirmware.a65 -- original slot firmware for the Casso parallel
;  printer interface card. Assembled by the in-repo CassoCore assembler; the
;  byte output is embedded in ParallelFirmware.h and checked for parity by
;  FirmwareParityTests (source <-> bytes can never drift).
;
;  A DUMB, output-only parallel card, exactly like the classic Apple Parallel
;  Interface Card and the Grappler in transparent mode. It deliberately does
;  NOT advertise the Pascal 1.1 "intelligent firmware" signature ($Cn05=$38 /
;  $Cn07=$18 / $Cn0B=$01): a printer is output-only, and claiming that protocol
;  makes the Apple IIe hook the card for INPUT too on PR#n -- its input path
;  then reads this stub's (unsupported) read entry, gets garbage, and BASIC
;  echoes it forever (a flood of stray characters into the printer). With no
;  signature, PR#n simply points CSW at $Cn00 and every COUT character flows
;  through OUTPUT, which is all a printer needs.
;
;  Layout of the slot ROM page ($Cn00-$CnFF; shown for the default slot 1 =
;  $C100). The card installs these bytes at $Cn00 for its configured slot and
;  pads the remainder of the page.
;
;    $Cn00      branch to OUTPUT  -- CSW per-character entry (PR#n output)
;    $Cn03-$Cn0C  the ID bytes of Apple's parallel card in $Cn05 and $Cn07
;    OUTPUT     per-character output routine
;
;  The same bytes run in any slot. Every jump within the page is a relative
;  branch, and OUTPUT finds its slot from a return address on the stack. The
;  assembly origin is fixed only for the parity test.
;
;  Print Shop and other direct-hardware drivers ignore this firmware entirely:
;  they drive the card's I/O locations ($C08n data / $C08n+1 status) themselves
;  and probe the status byte, not the ROM -- so the dumb-card firmware serves
;  BASIC / DOS listing (CSW output) while direct drivers are unaffected.
; ============================================================================

ROMBASE = $C100          ; default slot-1 ROM page (assembly origin only)
IODATA  = $C080          ; data latch base; runtime index = slot*16
IOSTAT  = $C081          ; status base;     runtime index = slot*16
YSAVE   = $06F8          ; per-slot screen-hole scratch (base + slot#): caller Y
SHARED  = $07F8          ; screen hole shared by every slot's firmware
STACK   = $0100
RTSOP   = $60            ; the RTS opcode

        .org ROMBASE

        clc                      ; $Cn00: CSW per-character entry point
        bcc OUTPUT               ; always taken

        ; $Cn05 and $Cn07 are $48, the ID bytes of Apple's parallel card. CP/M
        ; on a SoftCard sends LST: output only to a card that it can identify.
        ; $Cn05 / $Cn07 / $Cn0B are not $38 / $18 / $01, the ID bytes of a
        ; Pascal 1.1 firmware card, so PR#n on a IIe only sets CSW to $Cn00
        ; (output only).
        .byte $00, $00, $48, $00, $48, $00, $00, $00, $00, $00

; ----------------------------------------------------------------------------
;  OUTPUT -- per-character output (char in A). The COUT-handler contract:
;  return the character in A and preserve X and Y -- AppleSoft and DOS keep
;  live state in X across COUT calls, so a handler that clobbers it corrupts
;  the caller (the "PR#1 floods the printer" bug). X is on the stack only
;  during the slot lookup: all I/O indexing runs through Y, and the caller's Y
;  parks in our slot's screen-hole scratch byte (the sanctioned per-slot
;  firmware workspace, exactly how the real cards did it).
;
;  The slot lookup calls an RTS in RAM. The return address is then just below
;  the stack pointer, and its high byte is $Cn. The RTS is in the shared screen
;  hole, because a program's input can be in the buffer at $0200 while it
;  prints. The 80-column firmware also uses that byte, so its value is restored.
;  Interrupts are off meanwhile, since a handler could overwrite the RTS or the
;  return address.
;
;  Honors the ready bit, so if the card ever de-asserts ready (high-water
;  backpressure) the guest waits here instead of losing a byte.
;
;  Like Apple's parallel interface card, the firmware sends a line feed after
;  every carriage return: BASIC / DOS output (PR#n, LIST, CATALOG) emits bare
;  CRs ($8D or $0D) and relies on the interface to advance the paper. Software
;  that must control line feeds itself (Print Shop et al.) drives the card's
;  I/O locations directly and never passes through this routine -- exactly as
;  on the real card.
; ----------------------------------------------------------------------------
OUTPUT:
        pha                      ; park the character
        tya
        pha                      ; park caller Y (moved to the screen hole below)

        txa
        pha                      ; park caller X

        php
        sei
        lda SHARED
        pha                      ; park the shared screen hole's value
        lda #RTSOP
        sta SHARED
        jsr SHARED               ; push and pull a return address (high byte = $Cn)
        tsx
        lda STACK,x              ; A = $Cn
        tay
        pla
        sta SHARED               ; the shared screen hole's value restored
        plp                      ; interrupts as the caller had them

        pla
        tax                      ; caller X restored
        tya
        and #$0F                 ; A = slot number
        tay                      ; Y = slot # (screen-hole index)
        pla                      ; A = caller Y
        sta YSAVE,y              ; caller Y -> our slot's scratch byte
        tya
        asl a
        asl a
        asl a
        asl a                    ; A = slot * 16
        tay                      ; Y = slot*16 I/O index (X stays untouched)

WAIT:
        lda IOSTAT,y             ; status: bit 7 set = ready
        bpl WAIT                 ; wait while busy (normally falls straight through)

        pla                      ; A = the character (stack is ours again)
        pha                      ; keep it parked for the final restore
        sta IODATA,y             ; latch the character to the card
        cmp #$8D                 ; carriage return (COUT sends high-bit ASCII)?
        beq CRLF
        cmp #$0D                 ; or a plain CR
        beq CRLF

DONE:
        tya                      ; A = slot*16
        lsr a
        lsr a
        lsr a
        lsr a                    ; A = slot #
        tay                      ; Y = slot # (screen-hole index)
        lda YSAVE,y              ; A = caller Y
        tay                      ; caller Y restored
        pla                      ; A = the character (COUT contract)
        rts

CRLF:
LFWAIT:
        lda IOSTAT,y             ; honor ready for the injected byte too
        bpl LFWAIT
        lda #$0A
        sta IODATA,y             ; line feed after CR (like Apple's card)
        bne DONE                 ; always taken: A is $0A
)ASM";
