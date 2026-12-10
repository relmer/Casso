; ============================================================================
;  casso-rocks.a65 ? bootable Apple //e demo disk with DHGR cassowary mascot
;
;  Loaded by the //e Disk2.rom slot 6 boot firmware: the boot ROM reads
;  track 0 sector 0 (256 bytes from file offset 0) into RAM at $0800-$08FF
;  and JMPs to $0801. Stage 1 (this file) takes over from there:
;
;    1. Steps the head to track 1 + 2 and reads them into main $6000-$7FFF
;       (the MONOCHROME DHGR aux half, staged in main RAM because RAMWRT-on
;       conflicts with the RWTS scratch buffer in pages $02-$03; stage 2
;       will copy to aux later via the copy_block routine).
;    2. Steps to track 3 and reads all 16 sectors with DBASE=$10 into
;       $1000-$1FFF. Track 3 holds the stage 2 code at sectors 0-1
;       (lands at $1000-$11FF) plus the LoRes test pattern at sectors
;       2-5 (lands at $1200-$15FF).
;    3. JMPs to stage 2 at $1000.
;
;  Stage 2 (assembled and shipped as a separate sector ? see
;  casso-rocks-stage2.a65 alongside this file) then:
;
;    4. Puts the monitor question on the text screen, because nothing
;       can detect the monitor -- no Apple II can, every video connector
;       it has is output only. TEXT reads equally well on either kind,
;       so the question is safe to show before the answer is known.
;    5. Loads tracks 4+5 -> main $8000-$9FFF (the monochrome DHGR main
;       half) and copies both halves into the aux+main framebuffer at
;       $2000-$3FFF. Copies only: the display stays on the question.
;       This has to happen before step 6 lands the color halves on the
;       same staging.
;    6. Loads the rest behind the question, in the order the modes will
;       ask for it: tracks 6+7 -> $4000, which IS HGR page 2, so the
;       monochrome HGR cassowary needs no stash and no copy; tracks 8+9
;       and 10+11 -> $6000 and $8000, the staging step 5 has just
;       emptied, which is where the COLOR DHGR halves go; tracks 12+13
;       -> $A000 (the color HGR cassowary, loaded directly to its stash
;       location).
;    7. Waits for C or M and starts the cycle on that pair, then polls
;       the keyboard for cycle / exit keystrokes.
;
;  ALL THIRTEEN TRACKS LOAD BEHIND THE QUESTION, which is why asking
;  costs nothing: the ~2.2 seconds of disk work happen while the user is
;  reading it, and a key pressed during the loads is still latched when
;  the loader gets around to looking. Disk order matches cycle order, so
;  whatever the user reaches next is whatever finished loading last.
;
;  Stage 2 calls back into stage 1's still-resident subroutines
;  (load_a and load_b, which run read_track and read_sector). The
;  fixed addresses of those entry points are hard-coded in stage 2
;  via the labels exported below, so the two assemblies must move
;  together if either is edited.
;
;  Self-contained while it is RUNNING: loading, decoding and displaying
;  use no firmware entry points at all. The only piece of disk2.rom we
;  re-use is the inverse 6-and-2 nibble decode table the boot PROM
;  builds at $02D6 (= $0356 - $80) during cold boot.
;
;  Handing control BACK is the exception. Quitting calls INIT, SETKBD
;  and SETVID and then Applesoft's cold start, because going through
;  the reset vector lets the //e RESET.MGR re-run the video firmware
;  init and turn 80COL back on, which drops the user into Applesoft in
;  80 columns. See do_exit in casso-rocks-stage2.a65.
;
;  Tested by BootDiskTests::CassoRocks_DemoDisk_DisplaysHgrCassowary.
; ============================================================================

        ORG $0801

; -- I/O & soft switches ----------------------------------------------------
DATA     EQU $C08C            ; Q6L (slot 6 indexed via X=$60)
NIBL     EQU $02D6            ; disk2.rom decode table[raw_nibble]
FLAGS    EQU $0240            ; 16 bytes: nonzero once that sector is read

; -- Zero page scratch ------------------------------------------------------
DLO      EQU $26              ; ($26),Y dest pointer lo (always 0)
DHI      EQU $27              ; ($26),Y dest pointer hi (page)
SECW     EQU $3C              ; saved Y across read loops
DBASE    EQU $3D              ; per-track DHI base ($20, $30, $40, $50, $09)
SECN     EQU $40              ; sector number of the last sector read
TMP      EQU $41              ; prologue compare + sector decode scratch


START
    ; The disk2.rom boot PROM hands us X = $60 (slot 6 << 4) via its
    ; final LDX $2B before JMP $0801, and we never touch $2B, so X
    ; stays valid for the indexed soft-switch reads below.
    LDA #0
    STA DLO

    ; Step to track 1 + 2, read DHGR aux pattern into main $6000-$7FFF.
    ; This is the FIRST half of the DHGR cassowary; loading it first
    ; lets stage 2 enter DHGR mode after only 2 more tracks (track 3
    ; for stage 2 itself + tracks 4+5 for the DHGR main half) instead
    ; of all 9 ? cuts first-frame latency roughly in half.
    LDA #$60
    JSR LOAD_A
    LDA #$70
    JSR LOAD_B

    ; Step to track 3, read it into $1000-$1FFF. Every sector of track
    ; 3 contains identical stage 2 code, so the page at $1000 is
    ; guaranteed to be the stage 2 entry point regardless of which
    ; physical sector the head landed on first. DBASE must have its
    ; low nibble = 0 because read_sector merges DHI = DBASE | sector
    ; via OR (cheaper than ADD); $10 satisfies this and falls in
    ; otherwise-unused main RAM.
    LDA #$10
    JSR LOAD_A

    ; Hand control to stage 2 at $1000.
    JMP $1000


; ----------------------------------------------------------------------------
; load_a / load_b -- step the head one track and read all 16 sectors of the
;                    new track into RAM at the page given by A on entry.
;                    load_a advances 0->1 / 2->3 (even-to-odd track),
;                    load_b advances 1->2 / 3->4 (odd-to-even). Both fall
;                    through into read_track via tail-call (jmp).
; ----------------------------------------------------------------------------
LOAD_A
    STA DBASE
    LDA $C083,X            ; phase 1 ON
    LDA $C080,X            ; phase 0 OFF
    LDA $C085,X            ; phase 2 ON
    LDA $C082,X            ; phase 1 OFF
    JMP READ_TRACK

LOAD_B
    STA DBASE
    LDA $C087,X            ; phase 3 ON
    LDA $C084,X            ; phase 2 OFF
    LDA $C081,X            ; phase 0 ON
    LDA $C086,X            ; phase 3 OFF
    JMP READ_TRACK


; ----------------------------------------------------------------------------
; read_track -- read sectors in whatever order they arrive on the current
;               track until all 16 have been read with a good data checksum.
;               Each sector's address mark identifies the physical sector
;               number, which becomes the destination page offset
;               (DHI = DBASE + sector). Caller sets DBASE, and the disk
;               builder places payload page N under address mark N.
;               FLAGS+N is zero until sector N has arrived. Decoding a
;               sector runs past the start of the next one, so a revolution
;               reads about every other sector. read_sector passes over the
;               sectors already in, so the next revolution reads the rest.
; ----------------------------------------------------------------------------
READ_TRACK
    LDY #15
    LDA #0
RT_CLR
    STA FLAGS,Y
    DEY
    BPL RT_CLR
RT_LP
    JSR READ_SECTOR
    LDY #15
RT_CHK
    LDA FLAGS,Y
    BEQ RT_LP
    DEY
    BPL RT_CHK
    RTS


; ----------------------------------------------------------------------------
; wait_prologue -- spin until the disk presents $D5 $AA and then a third
;                  nibble, and compare that nibble against A. Returns Z=1
;                  on a match. Any third nibble returns, so a data search
;                  that finds an address prologue instead goes back to the
;                  address search rather than reading past it.
;
;  NIBBLE TIMING. A nibble arrives every 32 cycles and is in the latch
;  for at least 8, so a 7-cycle poll catches it at most 7 cycles late. A
;  read that has to catch the next nibble must therefore come no more than
;  32 cycles after the previous read. Since the drive and the CPU drift
;  against each other, every alignment occurs, so every path counts. The
;  three prologue nibbles are polled inline (10 cycles from one read to
;  the next, 16 when $AA fails and the nibble is retried as $D5), and the
;  longest paths in the loader are 28 cycles: the primary data loop, and
;  the step from the sector number to the address checksum.
; ----------------------------------------------------------------------------
WAIT_PROLOGUE
    STA TMP
WP_LP
    LDA DATA,X
    BPL WP_LP
WP_D5
    CMP #$D5
    BNE WP_LP
WP_AA
    LDA DATA,X
    BPL WP_AA
    CMP #$AA
    BNE WP_D5
WP_3
    LDA DATA,X
    BPL WP_3
    CMP TMP
    RTS


; ----------------------------------------------------------------------------
; read_sector -- spin until the next D5 AA 96 address prologue, parse the
;                physical sector number out of the 4-and-4 address field,
;                set DHI = DBASE + sector, then match the D5 AA AD data
;                prologue that follows and decode the data field into
;                256 bytes at ($26),Y for Y=0..255. Starts over on a sector
;                already read, a bad data prologue, or a bad data checksum,
;                and sets FLAGS+sector on success.
; ----------------------------------------------------------------------------
READ_SECTOR
    LDA #$96
    JSR WAIT_PROLOGUE      ; 19 cycles from the $96 read to the first sk1 read
    BNE READ_SECTOR

    ; address field: skip 4 nibbles (volume H, volume L, track H, track L)
    LDY #4
SK1
    LDA DATA,X
    BPL SK1
    DEY
    BNE SK1

    ; read sector H/L (4-and-4 encoded), decode = ((H<<1)|1) & L
RSH
    LDA DATA,X
    BPL RSH
    SEC
    ROL A
    STA TMP
RSL
    LDA DATA,X
    BPL RSL
    AND TMP
    STA SECN
    TAY

    ; A = sector number 0..15. DBASE has a zero low nibble, so OR-merging
    ; is equivalent to ADD here and one byte cheaper.
    ORA DBASE
    STA DHI

    ; Pass over a sector that is already in, so the one after it can be
    ; read. 28 cycles from the rsl read to the first sk2 read.
    LDA FLAGS,Y
    BNE READ_SECTOR

    ; skip 2 checksum nibbles (Y-loop saves bytes vs two unrolled waits)
    LDY #2
SK2
    LDA DATA,X
    BPL SK2
    DEY
    BNE SK2

    ; The data prologue has to be the next one on the disk. Anything else
    ; means this sector's data field went by unread, and searching on
    ; would store the next sector's data under this sector's page.
    LDA #$AD
    JSR WAIT_PROLOGUE
    BNE READ_SECTOR

    ; read 86 secondary nibbles into $0300-$0355 in forward order, A =
    ; running checksum (XOR). Inline, since a JSR/RTS per nibble would
    ; exceed the 32-cycle nibble period. The base trick (sta $0256,y,
    ; Y starting at $AA) lets the loop exit naturally when Y wraps.
    ; 27 cycles from one read to the next.
    LDA #0
    LDY #$AA
SEC_LP
    STY SECW
SEC_W
    LDY DATA,X
    BPL SEC_W
    EOR NIBL,Y
    LDY SECW
    STA $0256,Y
    INY
    BNE SEC_LP

    ; read 256 primary nibbles into ($26),Y (Y wraps), A = running
    ; checksum. 28 cycles from one read to the next.
PRI_LP
    STY SECW
PRI_W
    LDY DATA,X
    BPL PRI_W
    EOR NIBL,Y
    LDY SECW
    STA ($26),Y
    INY
    BNE PRI_LP

    ; The checksum nibble brings the running XOR back to zero on a good
    ; read. On a bad one, read sectors until this one comes around again.
CKS_W
    LDY DATA,X
    BPL CKS_W
    EOR NIBL,Y
    BNE READ_SECTOR

    ; --- Expand: combine 86 secondary + 256 primary into 256 8-bit bytes ---
    ; primary[i] contains the 6 high bits in low position (bits 5..0), and
    ; secondary[i mod 86] has the low pair for primary i, i + 86 and
    ; i + 172 in bits 1..0, 3..2 and 5..4, bit-reversed. Two LSR/ROL pairs
    ; move the low pair in already reversed and shift the next pair to
    ; bits 1..0 for the following pass. X indexes the secondary buffer,
    ; so the slot index is saved on the stack meanwhile.
    TXA
    PHA
    LDY #0
EXP_X
    LDX #0
EXP_LP
    LDA ($26),Y
    LSR $0300,X
    ROL A
    LSR $0300,X
    ROL A
    STA ($26),Y
    INY
    BEQ EXP_END
    INX
    CPX #86
    BLT EXP_LP
    BCS EXP_X
EXP_END
    PLA
    TAX                    ; slot << 4, never zero
    LDY SECN
    STA FLAGS,Y
    RTS


; --- end ---
