; ---------------------------------------------------------------------------
; DiskScan: a module of the link program. The read-only scan of a disk for
; Casso Explorer's drive test window: each sector read, with retries, and
; sent to the PC. Nothing is written to the disk.
;
; The commands are CMDDSREAD, CMDDSTRACK, CMDDTRESULTS and CMDDTPAGE. They
; are assigned ahead of this source by LinkProgram, from
; CassoLinkCodec::kCommands. CMDDSREAD is not run yet: it ends with status 6
; (dtnotsup).
;
; The results area, its header, Send results and the controller check are
; in DiagCommon.s.
; ---------------------------------------------------------------------------

; The results area: 8 bytes, then the test's data. Eight pages, as
; DriveTest.s's, so Send results is the same for every diagnostics module.
DTRESPAGES = 8
DTRESLEN   = DTRESPAGES * 256

; The sector scan (dsread).
DSREADID   = 7                  ; its test id

        .org $5000
        .byte 'C', 'M', 8, 1    ; disk scan, version 1
        .word PROGVER
        .word modend - $5000
        .word 0                 ; the CRC, which the PC fills in
        .byte 2
        .byte CMDDTRESULTS
        .word dtres
        .byte CMDDSREAD
        .word dsread

        .include "DiagCommon.s"

; ---------------------------------------------------------------------------
; The sector scan
; ---------------------------------------------------------------------------

; Sector scan (CMDDSREAD): drive, first track, last track and retries. Not
; run yet: the test ends with status 6.
dsread: lda #DSREADID
        jmp dtnotsup

; ckgo: the module has no writing command, and doesn't list the disk check,
; so a go-ahead ends with status 2.
ckgo:   lda #DTCANCELED
        jmp dtend

; The results area, at a page's start, so each page packet is one page.
         .align 256
dtarea:  .ds DTRESLEN

modend:

; The buffers of DiagCommon.s's track reads, after the module's bytes and
; not part of them, below the module area's end at $9000.
DTSTRM = (modend + $FF) & $FF00
DTRTAB = DTSTRM + 27 * 256
DTTGT  = DTRTAB + 256
DTEND  = DTTGT + 342
