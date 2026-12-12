; ---------------------------------------------------------------------------
; DriveTest: a module of the link program. Tests of a floppy drive for Casso
; Explorer's drive test page: speed, format and verify, and a quarter-track
; scan.
;
; The commands are CMDDTSPEED, CMDDTSPEEDR, CMDDTVERIFY, CMDDTTRACK,
; CMDDTSCAN, CMDDTSCANR, CMDDTRESULTS and CMDDTPAGE. They are assigned ahead
; of this source by LinkProgram, from CassoLinkCodec::kCommands. The request
; table below has no entries yet, so the program answers every request as it
; does one that no module has.
; ---------------------------------------------------------------------------

        .org $5000
        .byte 'C', 'M', 6, 1    ; drive test, version 1
        .word PROGVER
        .word modend - $5000
        .word 0                 ; the CRC, which the PC fills in
        .byte 0                 ; no requests

modend:
