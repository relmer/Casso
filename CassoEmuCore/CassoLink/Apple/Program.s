; Casso's CassoLink: the program.
;
; Loaded at $0800 by the shim. It sends Ready once for each return to its main
; loop, with its version, the shim's, its drive map, the ROM's identification
; and a CRC of the program as loaded, and then waits as long as it takes for
; the next operation. Ready isn't repeated during that wait, and a damaged
; packet there is dropped with no reply. Until the PC's next packet starts,
; there and in a write's wait for its data, the PC sends a heartbeat every
; 50 ms:
;
;   Hello           a new connection: a Full Send's screen ends, the label,
;                   the bars and the error are cleared, and the measure of a
;                   silent PC is back at its start
;   Idle            the operation is over: the label is cleared, and the motor
;                   stops after RUNON heartbeats. With a byte, the PC is at
;                   work between an operation's requests, and the label and
;                   the motor stay.
;   Set speed       a 6551 control byte; ACK, then the new speed
;   Read sectors    drive, track, count, sectors: Sector data for each, or
;                   Sector blank, its track, sector and value, for one whose
;                   bytes are all one value
;   Write sectors   drive, track, count, sectors: for each, an Acknowledge
;                   with its number, ACK or NAK for another copy, and the
;                   host's Sector data, written and read back
;   Format track    drive, track, volume, and after the percentages the gap
;                   after each sector, in self-sync bytes (0 for 10)
;   Write track     drive, track, volume and the gap: an Acknowledge for each
;                   of the 16 sectors as for Write sectors, then the track
;                   formatted with their data in one revolution, read back
;                   and compared
;   Time drive      drive, track, revolutions: $A5 the moment each pass of
;                   sector 0's address field after the first is read, so the
;                   PC times the drive's revolution
;   Label           the user's operation, as text: drawn, and Ready again
;   Drive note      a drive, then text: drawn on the drive's row in place of
;                   IDLE or EMPTY until another note, and Ready again
;   Log             the PC's hour and minute, then text: a history line,
;                   drawn at the top of the history, and Ready again
;   Load program    back to the shim, which sends Ready for the program
;   Exit            CassoLink ends, and control returns to BASIC
;   Session screen  whether a Full Send is active, its tone, and its rows' text,
;                   each ending in a zero: drawn, the tone sounded, and Ready
;                   again; not active clears them and ends the session
;   Read CRCs       drive, track, count, sectors: Sector CRCs, each sector's CRC
;                   and whether it was read, computed here so a read again
;                   crosses the link in a few bytes; then the status
;   Set columns     1 for 80 columns where the machine has them, 0 for 40: the
;                   screen drawn again, and Ready again
;   Wait for key    a Full Send's pause, with the prompt's lines, each ending in a
;                   zero: drawn with the motor off,
;                   Key with its code on Space, Q, 1 or 2, Key with 0 about
;                   each second until then. A Cancel, a resync or a packet's
;                   first byte ends it.
;   Krunch          drive, and the CRC-16 of the Apple Pascal directory the host
;                   checked, low byte first: the disk's files moved toward its
;                   start, all here, so a dropped link doesn't stop it partway;
;                   Krunch progress, with the percentage and the files moved,
;                   once the directory is read and after each part of a file;
;                   a Cancel is taken only between files
;
; Others, such as Measure track, are requests to the module loaded.
;
; Bytes $DC to $DF from the PC are reserved, and a packet's byte with one of
; those values is sent as $DC and the byte EOR $20. $DD is a heartbeat. $DE is
; a resync, for a reply that is late: a wait for a packet ends, in the middle
; of one as well, and Ready follows. $DF is a Cancel: the operation stops, and
; Ready follows. In the main loop there is none to stop, so it is dropped.
;
; F on the standard screen sends Key with its code at once, and the host starts
; a Full Send. During a Full Send Q does the same, and the session ends and
; returns to the standard screen; Escape is ignored, so that a second press
; cannot end CassoLink.
;
; Read sectors, Write sectors, Format track and Write track end with two
; percentages, the part of the user's whole operation the request covers, so
; the status row has the progress of the whole operation.
;
; Every operation ends with a Status packet: operation, drive, track,
; progress and an error code (0, or one of the ERR values below). A sector is
; the number in its address field, the physical sector; the host maps DOS 3.3
; and ProDOS numbering onto it.
;
; The status screen on the text page has the connection and whether the PC is
; there; the last Label; each drive's state and its
; bar, one cell a track, with the track and sector over it; the last error,
; until an operation succeeds; and the history, the host's Log lines with the
; newest at the top. During a krunch a map of the disk's blocks is drawn over
; the history, which is drawn again when the krunch ends.
; The PC is silent once SILENT heartbeats in a row are missing, by the time
; between two of them that this Apple measured last, and gone once GONE are.
; Neither ends a wait, except for the rest of a packet from a PC that is gone.
; While the PC is silent, Escape ends an operation or a Full Send.
;
; The disk routines are Casso's own, from Apple's published description of
; the Disk II and the 6-and-2 encoding Casso's DiskFieldFormat writes: the
; arm is stepped by its phases, sectors are found by their address fields,
; and data fields are read and written in 6-and-2. Writes go through one
; cycle-counted loop, the player, which writes a prepared stream of nibbles
; 32 cycles apart and each self-sync byte 40 cycles after the one before it.
;
; NMOS 6502 code throughout.
;
; The W5100 build, for an Uthernet II, has its own byte routines and its
; own ends to Set speed, Load program and Exit; the rest is the same code.
; The shim has socket 0 connected to the PC: bytes to send go in the chip's
; transmit memory and are sent before each wait for a byte, or once 128 are
; waiting. When the PC disconnects, the socket listens again within about a
; second. While the socket listens, an Apple
; booted from the universal disk sends its announcement each second, so Casso
; Explorer finds it again. Set speed is acknowledged and
; changes nothing, and Exit disconnects the socket.
;
; The 6551 build also runs a card the shim found with the Pascal 1.1
; firmware signature and no 6551: SHIMPAS is $80, and the byte routines call
; the firmware through the shim, which stays resident. The card's switches
; or firmware set its speed, so Set speed is acknowledged and changes
; nothing.
;
; A IIgs's modem and printer ports are driven the same way, with SHIMPAS at
; $C0: the shim's three jumps go to its 8530 routines rather than to the
; firmware, and packets are read from the 8530 and written to it directly.
; Set speed sets the 8530 through the shim, and Load program
; starts the shim at the speed set. The 8530 alone runs at 230,400 baud, which
; it is set to only at 2.8 MHz, when a byte comes every 122 cycles. With the PC
; gone, or sending at another speed, the port goes back to 115,200, where the
; PC looks for it.
;
; On a IIgs or a //c Plus the program runs at the fast speed. The disk loops,
; the delays, and the tone are counted in cycles, so slow sets 1 MHz ahead of
; each and fast ends it. A serial build's shim sets 1 MHz in its startup part,
; and gsinit ends that. A IIgs also sets 1 MHz while a drive's motor is on in a
; slot with its detector on. Slot 6's is off while the program runs, as the
; motor is on between one track and the next. The machine's speed and the
; detector as they were are put back when CassoLink ends.
;
; The cassette build, for a ][+ or //e with no serial card, is loaded from
; tape by the monitor and talks through the cassette ports in Casso's audio
; encoding (R45). Its bytes to send go in TXBUF and are sent as one burst
; before each wait for a byte, or once TXBUF is full; a burst received goes
; into RXBUF whole, and the program reads it from there. Set speed is
; acknowledged and changes nothing, Load program returns to the main loop, and
; a Cancel is a packet, taken only when the program next waits for a byte. The
; PC's bytes have no heartbeats, resyncs or reserved bytes, so each wait has a
; timeout, Ready is sent again after each second with no reply, and an Idle is
; followed by a Ready after 100 ms.

        ifndef PROGVER
PROGVER = 1
        endif

; GSFAST: the build that sets a IIgs's port to 230,400 baud.
        ifndef W5100
        ifndef NETWORK
        ifndef CASSETTE
        ifndef FAULTS
GSFAST   = 1
        endif
        endif
        endif
        endif
        ifndef SHIMVER
SHIMVER = 1
        endif

; Ready's shim version: a W5100 build sets bit 7, a cassette build bit 6 and
; the network build both, so the host sends the program built for the chip
; whatever the link it connected through.
        ifdef NETWORK
READYVER = SHIMVER + $C0
        else
        ifdef W5100
READYVER = SHIMVER + $80
        else
        ifdef CASSETTE
READYVER = SHIMVER + $40
        else
READYVER = SHIMVER
        endif
        endif
        endif

; The network build, for an original Uthernet's CS8900A or a LANceGS's
; LAN91C96: the network shim at $B000 has the stack, and each datagram's
; payload is at RXDATA or TXDATA in its frames. Its connection and address
; are drawn as the W5100 build's are.
        ifdef NETWORK
IPNET    = 1
RXDATA   = $962A                ; the payload of the datagram received
TXDATA   = $9C2A                ; and of the one put together to send
LINKMAX  = $0400                ; the most bytes a datagram of the link has
        endif
        ifdef W5100
IPNET    = 1
        endif

; The 6551, through slotx: slot * 16, $20 for the //c's port 2.
ACIADATA = $C088
ACIASTAT = $C089
ACIACMD  = $C08A
ACIACTL  = $C08B
RDRF     = $08
TDRE     = $10
SCCBCMD  = $C038                ; a IIgs's 8530: channel B's command register,
SCCBDATA = $C03A                ; and data register; channel A's are one higher
SCCTBE   = $04                  ; its register 0, bit 2: the transmit buffer empty

        ifdef W5100
; The W5100, through slotx: slot * 16, $30 for slot 3.
WZHI     = $C085                ; the pointer, high byte
WZLO     = $C086                ; and low byte
WZDATA   = $C087                ; the byte at the pointer, which then advances
SKREG    = $04                  ; socket 0's registers' page
SKMR     = $00                  ; its mode
SKCR     = $01                  ; its command
SKIR     = $02                  ; its interrupts
SKSR     = $03                  ; its state
SKPORT   = $04                  ; its port
SKTXWR   = $24                  ; where the next byte to send goes
SKRXRSR  = $26                  ; bytes received
SKRXRD   = $28                  ; the next byte to read
TXMEM    = $40                  ; socket 0's transmit memory's page, for 4 KB
RXMEM    = $60                  ; the receive memory's
CMOPEN   = $01
CMLISTEN = $02
CMDISCON = $08
CMCLOSE  = $10
CMSEND   = $20
CMRECV   = $40
STLISTEN = $14
STSYNRCV = $16
STESTAB  = $17
IRSENDOK = $10
IRSENT   = $18                  ; SEND_OK or TIMEOUT
STUDP    = $22
ANNREG   = $05                  ; socket 1's registers' page, for the announcements
ANNTX    = $50                  ; and its transmit memory's page, for 4 KB
        endif

        ifdef CASSETTE
; The cassette ports, and the buffers above the program's, where DOS would be.
CASOUT   = $C020                ; any access toggles the output
CASIN    = $C060                ; the input's level, in bit 7
RXBUF    = $9600                ; a burst received, to $A7FF
RXEND    = $A800
TXBUF    = $A800                ; the bytes put, sent as a burst, to $B9FF
TXEND    = $BA00
; Casso's audio encoding, in cycles of the delay loops and rounds of the
; edge loop (cedge, 14 cycles a round) at 1.0227 MHz. A bit is a full cycle,
; 511 cycles for a 0 and 1,023 for a 1, a tone half 1,023, as
; CassetteCodec has them in microseconds.
TONES    = 64                   ; the tone's half cycles
TONEX    = 200                  ; 5 * 200 + 22 cycles a tone half
ZEROX    = 44                   ; 10 * 44 + 68 cycles a 0 cycle
ONEX     = 95                   ; 10 * 95 + 69 cycles a 1 cycle
CRPRE    = 5                    ; the rounds a cycle's code takes between edges
CRTLO    = 55                   ; a tone half: 750 to 1,500 microseconds
CRTHI    = 110
CRMARK   = 46                   ; a half shorter than 625 microseconds ends the tone
CRBIT    = 55                   ; a cycle of 750 microseconds or more is a 1
CRCYC    = 110                  ; and one of 1,500 or more ends the burst
CRSECOND = 285                  ; units of 256 rounds in a second
        endif

; The transports that send what they put when they next wait for a byte.
        ifdef W5100
BUFFERED = 1
        endif
        ifdef NETWORK
BUFFERED = 1
        endif
        ifdef CASSETTE
BUFFERED = 1
        endif

; The Disk II, through diskx: slot * 16, $60 for slot 6.
PHASEOFF = $C080                ; + phase * 2
PHASEON  = $C081
MOTOROFF = $C088
MOTORON  = $C089
DRIVE1   = $C08A
DRIVE2   = $C08B
Q6L      = $C08C
Q6H      = $C08D
Q7L      = $C08E
Q7H      = $C08F
RDALTCHAR = $C01E               ; a //e's or //c's alternate characters, in bit 7
ALTCHAROFF = $C00E              ; the primary characters, which flash
ALTCHARON = $C00F               ; the alternate characters, which have inverse lowercase

; Commands: CMDREADY and the rest are assigned ahead of this source by
; LinkProgram, from CassoLinkCodec::kCommands, the one list of them.

; A module: code the PC loads at MODBASE for requests that aren't the
; program's. It is on the disk buffers, RAWBUF to the end of ENCBUF, so an
; operation that uses them clears modok, and the PC loads the module again.
; Its header is MODMAGIC, its id and version, the PROGVER it
; was assembled against, its length with the header, the CRC-16/XMODEM of
; the bytes after the CRC, and its requests: a count, then each one's
; command and entry. An entry is jumped to with the request's payload in
; PKTBUF, and ends at opdone or main.
MODBASE   = $5000
MODLIMIT  = $9000
MODMAGIC0 = 'C'
MODMAGIC1 = 'M'
MODID     = 2                   ; the header's fields, by offset
MODVER    = 3
MODPROG   = 4
MODLEN    = 6
MODCRC    = 8
MODCOUNT  = 10
MODTABLE  = 11

; Fault's kinds, in Debug builds alone. The first three change a byte the
; Apple sends, counted from the operation's first: flipped, dropped, or sent
; after a stall. The others change a sector: not read, sent with a bit of
; its data flipped and the CRC computed for the change, or given a wrong CRC
; in reply to Read CRCs.
FLTFLIP   = 1
FLTDROP   = 2
FLTSTALL  = 3
FLTUNREAD = 4
FLTDATA   = 5
FLTCRC    = 6

        ifdef NETWORK
SHIM      = $B000
SHIMCHIP  = SHIM + $39            ; the network shim's chip: 1 for a CS8900A, 2 for a LAN91C96
SHIMSEND  = SHIM + $3A            ; its send of X and Y bytes at TXDATA
SHIMRECV  = SHIM + $3D            ; its wait of A seconds for a datagram at RXDATA
SHIMRXLEN = SHIM + $44            ; the length of the datagram received
        else
SHIM      = $3A00
        endif
SHIMSPEED = SHIM + $02            ; the shim's 6551 control byte
SHIMTEXT  = SHIM + $06            ; its speed's text, six characters
SHIMDIAL  = SHIM + $0C            ; a Wi-Fi modem's dial command
SHIMADDR  = SHIM + $0C            ; a W5100 shim's address
SHIMPORT  = SHIM + $1E            ; a W5100 shim's TCP port, high byte first
SHIMMAC   = SHIM + $18            ; a W5100 shim's MAC address
SHIMSAVED = SHIM + $34            ; nonzero once the shim saved the machine's state
SHIMRESET = SHIM + $35            ; the reset vector the shim found, and its check
SHIMPAS   = SHIM + $39            ; $80 when the card is run through its Pascal 1.1 firmware
SHIMPSTAT = SHIM + $3A            ; the shim's calls of that firmware: status,
SHIMPREAD = SHIM + $3D            ; read
SHIMPWRITE = SHIM + $40           ; and write, X and Y changed
SHIMGS    = SHIM + $43            ; 0 until slowed; then bit 0 for a IIgs, bit 1 for a //c Plus, and bit 7 when it was fast
SHIMSCC   = SHIM + $44            ; the shim's setting of a IIgs's port to the speed in A
CYAREG    = $C036                 ; a IIgs's speed register: bit 7 for its fast speed
ZIPLOCK   = $C05A                 ; a //c Plus's accelerator: $5A four times unlocks it and $A5 locks it
ZIPCALL   = $C7C7                 ; its firmware: $05 reads its control word, $06 sets it
ZIPPORT5  = $C0D0                 ; a port's I/O, which sets 1 MHz for about 50 ms
DHIRESOFF = $C05F                 ; double high resolution off, which $06 can turn on
ZPSAVE    = $3900                 ; the zero page the shim found, below the shim
ACK       = $06
NAK       = $15

; Operations, as the Status packet and the screen report them.
OPIDLE   = 0
OPREAD   = 1
OPWRITE  = 2
OPFORMAT = 3
OPSPEED  = 4
OPDISK   = 5                    ; a Full Send's pause, on the status row alone
OPCAPT   = 6                    ; a raw capture: the bar has the quarter track

QUIETDRIVE = $80                ; the drive's bit for a check the PC reports itself
STATWP     = $40                ; Status's drive bit for a write-protected disk
STAT13     = $20                ; and for a 13-sector address field seen

; Errors.
ERRNONE    = $00
ERRPROTECT = $10                ; the disk is write-protected
ERRNOTFND  = $20                ; no address field for the sector
ERRDATA    = $30                ; the data field did not decode
ERRVERIFY  = $40                ; the sector read back differently
ERRLINK    = $50                ; the host's data did not arrive whole
ERRDRIVE   = $60                ; no such drive
ERRCHANGED = $70                ; Krunch: the directory differs from the host's

; Buffers, page-aligned so indexed loads never cross a page.
INVTAB   = $4000                ; nibble -> 6-bit value
CRCLO    = $4100                ; CRC-16/XMODEM table
CRCHI    = $4200
SECBUF   = $4300                ; a sector to write
WRAUX    = $4700                ; write: the 86 two-bit groups
WRPRI    = $4800                ; write: the 256 six-bit values
PKTBUF   = $4900                ; a command's payload
WSTREAM  = $4A00                ; a sector's write stream, two pages
FSTREAM  = $5000                ; a track's format stream, 25 pages
RAWBUF   = $5000                ; read: a track's raw sectors, two pages each, to $6FFF
WSLOTS   = $7000                ; write sectors: each sector's stream, two pages each, to $8FFF,
                                ; on ENCBUF's pages, as Write sectors encodes nothing
AUXT0    = $4C00                ; a 6-bit group's two bits for the first third
AUXT1    = $4C40                ; for the second
AUXT2    = $4C80                ; for the third
AUXA0    = $4D00                ; sendsector: a sector's bits, 86 per third
AUXA1    = AUXA0 + 86
AUXA2    = AUXA1 + 86
PENDING  = $4980                ; read: a flag per physical sector not yet read
PAGEBUF  = $3800                ; sendpage: a packet's 256 bytes, above every build's end
                                ; and over Universal.s's ZPCOPY, read only before a shim starts
ENCBUF   = $7000                ; write track: each sector's 86 groups on one
                                ; page and 256 values on the next, to $8FFF
ENCT0    = $9000                ; encode: a byte's low two bits, swapped, for
ENCT1    = $9100                ; the first third of a sector, shifted for the
ENCT2    = $9200                ; second, and for the third
KFLO     = $4400                ; Krunch: each directory entry's first block,
KFHI     = $4480                ; by its slot, low and high bytes,
KNLO     = $4500                ; and the block after its last
KNHI     = $4580
KHIST    = $9300                ; Krunch: the history's rows while the block map
                                ; is drawn over them, main memory's 320 bytes and
                                ; then auxiliary memory's, to $957F
KCHAR    = $4E10                ; Krunch: each block's character in the block map,
                                ; a letter of its file's name or a space, to $4F27
FPAGES   = 26                   ; the format stream, whatever its gaps
WSTART   = 512 - 355            ; the sector stream and its end mark end at its second page's end
NIBSTART = WSTART + 8           ; its 343 data field nibbles, after 5 syncs and the prologue
SYNCEND  = NIBSTART - 3         ; where the prologue starts
NIBEND   = NIBSTART + 343 - 256 ; where the nibbles end on the second page
PEND     = $01                  ; the end of a write stream
RTPAGES  = 150                  ; readtrack: six revolutions of nibbles, in pages

; Zero page.
slotx    = $06                  ; as the shim set it
plo      = $07                  ; the whole operation's percentage at the
phi      = $08                  ; request's start, and at its end
fdata    = $09                  ; buildformat: nonzero for ENCBUF's sectors
misses   = $0A                  ; revolutions in a row with no address field
revs     = $0B                  ; Time drive: passes left to report
pages    = $0B                  ; readtrack: pages of nibbles left to read
fgap     = $0C                  ; the gap after each sector, in self-sync bytes
idles    = $0D                  ; heartbeats left of the motor's run-on; in the
                                ; cassette build, Idles since the last operation
vflag    = $0E                  ; nonzero while a written track is read back
fsmode   = $0F                  ; nonzero during a Full Send
diskx    = $E0
drive    = $E1                  ; 1 or 2
track    = $E2
sector   = $E3
volume   = $E4
count    = $E5                  ; sectors in the request
index    = $E6                  ; the one being worked on
op       = $E7
err      = $E8
crclo    = $E9
crchi    = $EA
ptr      = $EB                  ; and $EC
tmp      = $ED
tmp2     = $EE
tmo      = $EF                  ; $EF-$F1: the receive timeout
avol     = $F2                  ; an address field: volume, track, sector,
atrk     = $F3                  ; checksum
asec     = $F4
achk     = $F5
target   = $F6                  ; the half-track the arm is going to
pagecnt  = $F7
tries    = $F8
peor     = $F9                  ; the EOR of a payload
savex    = $FA
envcmd   = $FB
lenlo    = $FC
lenhi    = $FD
curhalf  = $FE                  ; and $FF: each drive's half-track, $FF unknown
        ifdef W5100
rxrd     = $24                  ; and $25: the next byte to read, as Sn_RX_RD counts
rxn      = $26                  ; and $27: bytes received and not yet read
txwr     = $28                  ; and $29: where the next byte goes, as Sn_TX_WR counts
txn      = $2A                  ; bytes put since the last SEND
wsavy    = $2B                  ; getbt and putb: Y as it came
wbyte    = $2C                  ; putb: the byte; putword: a difference
wnum     = $2E                  ; and $2F: putword's value
wdig     = $30                  ; putword: the digit
wlead    = $31                  ; putword: nonzero once a digit is drawn
        endif
        ifdef NETWORK
rxn      = $26                  ; and $27: the datagram's bytes not yet read
txn      = $28                  ; and $29: bytes put and not yet sent
wsavy    = $2B                  ; getbt and putraw: Y as it came
wbyte    = $2C                  ; putword: a difference
wnum     = $2E                  ; and $2F: putword's value
wdig     = $30                  ; putword: the digit
wlead    = $31                  ; putword: nonzero once a digit is drawn
        endif
        ifndef CASSETTE
el       = $D0                  ; and $D1: gbround: the rounds of the gap being counted
periods  = $D2                  ; and the gaps before it with no byte
gap      = $D3                  ; and $D4: the rounds between two heartbeats, measured
quietn   = $D5                  ; and $D6: the rounds since the last byte
waited   = $D7                  ; nonzero once a wait for a byte has lasted a round
beat     = $D8                  ; nonzero after a heartbeat of this wait
inpkt    = $D9                  ; nonzero from a packet's first byte to the next wait
                                ; for a packet, and without bit 7 in a pause for a key
busy     = $DA                  ; nonzero while the PC is at work between requests

RUNON    = 40                   ; the heartbeats the motor runs on for
SILENT   = 20                   ; the gaps with no byte before the PC is silent
GONE     = 100                  ; and before it is gone
FASTEST  = 100                  ; the fastest Apple, as a multiple of 1 MHz

; FLOOR: the rounds of 256 polls in 50 ms at 1 MHz, by getbt's cycles a poll.
; WKROUNDS: wkwait's rounds in about a second.
        ifdef NETWORK
FLOOR    = 10                   ; about 160 cycles, each counted as PASPOLLS
WKROUNDS = 24
        else
        ifdef W5100
FLOOR    = 3                    ; about 70 cycles
WKROUNDS = 48
        else
FLOOR    = 12                   ; 16 cycles
WKROUNDS = 52
WKPAS    = 3                    ; wkwait: PASPOLLS, for its longer poll
WKPOLLS  = 4                    ; and the polls of getbt's loop in one of its
        endif
        endif
PASPOLLS = 8                    ; a poll through a card's firmware or the network
                                ; shim takes the time of this many of the 6551
        else
WKROUNDS = 100                  ; of 10 ms
        endif
        ifdef CASSETTE
rxptr    = $24                  ; and $25: the next byte of RXBUF to read
rxn      = $26                  ; and $27: bytes in RXBUF not yet read
txn      = $28                  ; and $29: bytes in TXBUF
cptr     = $2A                  ; and $2B: a burst's next byte
clen     = $2C                  ; and $2D: a burst's bytes left
cbyte    = $2E                  ; the byte being sent or received
cbits    = $2F                  ; its bits left
clast    = $30                  ; the input's level at its last edge, in bit 7
wsavy    = $31                  ; getbt and putb: Y as it came
        endif

        .org $0800

        jmp entry
        .word PROGVER           ; $0803: the version the shim draws

; The timed loops come first, ahead of every FAULTS hook, so they are at the
; same addresses in every build.

; The player's cycle counts are exact only while none of its branches crosses a
; page, which costs a cycle more. PLAYSPAN is its bytes to dly12's end, and it
; starts at a page boundary only when they would cross one where it is. A
; unit test checks the span.
PLAYSPAN = $89
        if (* & $FF) > ($100 - PLAYSPAN)
        .align 256
        endif

; play: the stream from page A, offset Y, up to its end mark, PEND, written
; by the drive. A 0 in the stream is a self-sync byte; every nibble has bit 7
; set, so one bpl finds both a sync and the end.
;
; The stores are indexed, as in Apple's RWTS: an indexed store reads its
; address in the cycle before it writes it, and the first access starts the
; controller's write loop, so the second is taken as data. The controller
; then takes data only every fourth cycle. An absolute store is a cycle out
; of step, and nothing is written (Sather, Understanding the Apple IIe).
;
; Cycles from one store to the next, each a whole number of 4-cycle bit
; cells: data to data 32; data to sync, sync to sync 40; sync to data 32.
; Every path from a store back to plda is 21 cycles, the one that steps the
; page as well, so a page crossing adds no time. Extra time there would put
; zero bits between two nibbles, three or more in a row, which Apple's own
; disks never have and which a weak drive can read as a 1.
play:   sta plda+2
        ldx diskx
        lda Q6H,x
        lda Q7L,x
        lda #$FF
        sta Q7H,x               ; write mode, a self-sync byte loaded
        ora Q6L,x               ; 4
        jsr dly12               ; 12
        nop                     ; 2
        jmp plda                ; 3: 21 from the store
plda:   lda WSTREAM,y           ; 4   (the page is set above)
        bpl pspec               ; 2 / 3
        sta Q6H,x               ; 5: a data byte 11 after plda
        ora Q6L,x               ; 4   at once, or the latch loads twice
        iny                     ; 2
        beq pcross              ; 2 / 3
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        jmp plda                ; 3: 21 from the store
pspec:  bne pdone               ; 2 / 3   the end mark
        bit $00                 ; 3
        lda #$FF                ; 2
        sta Q6H,x               ; 5: a self-sync byte 19 after plda
        ora Q6L,x               ; 4
        iny                     ; 2
        beq pcross              ; 2 / 3
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        jmp plda                ; 3: 21 from the store
pcross: inc plda+2              ; 6
        bit $00                 ; 3
        jmp plda                ; 3: 21 from the store, as without a crossing; Two self-sync bytes follow the stream's last nibble before the write is
; turned off. The //c's IWM writes a stored byte only after the byte before
; it, so a write turned off just after the last store loses the end of the
; stream: a sector's epilogue, and so the sector. The first sync is stored
; 40 cycles after the last nibble, the second 40 after it, and the wait after
; them is past both being written.
pdone:  nop                     ; 31 cycles to here from the last store
        lda #$FF                ; 2
        sta Q6H,x               ; 5: 40 after the last store
        ora Q6L,x               ; 4
        jsr dly12               ; 12
        jsr dly12               ; 12
        nop                     ; 2
        bit $00                 ; 3
        lda #$FF                ; 2
        sta Q6H,x               ; 5: 40 after the first
        ora Q6L,x               ; 4
        jsr dly12               ; 96 cycles: both out of the IWM
        jsr dly12
        jsr dly12
        jsr dly12
        jsr dly12
        jsr dly12
        jsr dly12
        jsr dly12
        lda Q7L,x               ; read mode
        lda Q6L,x
        rts
dly12:  rts                     ; jsr and rts: 12 cycles


entry:  sei
        cld
        ldx #$FF
        txs
        jsr mktables            ; the CRC table, for selfcrc
        jsr selfcrc             ; ahead of the stores below into the program's code
        lda slotx
        bne slotok
        lda #$20
        sta slotx
slotok:
        ifdef NETWORK
        lda #0
        sta rxn
        sta rxn+1
        sta txn
        sta txn+1
        else
        ifdef CASSETTE
        lda #0
        sta rxn
        sta rxn+1
        sta txn
        sta txn+1
        lda CASIN
        sta clast
        else
        ifdef W5100
        ora #<WZDATA
        ifndef FAULTS
        sta pkdst+1             ; putblk's stores
        sta pkdst1+1
        endif
        sta guload+1            ; getrun's reads
        sta guesc+1
        sta wzput+1             ; each write of the data is absolute, as an
        jsr wzsync              ; indexed store reads it first, which would
                                ; advance the pointer
        else
        clc
        adc #<ACIADATA
        sta pbsta+1
        sta sdsta+1             ; sendsector's own store and status read,
        sta pgsta+1             ; and sendpage's, absolute for the same
        clc                     ; reason as putb's
        adc #1
        sta sdwait+1
        sta pgwait+1
        ifndef FAULTS
        lda slotx               ; a IIgs's 8530 read by getbt: $3A less the
        lsr a                   ; slot, so channel B for the modem port in
        lsr a                   ; slot 2 and A for the printer port in slot 1
        lsr a
        lsr a
        eor #$FF
        sec
        adc #<SCCBCMD+2
        sta gzstat+1
        sta pzstat+1
        sta spreg+1
        sta spmode+1
        clc
        adc #2
        sta gzdata+1
        sta pzdata+1
        bit SHIMPAS             ; and written by sendsector and sendpage in
        bvc stchip              ; place of the 6551
        sta sdsta+1
        sta pgsta+1
        lda gzstat+1
        sta sdwait+1
        sta pgwait+1
        lda #SCCTBE
        sta sdmask+1
        sta pgmask+1
stchip:
        endif
        endif
        endif
        endif
        lda #$60
        sta diskx
        lda #$FF
        sta curhalf
        sta curhalf+1
        lda #OPIDLE
        sta op
        lda #1
        sta drive
        lda #0
        sta track
        sta sector
        sta plo
        sta phi
        sta index
        sta count
        sta idles
        sta pcflag
        sta spinning
        ifdef CASSETTE
        sta silent
        else
        sta busy
        endif
        sta fdata
        sta vflag
        sta fsmode
        ifdef CASSETTE
        lda #3
        sta tmolen
        else
        jsr setgap
        endif
        jsr readid
        ifndef CASSETTE
        jsr gsinit              ; ahead of the reset vector, as exitlink restores the speed
        endif
        lda #<exitlink          ; Control-Reset ends CassoLink cleanly
        sta $03F2
        lda #>exitlink
        sta $03F3
        eor #$A5
        sta $03F4
        jsr probe
        jsr lccheck
        jsr ridsum
        jsr drawscreen

main:
        ifdef FAULTS
        lda #0                  ; a byte's fault lasts for one operation
        sta fltact
        lda fltdone             ; and a sector's until its sector is read
        beq mnarmed
        lda #0
        sta fltpend
        sta fltdone
mnarmed:
        endif
        ifndef CASSETTE
        lda #1                  ; the fast speed, wherever a wait's end left it
        sta nslow
        jsr fast
        endif
        ifdef CASSETTE
        lda $C000               ; Escape on the Apple ends CassoLink
        cmp #$9B
        beq mnesc
        cmp #$C6                ; F or f asks for a Full Send
        beq mnfull
        cmp #$E6
        beq mnfull
        cmp #$D6                ; V or v turns a Full Send's verification on or off
        beq mnverify
        cmp #$F6
        beq mnverify
        cmp #$D1                ; Q or q ends a Full Send
        beq mnquit
        cmp #$F1
        bne mnokey
mnquit: ldx fsmode
        beq mnokey
        sta $C010
        lda #$D1
        jsr sendkey
        jmp mnokey
mnverify: ldx fsmode
        beq mnokey
        sta $C010
        lda #$D6
        jsr sendkey
        jmp mnokey
mnfull: ldx fsmode
        bne mnokey
        sta $C010
        lda #$C6
        jsr sendkey
        jmp mnokey
mnesc:  sta $C010
        ldx fsmode
        bne mnokey
        jmp exitlink
mnokey: lda #OPIDLE
        sta op
        jsr showop
        jsr sendready
        lda #1                  ; a second for the reply
        sta tmolen
        jsr getenvt
        lda #3                  ; and three for each byte of an operation
        sta tmolen
        bcc mreply
        jsr nopc
        lda pcflag              ; the drive stops with no PC; a PC that
        bne mnspin              ; replies later, as a capture's analysis
        jsr motoroff            ; between reads does, finds it spinning
mnspin: jmp main
mreply: jsr getpayload
        bcc mrgot               ; main is out of a branch's range
        jmp main
mrgot:  jsr pcok
        lda envcmd
        cmp #CMDIDLE
        bne notidle
        lda lenlo               ; an Idle with a byte is the PC at work between
        bne mnwait              ; an operation's requests: the label and motor stay
        jsr clrlabel            ; the user's operation is over
        lda idles               ; the motor runs on for IDLEOFF Idles, about
        cmp #IDLEOFF            ; two seconds, so the user's next operation
        bcc mnidle              ; does not wait for it to come up to speed
        jsr motoroff
        jmp mnwait
mnidle: inc idles
mnwait: lda #100
        jsr delayms
        jmp main
        else
        lda #OPIDLE
        sta op
        jsr showop
        jsr pollcancel          ; stale resyncs dropped
        lda fsmode              ; a Full Send's key is sent ahead of Ready, as the
        beq mnready             ; PC's next request follows Ready at once, and a
        lda $C000               ; 6551 loses bytes received during a send
        bpl mnready
        jsr grfkey
mnready: jsr sendready
mnwait: jsr getenvt
        jsr getpayload
        bcs mnwait              ; damaged: the PC sends a resync
        jsr pcback
        lda #0
        sta busy
        lda envcmd
        cmp #CMDIDLE
        bne notidle
        lda lenlo               ; an Idle with a byte is the PC at work between
        sta busy                ; an operation's requests: the label and motor stay
        bne mnidle
        jsr clrlabel            ; the user's operation is over
        lda #RUNON              ; and the motor runs on for the next one
        sta idles
mnidle: jmp main
        endif
notidle: cmp #CMDSPEED
        bne notspeed
        jmp dospeed
notspeed: cmp #CMDREAD
        bne notread
        jmp doread
notread: cmp #CMDWRITE
        bne notwrite
        jmp dowrite
notwrite: cmp #CMDFORMAT
        bne notformat
        jmp doformat
notformat: cmp #CMDWTRACK
        bne notwtrack
        jmp dowtrack
notwtrack: cmp #CMDLABEL
        bne notlabel
        jmp dolabel
notlabel: cmp #CMDLOG
        bne notlog
        jmp dolog
notlog: cmp #CMDNOTE
        bne notnote
        jmp donote
notnote: cmp #CMDTIME
        bne nottime
        jmp dotime
nottime: cmp #CMDLOAD
        bne notload
        jmp doload
notload: cmp #CMDEXIT
        bne notexit
        jmp exitlink
notexit: cmp #CMDSCREEN
        bne notscreen
        jmp doscreen
notscreen: cmp #CMDCOLS
        bne notcols
        jmp docols
notcols: cmp #CMDREADCRC
        bne notcrc
        jmp docrcs
notcrc: cmp #CMDKEY
        bne notkey
        jmp dowaitkey
notkey: cmp #CMDKRUNCH
        bne notkrunch
        jmp dokrunch
notkrunch: cmp #CMDMODULE
        bne notmodule
        jmp domodule
notmodule: jsr modfind          ; a request of the module loaded
        bcs notmodreq
        jmp modjmp
notmodreq: lda envcmd
        ifdef FAULTS
        cmp #CMDFAULT
        bne tomain
        jmp dofault
        endif
tomain: jmp main

; exitlink: CassoLink ends, by Control-Reset, Escape or the PC's Exit, and
; control returns to BASIC. The drive is in read mode with its motor off and
; the 6551's DTR off, so the PC's DSR drops; the zero page and reset
; vector the shim saved are put back; the program of Applesoft or Integer
; BASIC is emptied as NEW does, since the program was loaded over it; input and output are the
; keyboard and screen; and DOS's warm start follows, or Applesoft's warm
; start when there is no DOS.
exitlink: sei
        cld
        jsr col40
        bit lcase               ; the primary characters again, for BASIC
        bpl xlprim
        sta ALTCHAROFF
xlprim:
        ldx #$FF
        txs
        ldx diskx
        lda Q7L,x
        lda Q6L,x
        jsr motoroff
        ifdef CASSETTE
        jmp lvbasic             ; no shim saved the machine's state
        else
        jsr gsrestore
        ifdef NETWORK
        jsr flush
        else
        ifdef W5100
        lda #CMDISCON           ; the PC's connection ended, then the socket
        jsr wzcmd               ; closed, after at most a few seconds
        lda #0
        sta tmo
        sta tmo+1
xlwait: jsr wzstat
        beq xlclose
        inc tmo
        bne xlwait
        inc tmo+1
        bne xlwait
xlclose: lda #CMCLOSE
        jsr wzcmd
        else
        bit SHIMPAS             ; a card run through its firmware has no DTR here
        bmi xlnodtr
        ldx slotx
        lda #$0A                ; DTR off, as the shim set it otherwise
        sta ACIACMD,x
xlnodtr:
        endif
        endif
        endif
        lda SHIMSAVED          ; 1 once the shim saved them; an older shim
        cmp #1                  ; has code there, which is left alone
        bne lvbasic
        ldx #0
lvzp:   lda ZPSAVE,x
        sta $00,x
        inx
        bne lvzp
        lda SHIMRESET
        sta $03F2
        lda SHIMRESET+1
        sta $03F3
        lda SHIMRESET+2
        sta $03F4
        lda #0
        sta SHIMSAVED
lvbasic: lda #0                 ; text output plain, whatever was saved:
        sta $F3                 ; FLASHBIT off and INVFLG normal, as a zero
        lda #$FF                ; INVFLG prints every character as @
        sta $32
        lda #0
        sta $0800
        sta $0801
        sta $0802
        lda #$01                ; TXTTAB, BASIC's program, at $0801
        sta $67
        lda #$08
        sta $68
        sta $6A
        sta $6C
        sta $6E
        lda #$03                ; VARTAB, ARYTAB and STREND at $0803: no
        sta $69                 ; program and no variables
        sta $6B
        sta $6D
        lda $E000               ; a JSR in Integer BASIC, a JMP in Applesoft
        cmp #$20
        bne lvkbd
        lda $4C                 ; Integer BASIC's NEW: its program, PP, empty
        sta $CA                 ; at HIMEM, and its variables, PV, at LOMEM
        lda $4D
        sta $CB
        lda $4A
        sta $CC
        lda $4B
        sta $CD
lvkbd:  jsr $FE89               ; SETKBD: input from the keyboard
        jsr $FE93               ; SETVID: output to the screen
        jsr $FB2F               ; INIT: the text screen, the whole window
        jsr $FC58               ; HOME
        ifdef NETWORK
        lda #$4C                ; DOS is gone, as the network shim and its
        sta $03D0               ; frames were loaded over it: DOS's warm start
        lda #<$E003             ; and Control-Reset go to Applesoft's
        sta $03D1
        sta $03F2
        lda #>$E003
        sta $03D2
        sta $03F3
        eor #$A5
        sta $03F4
        jmp $E003
        endif
        lda $03D0               ; DOS's warm start, a JMP into DOS
        cmp #$4C
        bne lvwarm
        lda $03D2
        cmp #$9D
        bcc lvwarm
        jmp $03D0
lvwarm: jmp $E003               ; BASIC's warm start, at its ] or > prompt

; Time drive: sector 0's address field found on the track, then $A5 sent as
; each later pass of it is read, one a revolution; the time between the
; PC's timestamps on them is the drive's revolution.
dotime: jsr modoff           ; the disk buffers, and the module on them
        lda PKTBUF+2
        sta revs
        lda #0
        sta PKTBUF+2            ; no sector count for begin
        lda #OPREAD
        jsr begin
        bcs tmdone
        lda #0
        sta sector
        jsr slow                ; to opdone, as main ends it
        jsr findsector
        bcs tmdone
tmloop: jsr findsector
        bcs tmdone
        lda #$A5
        jsr putb
        ifdef BUFFERED
        jsr flush               ; sent at once, as the PC times its arrival
        endif
        dec revs
        bne tmloop
tmdone: jmp opdone

; getgap: fgap from the request's byte after its percentages, or 10 when the
; request has none or it is outside 4 to 40.
getgap: lda #10
        sta fgap
        lda lenlo
        cmp #6
        bcc ggdone
        lda PKTBUF+5
        cmp #4
        bcc ggdone
        cmp #41
        bcs ggdone
        sta fgap
ggdone: rts

; doload: back to the shim, at the speed the 6551 is at now, which is the
; speed the host sends the program at; and with the dial command marked as
; dialed, as a modem link is connected already. A W5100's connection is left open, with what
; was read given back and what was put sent.
        ifdef NETWORK
doload: jsr col40
        jsr flush
        jsr slow                ; the shim runs at 1 MHz
        jmp SHIM
        else
        ifdef CASSETTE
doload: jmp main                ; the program came from the cassette input, with no shim
        else
        ifdef W5100
doload: jsr col40
        jsr flush
        jsr rxdone
        jsr slow                ; the shim runs at 1 MHz
        jmp SHIM
        else
doload: jsr col40
        jsr gsload
        bit SHIMPAS             ; the firmware's card has no 6551 speed to set,
        bpl dlacia              ; and a IIgs's port has its speed in the shim
        bvs dlgs
        jmp SHIM
dlgs:   lda SHIMSPEED
        jmp dlspeed
dlacia: ldx slotx
        lda ACIACTL,x
        sta SHIMSPEED
dlspeed: and #$0F
        ldx #0
dlfind: cmp speeds,x
        beq dlfound
        inx
        inx
        inx
        cpx #speedend-speeds
        bne dlfind
dlfound: lda speeds+1,x
        sta ptr
        lda speeds+2,x
        sta ptr+1
        ldy #0
dltext: lda (ptr),y
        beq dlpad
        sta SHIMTEXT,y
        iny
        cpy #6
        bne dltext
        beq dlgo
dlpad:  lda #' '
        sta SHIMTEXT,y
        iny
        cpy #6
        bne dlpad
dlgo:   lda SHIMDIAL            ; the dial command marked as dialed, which the
        beq dlnone              ; shim skips and the program reads
        ora #$80
        sta SHIMDIAL
dlnone: jmp SHIM
        endif
        endif
        endif
; domodule: Load module. With no payload, the module's id and version in
; reply, or 0 and 0 with none loaded. With an offset into the module and
; bytes, the bytes stored there and an Acknowledge with the offset. With
; $FFFF alone, the module checked, and its id and version in reply, or 0 and
; 0 when it fails a check.
domodule: lda lenlo
        bne dmdata
        jmp sendmodule
dmdata: cmp #2
        bne dmstore
        lda PKTBUF
        and PKTBUF+1
        cmp #$FF
        bne dmstore
        jsr modcheck
        jmp sendmodule
dmstore: lda #0
        sta modok
        lda lenlo               ; an offset and at least one byte, inside the area
        cmp #3
        bcc dmbad
        lda PKTBUF+1
        cmp #>(MODLIMIT-MODBASE)
        bcs dmbad
        lda PKTBUF
        clc
        adc #<MODBASE
        sta ptr
        lda PKTBUF+1
        adc #>MODBASE
        sta ptr+1
        lda lenlo               ; the last byte stored must be below MODLIMIT
        sec
        sbc #3
        clc
        adc ptr
        lda ptr+1
        adc #0
        cmp #>MODLIMIT
        bcs dmbad
        ldx #2
        ldy #0
dmcopy: lda PKTBUF,x
        sta (ptr),y
        iny
        inx
        cpx lenlo
        bne dmcopy
        lda #ACK
        ldx PKTBUF
        ldy PKTBUF+1
        jsr sendack
        jmp main
dmbad:  lda #NAK
        ldx PKTBUF
        ldy PKTBUF+1
        jsr sendack
        jmp main

; modcheck: modok set when the module at MODBASE has the magic, this
; program's version, a length that fits and a CRC that matches.
modcheck: lda #0
        sta modok
        lda MODBASE
        cmp #MODMAGIC0
        bne mcdone
        lda MODBASE+1
        cmp #MODMAGIC1
        bne mcdone
        lda MODBASE+MODPROG
        cmp #<PROGVER
        bne mcdone
        lda MODBASE+MODPROG+1
        cmp #>PROGVER
        bne mcdone
        lda MODBASE+MODLEN+1
        cmp #>(MODLIMIT-MODBASE)
        bcs mcdone
        lda #<(MODBASE+MODCOUNT) ; the CRC from the count to the end
        sta ptr
        lda #>(MODBASE+MODCOUNT)
        sta ptr+1
        lda MODBASE+MODLEN
        sec
        sbc #MODCOUNT
        sta tmp
        lda MODBASE+MODLEN+1
        sbc #0
        sta tmp2
        lda #0
        sta crclo
        sta crchi
        ldy #0
mcloop: lda tmp
        ora tmp2
        beq mcend
        lda (ptr),y
        jsr crcupd
        inc ptr
        bne mcdec
        inc ptr+1
mcdec:  lda tmp
        bne mcdec2
        dec tmp2
mcdec2: dec tmp
        jmp mcloop
mcend:  lda crclo
        cmp MODBASE+MODCRC
        bne mcdone
        lda crchi
        cmp MODBASE+MODCRC+1
        bne mcdone
        lda #1
        sta modok
mcdone: rts

; modfind: the entry of the loaded module's request for envcmd into
; modjmp, with the carry clear; the carry is set when no module is
; loaded or it has no such request.
modfind: lda modok
        beq mffail
        ldx MODBASE+MODCOUNT
        beq mffail
        ldy #0
mfloop: lda MODBASE+MODTABLE,y
        cmp envcmd
        beq mffound
        iny
        iny
        iny
        dex
        bne mfloop
mffail: sec
        rts
mffound: lda MODBASE+MODTABLE+1,y
        sta modjmp+1
        lda MODBASE+MODTABLE+2,y
        sta modjmp+2
        clc
        rts

; sendmodule: the module's id and version, or 0 and 0 with none loaded.
sendmodule: ldx #0
smhdr:  lda modhdr,x
        jsr putb
        inx
        cpx #modend-modhdr
        bne smhdr
        lda #0
        sta peor
        ldx #0
        ldy #0
        lda modok
        beq smsend
        ldx MODBASE+MODID
        ldy MODBASE+MODVER
smsend: txa
        jsr putpe
        tya
        jsr putpe
        lda peor
        jsr putb
        jmp main

modhdr: .byte $C1, $02, $00, CMDMODULE, $C1 ^ $02 ^ $00 ^ CMDMODULE
modend:
; modoff: the module marked as overwritten.
modoff: lda #0
        sta modok
        rts

modok:  .byte 0                 ; 1 once a module passes modcheck
modjmp: jmp main                ; modfind sets the entry

; cancel: the operation stops where it is, and the loop starts again.
cancel: jsr motoroff
        jsr kmapoff             ; the history again, after a krunch's block map
        lda fsmode              ; a Full Send's pause ended by the PC: no prompt
        beq resync
        jsr fsclear
; resync: whatever waits for a byte ends, and the loop starts again. The motor
; and the screen stay as they are.
resync: ldx #$FF
        txs
        jmp main

        ifndef CASSETTE
; dohello: a new connection. A Full Send's session ends, and the label, the
; bars and the error row are cleared.
dohello: ldx #$FF
        txs
        jsr setgap
        lda #0
        sta op
        sta err
        sta busy
        sta pcflag
        sta barpct
        sta barpct+1
        sta barfail
        sta barfail+1
        jsr kmapoff             ; a krunch's block map
        lda fsmode
        beq hlclear
        jsr fsleave
hlclear: jsr stplain
        jsr clrlabel
        jsr showerr
        jsr pcback
        jmp main
        endif


; ---------------------------------------------------------------------------
; Operations
; ---------------------------------------------------------------------------

; Set speed: ACK at the old speed, wait until it is sent, then switch.
dospeed: lda #OPSPEED
        sta op
        jsr showop
        ifndef BUFFERED
        lda PKTBUF              ; 230,400 baud, rate 1, is a IIgs's port's
        and #$0F                ; alone. On another it gets a NAK, and the speed
        cmp #$01                ; doesn't change. A build with faults reads the
        bne spdack              ; port through the shim, which is too slow for it
        ifndef FAULTS
        bit SHIMPAS
        bvs spdack
        endif
        lda #NAK
        ldx #0
        ldy #0
        jsr sendack
        jmp main
spdack:
        endif
        lda #ACK
        ldx #0
        ldy #0
        jsr sendack
        ifdef BUFFERED
        jmp main                ; a W5100 or the cassette has no speed to set
        else
        bit SHIMPAS             ; nor a card run through its firmware, but a
        bpl spdacia             ; IIgs's port does, once the ACK is sent
        bvc spddone
        lda PKTBUF
        jsr SHIMSCC             ; rate 1 is 115,200 there, RTxC divided by 32
        ifndef FAULTS
        lda PKTBUF
        and #$0F
        cmp #$01
        bne spdshow
        lda #4                  ; the 8530's register 4: RTxC divided by 16,
spreg:  sta SCCBCMD             ; one stop bit and no parity
        lda #$44
spmode: sta SCCBCMD
        lda #0
        sta strays
spdshow:
        endif
        jsr showconn
spddone: jmp main
spdacia: ldx slotx
spdwait: lda ACIASTAT,x
        and #TDRE
        beq spdwait
        lda #12                 ; the last byte's bits on the line, at as
        jsr delayms             ; slow as 1,200 baud
        lda PKTBUF
        sta ACIACTL,x
        jsr showconn
        jmp main
        endif

; Read sectors: the requested sectors read into TRKBUF in the order they pass
; under the head, then each one's data in the order of the request, then the status.
; Sending a sector takes longer than the gap to the next, so reading and
; sending in turn would wait most of a revolution for every sector. A sector
; not read is skipped and the status has NOT FOUND. The PC then requests
; only those sectors again.
doread: jsr modoff           ; the disk buffers, and the module on them
        lda #OPREAD
        jsr begin
        bcs opdone
        jsr readtrack
rdnext: jsr showprog
        ldy index
        lda PKTBUF+3,y
        sta sector
        and #15
        tax
        lda PENDING,x
        bne rdskip
        jsr rawslot
        ifdef FAULTS
        lda #FLTDATA            ; a bit of the data flipped before it is sent
        jsr fltmatch
        bne rdsend
        ldy #0
        lda (dstp),y
        eor #$01
        sta (dstp),y
rdsend:
        endif
        jsr sendsector
rdskip: jsr pollcancel
        inc index
        lda index
        cmp count
        bne rdnext
        jsr showprog
        lda err
        beq opdone
        jsr firstpend
; The motor runs on after an operation, so the next track's read does not wait
; for it to spin up again; Idle, with nothing more to do, stops it. During a
; Full Send the error row stays clear: an empty drive's check fails with NO
; SECTOR, and the drive's row has EMPTY OR NO RECOGNIZED SECTORS for it. The
; same is true of any operation on a drive just marked that way, such as the
; PC's read of an empty drive's catalog when it connects, and of a check the PC
; reports itself.
opdone: jsr notedisk
        lda fsmode
        bne odstatus
        lda quiet
        bne odstatus
        ldx drive
        dex
        cpx #2
        bcs odshow
        lda nodisk,x
        bne odstatus
odshow: jsr showerr
odstatus: jsr sendstatus
        jmp main

; notedisk: the drive's EMPTY OR NO RECOGNIZED SECTORS, set by an operation that found no
; address field for eight revolutions in a row, which is no disk or an
; unformatted one, and cleared by one that succeeded.
notedisk: ldx drive
        dex
        cpx #2
        bcs nddone
        lda misses
        cmp #8
        bcc ndok
        lda saw13               ; 2 for a 13-sector disk, 1 for none
        beq ndnone
        lda #1
ndnone: clc
        adc #1
        sta nodisk,x
        rts
ndok:   lda err
        bne nddone
        sta nodisk,x
nddone: rts

nodisk: .byte 0, 0              ; 1 empty or unrecognized, 2 a 13-sector disk

; notes: each drive's note from the host, 0-terminated, and where each starts.
NOTELEN = 36                    ; a drive's note's characters, after D1: in 40 columns
notes:  .ds (NOTELEN + 1) * 2
noteoff: .byte 0, NOTELEN + 1
notelo: .byte <notes, <(notes + NOTELEN + 1)
notehi: .byte >notes, >(notes + NOTELEN + 1)
saw13:  .byte 0                 ; nonzero once a 13-sector address field passed
saw16:  .byte 0                 ; nonzero once a 16-sector address field passed
quiet:  .byte 0                 ; nonzero for a check the PC reports itself
wpbit:  .byte 0                 ; STATWP when begin found the disk write-protected

; Read CRCs: the requested sectors read as for Read sectors, and each one's CRC
; sent with a flag for whether it was read. A sector not read isn't an error here,
; as the host is counting them.
docrcs: jsr modoff           ; the disk buffers, and the module on them
        lda #OPREAD
        jsr begin
        ifdef FAULTS
        bcc crbegun             ; crdone is out of a branch's range
        jmp crdone
crbegun:
        else
        bcs crdone
        endif
        jsr readtrack
        lda #ERRNONE
        sta err
        lda count
        asl a
        clc
        adc count
        sta tmp
        lda #$C1
        jsr putb
        lda tmp
        jsr putb
        lda #0
        jsr putb
        lda #CMDCRCS
        jsr putb
        lda tmp
        eor #$C1 ^ CMDCRCS
        jsr putb
        lda #0
        sta peor
crnext: jsr showprog
        ldy index
        lda PKTBUF+3,y
        and #15
        sta sector
        tax
        lda PENDING,x
        bne crmiss
        jsr rawslot
        jsr sectorcrc
        ifdef FAULTS
        lda #FLTCRC
        jsr fltmatch
        bne crsend
        lda crclo
        eor #$01
        sta crclo
crsend:
        endif
        lda crclo
        jsr putpe
        lda crchi
        jsr putpe
        lda #1
        jsr putpe
        jmp cradv
crmiss: lda #0
        jsr putpe
        lda #0
        jsr putpe
        lda #0
        jsr putpe
cradv:  jsr pollcancel
        inc index
        lda index
        cmp count
        bne crnext
        lda peor
        jsr putb
        jsr showprog            ; the last sector's share, so the bar is drawn to the request's end
crdone: jmp opdone

; sectorcrc: crclo and crchi for the sector at dst and dstp, from its raw values
; as sendsector sends them.
sectorcrc: ldy #85
scaux:  lda (dst),y
        tax
        lda AUXT0,x
        sta AUXA0,y
        lda AUXT1,x
        sta AUXA1,y
        lda AUXT2,x
        sta AUXA2,y
        dey
        bpl scaux
        ldy #0
        sty crclo
        sty crchi
        lda #<AUXA0
        sta scora+1
        lda #>AUXA0
        sta scora+2
scpass: ldx #0
scdata: lda (dstp),y
        asl a
        asl a
scora:  ora AUXA0,x
        eor crchi
        stx tmp2
        tax
        lda crclo
        eor CRCHI,x
        sta crchi
        lda CRCLO,x
        sta crclo
        ldx tmp2
        iny
        beq scdone
        inx
        cpx #86
        bne scdata
        lda scora+1
        clc
        adc #86
        sta scora+1
        bcc scpass
        inc scora+2
        jmp scpass
scdone: rts

; Write sectors: for each, an Acknowledge with its number, then the host's
; Sector nibbles, checked by their CRC, with a NAK sent for another copy
; until they arrive whole. The host encodes each sector, so its nibbles go
; straight into its stream in WSLOTS, and only the fixed parts around them
; are added here; then all are written in one pass, each as its address
; field passes, and the track read back once and compared. Writing each
; sector and reading it back before asking for the next takes more than a
; revolution a sector, and encoding each here took more time than sending
; its nibbles.
dowrite: jsr modoff           ; the disk buffers, and the module on them
        lda #OPWRITE
        jsr begin
        bcs wrdone
        jsr protected
        bcs wrdone
wrnext: jsr showprog
        ldy index
        lda PKTBUF+3,y
        and #15
        sta sector
        lda #8
        sta tries
        lda #ACK
wrask:  ldx sector
        ldy track
        jsr sendack
        jsr getnibs
        bcc wrgot
        ifdef CASSETTE
        jsr drain
        endif
        dec tries
        beq wrlink
        lda #NAK
        jmp wrask
wrlink: lda #ERRLINK
        sta err
wrdone: jmp opdone
wrgot:  jsr frameslot
        inc index
        lda index
        cmp count
        bne wrnext
        jsr motoron             ; stopped by grgone if the PC was gone
        jsr writepass
        bcs wrdone
        jsr startverify
        jsr verifysecs
        jsr endverify
        jsr showprog
        jmp opdone

; Format track: 16 sectors of zeros, numbered 0 to 15 in order around the
; track, under the given volume; then the track read back, so a format that
; did not take ends with the first sector that does not read.
doformat: jsr modoff           ; the disk buffers, and the module on them
        lda PKTBUF+2
        sta volume
        jsr getgap
        lda #0
        sta PKTBUF+2            ; no sector count for begin
        lda #OPFORMAT
        jsr begin
        bcs fmtdone
        jsr protected
        bcs fmtdone
        jsr buildformat
        lda #>FSTREAM
        ldy #0
        jsr slowplay
        jsr readall
        bcs fmtdone
        lda #1
        sta count
        sta index
        jsr showprog
fmtdone: jmp opdone

; Write track: the 16 sectors, each requested by an Acknowledge, as for
; Write sectors, and encoded into ENCBUF as it arrives; then the track formatted with them,
; which writes it in one revolution, and read back and compared. Writing
; sector by sector waits for each sector to come round twice, once to write
; and once to read back.
dowtrack: jsr modoff           ; the disk buffers, and the module on them
        lda PKTBUF+2
        sta volume
        jsr getgap
        lda #0
        sta PKTBUF+2            ; no sector count for begin
        lda #OPWRITE
        jsr begin
        bcs wtdone
        jsr protected
        bcs wtdone
        lda #16
        sta count
wtnext: jsr showprog
        lda index
        sta sector
        lda #8
        sta tries
        lda #ACK
wtask:  ldx sector
        ldy track
        jsr sendack
        jsr getsector
        bcc wtgot
        ifdef CASSETTE
        jsr drain
        endif
        dec tries
        beq wtlink
        lda #NAK
        jmp wtask
wtlink: lda #ERRLINK
        sta err
wtdone: jmp opdone
wtgot:  jsr encpage
        jsr encodeto
        inc index
        lda index
        cmp count
        bne wtnext
        lda #1
        sta fdata
        jsr buildformat
        lda #0
        sta fdata
        jsr motoron             ; as in dowrite
        lda #>FSTREAM
        ldy #0
        jsr slowplay
        jsr startverify
        jsr verifytrack
        jsr endverify
        jsr showprog
        jmp opdone

; startverify and endverify: the status row reads VERIFYING while a written
; track is read back. endverify saves and restores the carry flag, which
; is verify's result.
startverify: lda #1
        sta vflag
        jmp showstatus
endverify: php
        lda #0
        sta vflag
        plp
        rts

; encpage: the page of `sector`'s groups in ENCBUF in A; its values are on
; the page after it.
encpage: lda sector
        asl a
        clc
        adc #>ENCBUF
        rts

; readall: all 16 sectors of the track read into RAWBUF. The carry is set,
; with err and sector, at the first that does not read.
readall: lda #16
        sta count
        ldx #15
ralist: txa
        sta PKTBUF+3,x
        dex
        bpl ralist
        jmp readtrack

; verifytrack: the track read back, and each sector's 6-and-2 values compared
; with those in ENCBUF. The carry is set, with err and sector, at the first
; that differs.
verifytrack: jsr readall
        bcs vtfail
        lda #0
        sta sector
vtsec:  jsr cmpslot
        bcs vtfail
        inc sector
        lda sector
        cmp #16
        bne vtsec
        dec sector              ; the status ends on the last sector, 15
        clc
        rts
vtfail: sec
        rts

; verifysecs: Write sectors' sectors read back, and each one's 6-and-2
; values compared with those in ENCBUF. The carry is set, with err and
; sector, at the first that does not read or differs.
verifysecs: jsr readtrack
        bcs vsdone
        lda #0
        sta left
vsnext: ldx left
        lda PKTBUF+3,x
        and #15
        sta sector
        jsr cmpnibs
        bcs vsdone
        inc left
        lda left
        cmp count
        bne vsnext
        clc
vsdone: rts

; cmpslot: `sector`'s raw values in RAWBUF compared with its encoding in
; ENCBUF. The carry is set, with err, when they differ.
cmpslot: jsr rawslot
        jsr encpage
        sta csaux+2
        clc
        adc #1
        sta cspri+2
        ldy #85
cscmpa: lda (dst),y
csaux:  cmp ENCBUF,y
        bne csbad
        dey
        bpl cscmpa
        ldy #0
cscmpp: lda (dstp),y
cspri:  cmp ENCBUF+256,y
        bne csbad
        iny
        bne cscmpp
        clc
        rts
csbad:  lda #ERRVERIFY
        sta err
        sec
        rts
; begin: the operation in A; drive and track from the payload, the sector
; count after them. Draw them, start the motor and seek. The carry is set
; with err when the drive is not 1 or 2. Bit 7 of the drive marks a check the
; PC reports itself, such as its read of a disk's catalog when it connects:
; the operation's error is not drawn.
begin:  sta op
        ifdef FAULTS
        lda fltpend             ; the fault armed for this operation
        sta fltact
        cmp #FLTUNREAD          ; a sector's stays armed until its sector is read
        bcs bgarmed
        lda #0
        sta fltpend
bgarmed:
        endif
        lda #ERRNONE
        sta err
        lda #0
        sta index
        ifdef CASSETTE
        sta idles
        endif
        sta misses
        sta wpbit
        sta saw13
        sta saw16
        lda PKTBUF
        and #QUIETDRIVE
        sta quiet
        lda PKTBUF
        and #$7F
        sta drive
        lda PKTBUF+1
        sta track
        lda PKTBUF+2
        sta count
        ldy count               ; the percentages after the sectors
        lda PKTBUF+3,y
        sta plo
        lda PKTBUF+4,y
        sta phi
        jsr showop
        jsr showdrive
        jsr showtrack
        lda drive
        cmp #1
        beq drvok
        cmp #2
        beq drvok
        lda #ERRDRIVE
        sta err
        sec
        rts
drvok:  ldx drive               ; the drive's FAILED, cleared by its next operation
        lda #0
        sta barfail-1,x
        jsr motoron
        jsr seek
        jsr wpsense             ; the disk's write-protect, for the Status
        lda #0
        bcc bgwp
        lda #STATWP
bgwp:   sta wpbit
        clc
        rts


; ---------------------------------------------------------------------------
; Packets
; ---------------------------------------------------------------------------

; sendready: Ready with this program's version, the shim's and the drives:
; bit 0 for drive 1, bit 1 for drive 2, and bit 2 for a language card that
; is present and free (lccheck). Then the ROM's identification bytes,
; the program's CRC as selfcrc computed it, and each slot's firmware bytes.
; READYFS in the map is set while a Full Send's screen is up, so a PC that
; connects to an Apple left on it can tell whether its screen was cleared;
; the EOR changes by the bit that changed.
READYFS = $08
sendready: lda readymap
        and #READYFS
        ldx fsmode
        beq srflip
        eor #READYFS
srflip: pha
        eor readymap
        sta readymap
        pla
        eor readychk
        sta readychk
        ldx #256-(readyend-readypkt)
srloop: lda readyend-256,x
        jsr putb
        inx
        bne srloop
        rts

readypkt: .byte $C1, $27, $00, CMDREADY, $C1 ^ $27 ^ $00 ^ CMDREADY
          .byte <PROGVER, >PROGVER, READYVER
readymap: .byte $03                ; probe and lccheck set it
readyrom: .byte 0, 0, 0, 0, 0       ; $FBB3, $FBC0, $FBBF, $FB1E, and 1 on a IIgs
readycrc: .byte 0, 0                ; selfcrc sets it, low byte first
readyslot: .ds 28                  ; $Cn01, $Cn03, $Cn05 and $Cn07 of slots 1 to 7
readychk: .byte 0
readyend:

; readid: the ROM's identification bytes into Ready, as Apple's technical
; notes list them. A IIgs and an enhanced //e have the same
; bytes; the IIgs's ID call at $FE1F clears the carry, where on a //e that address
; is an RTS. Earlier machines have other code there, so it is called only
; on an enhanced //e's bytes.
readid: lda $FBB3
        sta readyrom
        cmp #$06                ; a //e, //c or IIgs has lowercase, and in
        bne ridcaps             ; its alternate characters, inverse lowercase
        lda #$80
        sta lcase
        sta ALTCHARON
ridcaps: lda $FBC0
        sta readyrom+1
        lda $FBBF
        sta readyrom+2
        lda $FB1E
        sta readyrom+3
        lda #0
        sta readyrom+4
        lda readyrom
        cmp #$06
        bne riddone
        lda readyrom+1
        cmp #$E0
        bne riddone
        sec
        jsr $FE1F
        bcs riddone
        lda #1
        sta readyrom+4
riddone: rts

; ridsum: each slot's bytes into Ready, and Ready's EOR, once probe and lccheck
; have set readymap.
ridsum: jsr readslots
        lda #<PROGVER ^ >PROGVER ^ READYVER
        eor readymap
        ldx #34                 ; readyrom's 5 bytes, readycrc's 2 and readyslot's 28
ridnext: eor readyrom,x
        dex
        bpl ridnext
        sta readychk
        rts

; readslots: the bytes of each slot's firmware that identify a card, as a
; Disk II's $20, $00, $03, $3C, into readyslot. Reading a slot's page selects
; its $C800 ROM, so $CFFF deselects them after.
readslots: ldx #0
        lda #1
        sta ptr
        lda #$C1
        sta ptr+1
rsslot: ldy #0
rsbyte: lda (ptr),y
        sta readyslot,x
        inx
        iny
        iny
        cpy #8
        bne rsbyte
        inc ptr+1
        lda ptr+1
        cmp #$C8
        bne rsslot
        lda $CFFF
        rts

; probe: the 5.25-inch drives into readymap. Drive 1 is the //c's own drive,
; or the first on a card. A //c Plus's own drive is a 3.5-inch drive, so
; its drive 1 is probed as drive 2 is: a 5.25-inch drive on its port.
probe:  ldx diskx
        lda #0
        sta readymap
        ifndef BUFFERED
        bit fastm
        bvc prone
        lda DRIVE1,x
        jsr prdrive
        bcc prtwo
        endif
prone:  lda #$01
        sta readymap
prtwo:  lda DRIVE2,x
        jsr prdrive
        bcc prdone
        lda readymap
        ora #$02
        sta readymap
prdone: lda DRIVE1,x
        rts

; prdrive: C set when the selected drive is there. A drive at the port reads
; nibbles from a disk, and noise with none, so its data latch changes many
; times a revolution. With no drive at the //c's port the latch is $80
; throughout, as measured on a //c.
prdrive: lda MOTORON,x
        lda Q6L,x
        lda Q7L,x
        lda #50                 ; the drive's electronics, powered with the motor
        jsr delayms
        lda #0
        sta tmp                 ; 64 * 256 reads, about a quarter second
        sta pagecnt             ; the reads that differ from the one before
        lda #64
        sta tmp2
        lda Q6L,x
        sta acky                ; sendack's byte, free here: the read before
prloop: lda Q6L,x
        cmp acky
        beq prnext
        sta acky
        inc pagecnt
        lda pagecnt
        cmp #16
        bcs prfound
prnext: dec tmp
        bne prloop
        dec tmp2
        bne prloop
        lda MOTOROFF,x
        clc
        rts
prfound: lda MOTOROFF,x
        sec
        rts
; sendack: Acknowledge with the kind in A, then X and Y. The PC doesn't send a
; packet before it, so the bytes already received are stale resyncs or a Cancel.
sendack: sta tmp
        stx tmp2
        sty acky
        ifndef CASSETTE
        jsr pollcancel
        jsr pcback              ; a write's packets have a silence's end drawn here
        endif
        ldx #0
saloop: lda ackhdr,x
        jsr putb
        inx
        cpx #ackend-ackhdr
        bne saloop
        lda tmp
        jsr putb
        lda tmp2
        jsr putb
        lda acky
        jsr putb
        lda tmp
        eor tmp2
        eor acky
        jmp putb

ackhdr: .byte $C1, $03, $00, CMDACK, $C1 ^ $03 ^ $00 ^ CMDACK
ackend:

; sendstatus: Status with the operation, drive, track, progress and error.
sendstatus: ldx #0
ssloop: lda stathdr,x
        jsr putb
        inx
        cpx #statend-stathdr
        bne ssloop
        lda #0
        sta peor
        lda op
        jsr putpe
        lda saw16               ; a 16-sector field passed: not a 13-sector disk
        bne ss16z
        lda saw13
        beq ss16
        lda #STAT13
        bne ss16
ss16z:  lda #0
ss16:   ora drive
        ora wpbit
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
statend:

; sendsector: Sector data with the track, the sector, the raw sector at (dst)
; and (dstp) decoded, and its CRC. The 86 groups are first turned into three
; arrays of ready two-bit values, one per third of the sector; each byte is
; then one shift and one ORA, sent, and added to the EOR and the CRC, all
; inline, in less time than the 6551 takes to send a byte at 115,200 baud.
; A sector whose bytes are all one value, as a disk's free space mostly is,
; is sent as Sector blank instead, its value in place of its 256 bytes.
sendsector: ldy #85
ssaux:  lda (dst),y
        tax
        lda AUXT0,x
        sta AUXA0,y
        lda AUXT1,x
        sta AUXA1,y
        lda AUXT2,x
        sta AUXA2,y
        dey
        bpl ssaux
        ifdef FAULTS
        lda fltact              ; a sector sent while a fault is armed goes whole
        bne sdwhole
        endif
        jsr isfill
        bcc sdwhole
        jmp sendfill
sdwhole: ldy #0
        sty crclo
        sty crchi
        ldx #0
sdloop: lda datahdr,x
        jsr putb
        inx
        cpx #dataend-datahdr
        bne sdloop
        lda #0
        sta peor
        lda track
        jsr putpe
        lda sector
        jsr putpe
        ifdef W5100
        ifndef FAULTS
        jsr pageput
        endif
        endif
        ldy #0
        lda #<AUXA0
        sta sdora+1
        lda #>AUXA0
        sta sdora+2
sdpass: ldx #0
sddata: lda (dstp),y             ; the byte: the value << 2 | its two bits
        asl a
        asl a
sdora:  ora AUXA0,x             ; the third's array, set before each pass
        sta sbyte
        ifdef BUFFERED
ssput:  jsr putb                ; or wzput, as pageput sets it
        else
        bit SHIMPAS             ; through putb for a card run through its firmware
        bpl sdacia
        ifndef FAULTS
        bvs sdacia              ; but not a IIgs's 8530
        endif
        lda sbyte
        jsr putb
        jmp sdpdone
sdacia:
        ifdef FAULTS
        lda fltact              ; through putb while a fault is armed
        beq sdwait
        lda sbyte
        jsr putb
        jmp sdsent
        endif
sdwait: lda ACIASTAT            ; set for the port at startup
sdmask: and #TDRE               ; and the chip
        beq sdwait
        lda sbyte
sdsta:  sta ACIADATA            ; set for the port at startup
        ifdef FAULTS
sdsent:
        endif
        endif
sdpdone:
        eor peor
        sta peor
        lda sbyte
        eor crchi
        stx tmp2
        tax
        lda crclo
        eor CRCHI,x
        sta crchi
        lda CRCLO,x
        sta crclo
        ldx tmp2
        iny
        beq sddone
        inx
        cpx #86
        bne sddata
        lda sdora+1             ; the next third's array, 86 bytes on
        clc
        adc #86
        sta sdora+1
        bcc sdpass
        inc sdora+2
        jmp sdpass
sddone:
        lda crclo
        jsr putpe
        lda crchi
        jsr putpe
        lda peor
        jmp putb

datahdr: .byte $C1, $04, $01, CMDDATA, $C1 ^ $04 ^ $01 ^ CMDDATA
dataend:

; sendpage: a packet of the command in A whose payload is the sequence number
; in X, the 256 bytes at PAGEBUF and their CRC-16/XMODEM, low byte first, for
; a module's data. As in sendsector, each byte goes to the 6551 as soon as the
; chip takes it, and is added to the EOR and the CRC while the chip sends it.
; A card run through its firmware, a build that buffers its bytes and a byte
; sent while a fault is armed go through putb.
PAGELEN  = 1 + 256 + 2
sendpage: sta pgcmd
        stx pgseq
        ldx #0
pghead: lda pghdr,x
        jsr putb
        inx
        cpx #pghdrend-pghdr
        bne pghead
        lda pgcmd
        jsr putb
        lda pgcmd
        eor #$C1 ^ <PAGELEN ^ >PAGELEN
        jsr putb
        lda pgseq
        sta peor
        jsr putb
        ifdef W5100
        ifndef FAULTS
        jsr pageput
        endif
        endif
        ldy #0
        sty crclo
        sty crchi
        ifndef BUFFERED
        bit SHIMPAS             ; through putb for a card run through its firmware
        ifndef FAULTS
        bvs pgfast              ; but not a IIgs's 8530
        endif
        bmi pgslow
        ifdef FAULTS
        lda fltact              ; and while a fault is armed
        bne pgslow
        endif
pgfast: ldx PAGEBUF,y
pgwait: lda ACIASTAT            ; set for the port at startup
pgmask: and #TDRE               ; and the chip
        beq pgwait
pgsta:  stx ACIADATA            ; set for the port at startup
        txa
        jsr pgsum
        iny
        bne pgfast
        beq pgtail
        endif
pgslow: lda PAGEBUF,y
pgput:  jsr putb                ; or wzput, as pageput sets it
        lda PAGEBUF,y
        jsr pgsum
        iny
        bne pgslow
pgtail: lda crclo
        jsr putpe
        lda crchi
        jsr putpe
        lda peor
        jmp putb

; pgsum: A added to the payload's EOR and CRC. X and Y are saved.
pgsum:  pha
        eor peor
        sta peor
        pla
        jmp crcupd

pghdr:  .byte $C1, <PAGELEN, >PAGELEN
pghdrend:
pgcmd:  .byte 0
pgseq:  .byte 0

; isfill: the carry set when the sector's 256 bytes are all one value, which
; is then in A. Its six-bit values at (dstp) are all the same, and so are the
; two-bit values sendsector put in AUXA0 to AUXA2, one page for the 256
; bytes. Each check ends at the first difference, so a sector of other data
; costs a few compares.
isfill: ldy #0
        lda (dstp),y
        sta fillv
ifpri:  lda (dstp),y
        cmp fillv
        bne ifno
        iny
        bne ifpri
        lda AUXA0
ifaux:  cmp AUXA0,y
        bne ifno
        iny
        bne ifaux
        lda fillv
        asl a
        asl a
        ora AUXA0
        sec
        rts
ifno:   clc
        rts

; sendfill: Sector blank, the track, the sector and the value in A.
sendfill: sta fillv
        ldx #0
sfhdr:  lda fillhdr,x
        jsr putb
        inx
        cpx #fillend-fillhdr
        bne sfhdr
        lda #0
        sta peor
        lda track
        jsr putpe
        lda sector
        jsr putpe
        lda fillv
        jsr putpe
        lda peor
        jmp putb

fillhdr: .byte $C1, $03, $00, CMDBLANK, $C1 ^ $03 ^ $00 ^ CMDBLANK
fillend:
fillv:  .byte 0                 ; isfill and sendfill: the value

; getsector: the host's Sector data into SECBUF. The carry is set when it
; fails its CRC, and in the cassette build on a timeout. Any other packet, or
; one for another sector, is dropped.
getsector: jsr getenvt
        ifdef CASSETTE
        bcs gsfail
        cmp #CMDCANCEL
        bne gsdatacmd
        jmp cancel
gsdatacmd:
        endif
        cmp #CMDBLANK
        beq gsblank
        cmp #CMDDATA
        bne gsother
        jsr getbtq              ; track
        bcs gsfail
        jsr getbtq              ; sector
        bcs gsfail
        cmp sector
        bne gsother
        ldy #0
        ifdef W5100
        lda #<SECBUF
        sta ptr
        lda #>SECBUF
        sta ptr+1
        tya
        jsr getrun
        else
gsdata: jsr getbtq
        bcs gsfail
        sta SECBUF,y
        iny
        bne gsdata
        endif
        jsr getbtq
        bcs gsfail
        sta tmp
        jsr getbtq
        bcs gsfail
        sta tmp2
        jsr getbtq              ; the payload's EOR; the CRC checks the data
        bcs gsfail
        ldy #0
        sty crclo
        sty crchi
gscrc:  lda SECBUF,y
        jsr crcupd
        iny
        bne gscrc
        lda crclo
        cmp tmp
        bne gsfail
        lda crchi
        cmp tmp2
        bne gsfail
        clc
        rts
gsother:
        ifndef CASSETTE
        jmp getsector
        endif
gsfail: sec
        rts

; A sector of one value: its track, sector and value, then the payload's
; EOR, and SECBUF filled with the value here rather than sent.
gsblank: jsr getbtq             ; track
        bcs gsfail
        jsr getbtq              ; sector
        bcs gsfail
        cmp sector
        bne gsother
        jsr getbtq              ; the value
        bcs gsfail
        sta fillv
        jsr getbtq              ; the payload's EOR
        bcs gsfail
        lda fillv
        ldy #0
gsfill: sta SECBUF,y
        iny
        bne gsfill
        clc
        rts

        ifdef CASSETTE
; getenvt: an envelope, with a timeout. A and envcmd are the command and
; lenlo and lenhi the payload length, with the carry clear; the carry is set
; on a timeout or a bad check. The host sends a packet in one piece, so after
; its first byte the rest come at once: a byte other than the start is the
; rest of a packet whose start was lost on the line, and the line going quiet
; after it ends the wait at once rather than after the whole timeout.
getenvt: jsr getbt
        bcs gefail
geskip: cmp #$C1
        beq gestart
        jsr getbtq
        bcs gefail
        jmp geskip
        else
; getenvt: an envelope, however long it takes to arrive. A and envcmd are the
; command and lenlo and lenhi the payload length, with the carry clear. Bytes
; that aren't an envelope with a good check are dropped. A Hello is taken here,
; as a new connection can start at any wait for a packet.
getenvt: lda #0
        sta inpkt
        sta beat
geskip: jsr getbt
        cmp #$C1
        ifndef GSFAST
        bne geskip
        else
        beq gefound
        jsr stray
        jmp geskip
gefound:
        endif
        sta inpkt
        endif
gestart: sta tmp
        jsr getbtq
        bcs gefail
        sta lenlo
        eor tmp
        sta tmp
        jsr getbtq
        bcs gefail
        sta lenhi
        eor tmp
        sta tmp
        jsr getbtq
        bcs gefail
        sta envcmd
        eor tmp
        sta tmp
        jsr getbtq
        bcs gefail
        cmp tmp
        ifdef CASSETTE
        bne gefail
        lda envcmd
        clc
        rts
gefail: sec
        rts

; drain: the bytes still arriving dropped, until a tenth of a second passes
; with none. A damaged packet is found partway through, with the rest of it
; still on the line; a NAK sent then has the host send the packet again
; behind that rest, which is then read as the new packet's start, and so on
; for every try.
drain:  jsr getbtq
        bcc drain
        rts
        else
        bne getenvt
        ifdef GSFAST
        lda #0
        sta strays
        endif
        lda envcmd
        cmp #CMDHELLO
        bne gefail
        jmp dohello
gefail: clc
        rts
        endif

; getpayload: a command's payload, at most 255 bytes, into PKTBUF, and its
; EOR. The carry is set on a bad EOR or a longer payload, and in the cassette
; build on a timeout.
getpayload: lda lenhi
        bne gpfail
        lda lenlo
        beq gpdone
        ldy #0
        sty peor
gploop: jsr getbtq
        bcs gpfail
        sta PKTBUF,y
        eor peor
        sta peor
        iny
        cpy lenlo
        bne gploop
        jsr getbtq
        bcs gpfail
        cmp peor
        bne gpfail
gpdone: clc
        rts
gpfail: sec
        rts

; pollcancel: the bytes received so far. A Cancel ends the operation, and with
; none it is dropped, as is any other byte: a resync here is for a reply that
; follows. A Cancel to the cassette build is a packet, read with the others.
pollcancel:
        ifndef CASSETTE
        jsr pollbyte
        bcc pcdone
        cmp #$DF
        bne pollcancel
        lda op
        beq pollcancel
        jmp cancel
        endif
pcdone: rts

; putpe: putb, adding A into peor.
putpe:  pha
        eor peor
        sta peor
        pla
        jmp putb

; crcupd: CRC-16/XMODEM of A into crclo and crchi, by the table. Y is saved and restored.
crcupd: sty savex
        eor crchi
        tay
        lda crclo
        eor CRCHI,y
        sta crchi
        lda CRCLO,y
        sta crclo
        ldy savex
        rts

; selfcrc: the CRC-16/XMODEM of the program as loaded, $0800 up to progend,
; into readycrc, for the host to compare with the image it sent. If a byte
; differs, as from a failing RAM chip, the host loads the program again. It
; runs before entry stores into the program's code, and takes about a third
; of a second.
selfcrc: ldy #0
        sty crclo
        sty crchi
        sty ptr
        lda #$08
        sta ptr+1
slfloop: lda (ptr),y
        eor crchi
        tax
        lda crclo
        eor CRCHI,x
        sta crchi
        lda CRCLO,x
        sta crclo
        iny
        bne slfend
        inc ptr+1
slfend: cpy #<progend
        bne slfloop
        ldx ptr+1
        cpx #>progend
        bne slfloop
        lda crclo
        sta readycrc
        lda crchi
        sta readycrc+1
        rts

        ifdef NETWORK
; pollbyte: a byte of the last datagram's payload, or with none left, the
; card checked once for the next datagram. The byte is in A with the carry
; set; the carry is clear with none. X and Y are changed.
pollbyte: lda rxn
        ora rxn+1
        bne gbtake
        jsr SHIMRECV            ; with A at 0, one check
        bcs gbnone
        jsr gbload
        lda rxn                 ; a datagram with no payload is passed over
        ora rxn+1
        beq gbnone
gbtake:
gbld:   lda RXDATA
        inc gbld+1
        bne gbcount
        inc gbld+2
gbcount: pha
        lda rxn
        bne gbdec
        dec rxn+1
gbdec:  dec rxn
        pla
        sec
        rts
gbnone: clc
        rts

; gbload: rxn and gbld set for the datagram the shim received.
gbload: lda SHIMRXLEN
        sta rxn
        lda SHIMRXLEN+1
        sta rxn+1
        lda #<RXDATA
        sta gbld+1
        lda #>RXDATA
        sta gbld+2
        rts

; putraw: A after the bytes put, sent with the next wait for a byte, or at
; once when LINKMAX bytes are waiting. A, X and Y are saved and restored.
putraw: stx savex
        sty wsavy
prst:   sta TXDATA
        inc prst+1
        bne prcount
        inc prst+2
prcount: inc txn
        bne prfull
        inc txn+1
prfull: pha
        lda txn+1
        cmp #>LINKMAX
        bcc prback
        jsr flush
prback: pla
        ldx savex
        ldy wsavy
        rts

; flush: the bytes put, sent to the PC as a datagram.
flush:  lda txn
        ora txn+1
        beq fldone
        ldx txn
        ldy txn+1
        jsr SHIMSEND
        lda #0
        sta txn
        sta txn+1
        lda #<TXDATA
        sta prst+1
        lda #>TXDATA
        sta prst+2
fldone: rts

        else
        ifdef CASSETTE
; getbt: a byte of the burst in RXBUF, or with none left, the bytes put sent
; as a burst and the next burst received, waiting tmolen seconds for its tone.
; The carry is set on a timeout or a damaged burst. X and Y are saved and
; restored. getbtq waits a second for a burst, for a byte inside a packet
; that came in more than one.
getbt:  stx savex
        sty wsavy
        lda rxn
        ora rxn+1
        bne gbtake
        jsr flush
        lda tmolen
gbrecv: jsr crecv
        bcs gbnone
gbtake: ldy #0
        lda (rxptr),y
        inc rxptr
        bne gbcount
        inc rxptr+1
gbcount: pha
        lda rxn
        bne gbdec
        dec rxn+1
gbdec:  dec rxn
        pla
        ldx savex
        ldy wsavy
        clc
        rts
gbnone: ldx savex
        ldy wsavy
        sec
        rts
getbtq: stx savex
        sty wsavy
        lda rxn
        ora rxn+1
        bne gbtake
        lda #1
        bne gbrecv              ; always

; putraw: A into TXBUF, sent with the next wait for a byte, or at once when
; TXBUF is full. A, X and Y are saved and restored.
putraw: stx savex
        sty wsavy
        pha
        lda #<TXBUF
        clc
        adc txn
        sta cptr
        lda #>TXBUF
        adc txn+1
        sta cptr+1
        pla
        pha
        ldy #0
        sta (cptr),y
        inc txn
        bne txfull
        inc txn+1
txfull: lda txn+1
        cmp #>(TXEND-TXBUF)
        bcc txdone
        jsr flush
txdone: pla
        ldx savex
        ldy wsavy
        rts

; flush: TXBUF's bytes as a burst: the tone, a 0 as its mark, the count and
; its complement, the bytes, and a 0 after them so the last bit ends at an
; edge another follows. Every path from one toggle of the output to the next
; is counted, so a cycle is the same length wherever it falls.
flush:  lda txn
        ora txn+1
        bne flsend
        rts
flsend: ldy #TONES
fltone: ldx #TONEX
        jsr chalf
        dey
        bne fltone
        clc
        jsr cbit
        lda txn
        jsr csbyte
        lda txn+1
        jsr csbyte
        lda txn
        eor #$FF
        jsr csbyte
        lda txn+1
        eor #$FF
        jsr csbyte
        lda #<TXBUF
        sta cptr
        lda #>TXBUF
        sta cptr+1
flbyte: ldy #0
        lda (cptr),y
        jsr csbyte
        inc cptr
        bne flcount
        inc cptr+1
flcount: lda txn
        bne fldec
        dec txn+1
fldec:  dec txn
        lda txn
        ora txn+1
        bne flbyte
        clc
        jmp cbit

; csbyte: A's bits, most significant first.
csbyte: sta cbyte
        lda #8
        sta cbits
csbit:  asl cbyte
        jsr cbit
        dec cbits
        bne csbit
        rts

; cbit: the bit in C as one cycle of two halves.
cbit:   ldx #ZEROX
        bcc cbgo
        ldx #ONEX
cbgo:   stx chx
        jsr chalf
        ldx chx
        jsr chalf
        rts

; chalf: the output toggled, then X rounds of 5 cycles.
chalf:  bit CASOUT
chwait: dex
        bne chwait
        rts

; crecv: a burst into RXBUF, rxptr at its start and rxn its count, waiting
; A seconds for its tone. Once 16 halves of tone are counted, the wait lasts to
; the burst's end, so a tone longer than the wait isn't cut off. The carry is
; set on a timeout or a damaged burst.
crecv:  tax
        lda #0
        sta climit
        sta climit+1
        sta tmo
        sta tmo+1
        sta tmo+2
        sta ctones
crsecs: lda climit
        clc
        adc #<CRSECOND
        sta climit
        lda climit+1
        adc #>CRSECOND
        sta climit+1
        dex
        bne crsecs
        lda CASIN
        sta clast
crhunt: ldx #3
        jsr cedge
        php
        txa
        clc
        adc tmo
        sta tmo
        bcc crclock
        inc tmo+1
        bne crclock
        inc tmo+2
crclock: lda ctones             ; no timeout once a tone is under way
        cmp #16
        bcs crlive
        lda tmo+2              ; tmo+1 and tmo+2 against the limit
        cmp climit+1
        bcc crlive
        bne crtime
        lda tmo+1
        cmp climit
        bcs crtime
crlive: plp
        bcs crreset             ; no edge for 3.5 ms
        cpx #CRTLO
        bcc crshort
        cpx #CRTHI
        bcs crreset
        inc ctones
        bne crhunt
        dec ctones
        jmp crhunt
crtime: plp
        sec
        rts
crreset: lda #0
        sta ctones
        jmp crhunt
crshort: cpx #CRMARK            ; the mark's first half, after enough tone
        bcs crreset
        lda ctones
        cmp #16
        bcc crreset
        jsr cedge               ; and its second, counted on from the first
        bcs crreset
        cpx #CRBIT
        bcs crreset
        jsr crbyte              ; the count and its complement
        bcs crbad
        sta clen
        jsr crbyte
        bcs crbad
        sta clen+1
        jsr crbyte
        bcs crbad
        eor clen
        cmp #$FF
        bne crbad
        jsr crbyte
        bcs crbad
        eor clen+1
        cmp #$FF
        bne crbad
        lda #<RXBUF
        sta cptr
        sta rxptr
        lda #>RXBUF
        sta cptr+1
        sta rxptr+1
        lda clen
        sta rxn
        ora clen+1
        beq crbad
        lda clen+1
        sta rxn+1
        cmp #>(RXEND-RXBUF)
        bcc crdata
        bne crbad
        lda clen
        bne crbad
crdata: jsr crbyte
        bcs crbad
        ldy #0
        sta (cptr),y
        inc cptr
        bne crcount
        inc cptr+1
crcount: lda clen
        bne crdec
        dec clen+1
crdec:  dec clen
        lda clen
        ora clen+1
        bne crdata
        clc
        rts
crbad:  lda #0
        sta rxn
        sta rxn+1
        sec
        rts

; crbyte: a byte in A, each bit a full cycle counted from CRPRE rounds. The
; carry is set for a cycle too long, or no edge.
crbyte: lda #8
        sta cbits
crbit:  ldx #CRPRE
        jsr cedge
        bcs crbyfail
        jsr cedge
        bcs crbyfail
        cpx #CRCYC
        bcs crbyfail
        cpx #CRBIT
        rol cbyte
        dec cbits
        bne crbit
        lda cbyte
        clc
crbyfail: rts

; cedge: the input watched until its level changes, X counting the rounds of
; 14 cycles. The carry is set when X counts to 255 first, about 3.5 ms.
cedge:  inx
        beq cewrap
        lda CASIN
        eor clast
        bpl cedge
        eor clast
        sta clast
        clc
        rts
cewrap: dex
        sec
        rts

chx:    .byte 0                 ; cbit: the half's rounds
ctones: .byte 0                 ; crecv: tone halves in a row
climit: .word 0                 ; and its limit, in units of 256 rounds

        else
        ifdef W5100
; pollbyte: a byte from the W5100, in A with the carry set, or the carry clear
; with none received. X and Y are changed.
pollbyte: lda rxn
        ora rxn+1
        bne gbread
        ldy #SKRXRSR
        jsr wzsock
        lda WZDATA,x
        sta rxn+1
        lda WZDATA,x
        sta rxn
        ora rxn+1
        bne gbread
        clc
        rts
gbread: jsr rxpoint
        lda WZDATA,x
        sta wbyte
        inc rxrd
        bne gbnext
        inc rxrd+1
gbnext: lda rxn
        bne gbcount
        dec rxn+1
gbcount: dec rxn
        lda rxn
        ora rxn+1
        bne gbgot
        jsr rxdone
gbgot:  lda wbyte
        sec
        rts

; rxpoint: the pointer at the next byte received, at $6000 + (Sn_RX_RD &
; $1FFF). X is slotx.
rxpoint: lda rxrd+1
        and #$1F
        ora #RXMEM
        ldy rxrd
        jmp wzptr

; getrun: the PC's bytes into the page at ptr, from offset Y up to the one in
; A, or to the page's end for 0. Y is A's offset after, and X is changed. The
; pointer is set once for the bytes received on a page of the chip's memory,
; 255 at most, and an escaped byte is put back as it was here. getbtq has
; the wait for bytes, any other reserved byte, and an escape whose second
; byte isn't in the run. tmp and tmp2 are changed.
getrun: sta guend+1
gunext: sty wsavy
        lda rxn
        ora rxn+1
        beq guone
        lda rxrd                ; one less than the bytes to the page's end
        bne gupage
        lda #1
gupage: eor #$FF
        ldx rxn+1
        bne guwant
        cmp rxn                 ; or received
        bcc guwant
        lda rxn
        sbc #1
guwant: sta tmp
        lda guend+1             ; or left to store
        clc
        sbc wsavy
        cmp tmp
        bcs guset
        sta tmp
guset:  inc tmp
        jsr rxpoint
        ldx tmp
        ldy wsavy
guload: lda WZDATA              ; its address, and guesc's, set at startup
        cmp #$DC
        bcs guhigh
guput:  sta (ptr),y
        iny
        dex
        bne guload
        beq gucount             ; always
guhigh: cmp #$E0
        bcs guput
        cmp #$DC
        bne gucount
        dex
        beq gulast
guesc:  lda WZDATA
        eor #$20
        bne guput               ; always
gulast: inx
gucount: stx tmp2               ; the bytes of the run not used
        sty wsavy
        lda tmp
        sec
        sbc tmp2
        sta tmp
        clc
        adc rxrd
        sta rxrd
        bcc guless
        inc rxrd+1
guless: lda rxn
        sec
        sbc tmp
        sta rxn
        bcs guleft
        dec rxn+1
guleft: ora rxn+1
        bne gumore
        jsr rxdone
gumore: ldy wsavy
        lda tmp2
        beq guend
guone:  jsr getbtq
        sta (ptr),y
        iny
guend:  cpy #0                  ; A's offset
        beq guret
        jmp gunext
guret:  rts

; wzcheck: a socket that has stopped listening, as when the PC disconnects,
; listens again, and one that listens sends the announcement.
wzcheck: jsr wzstat
        cmp #STESTAB
        beq wzcdone
        cmp #STSYNRCV
        beq wzcdone
        cmp #STLISTEN
        beq wzcann
        jsr wzlisten
wzcann: jmp announce
wzcdone: rts

; putraw: A into the chip's transmit memory, sent with the next wait for a
; byte, or once 128 bytes are waiting. A, X and Y are saved and restored.
putraw: stx savex
        sty wsavy
        sta wbyte
        lda txwr+1              ; at $4000 + (Sn_TX_WR & $0FFF)
        and #$0F
        ora #TXMEM
        ldy txwr
        jsr wzptr
        lda wbyte
        jsr wzput
        inc txwr
        bne pbcount
        inc txwr+1
pbcount: inc txn
        bpl pbdone
        jsr flush
pbdone: lda wbyte
        ldx savex
        ldy wsavy
        rts

        ifndef FAULTS
; pageput: how sendsector and sendpage put a packet's 256 bytes. Each goes to
; the data port, with the pointer set once here, and the packet is sent
; with the three bytes after them. Where the 256 would wrap the ring they go
; through putb.
pageput: lda txwr+1
        and #$0F
        cmp #$0F
        bcs ppslow
        ora #TXMEM
        ldy txwr
        jsr wzptr
        inc txwr+1
        lda #128-3
        sta txn
        lda #<wzput
        ldy #>wzput
        bne ppset               ; always
ppslow: lda #<putb
        ldy #>putb
ppset:  sta ssput+1
        sty ssput+2
        sta pgput+1
        sty pgput+2
        rts
        endif

; flush: the bytes put, sent, once the chip has sent them all; with no PC
; they are dropped.
flush:  lda txn
        beq fldone
        jsr wzstat
        cmp #STESTAB
        bne fldrop
        ldy #SKTXWR
        jsr wzsock
        lda txwr+1
        jsr wzput
        lda txwr
        jsr wzput
        lda #CMSEND
        jsr wzcmd
flwait: ldy #SKIR
        jsr wzsock
        lda WZDATA,x
        and #IRSENDOK
        bne flsent
        jsr wzstat
        cmp #STESTAB
        beq flwait
        bne fldrop
flsent: ldy #SKIR
        jsr wzsock
        lda #IRSENDOK
        jsr wzput
        lda #0
        sta txn
fldone: rts
fldrop: jmp wzsync

; announce: while socket 0 listens, CASSOLINK, the version, the address, the
; port and the MAC address, from socket 1 to UDP port 6510 everywhere, as the
; universal disk's first stage sends them. Casso Explorer finds the Apple
; again after the PC disconnects or restarts. Only the universal disk opens
; socket 1 for UDP, so no announcement is sent from an Apple booted from
; another disk.
announce: lda #ANNREG
        ldy #SKSR
        jsr wzptr
        lda WZDATA,x
        cmp #STUDP
        bne andone
        lda #ANNREG
        ldy #SKTXWR
        jsr wzptr
        lda WZDATA,x
        sta annwr+1
        lda WZDATA,x
        sta annwr
        ldx #0
antag:  lda anntag,x
        jsr anput
        inx
        cpx #annend-anntag
        bne antag
        ldx #0
anaddr: lda SHIMADDR,x
        jsr anput
        inx
        cpx #4
        bne anaddr
        lda SHIMPORT
        jsr anput
        lda SHIMPORT+1
        jsr anput
        ldx #0
anmac:  lda SHIMMAC,x
        jsr anput
        inx
        cpx #6
        bne anmac
        lda #ANNREG
        ldy #SKTXWR
        jsr wzptr
        lda annwr+1
        jsr wzput
        lda annwr
        jsr wzput
        lda #ANNREG
        ldy #SKCR
        jsr wzptr
        lda #CMSEND
        jsr wzput
anwait: lda #ANNREG
        ldy #SKIR
        jsr wzptr
        lda WZDATA,x
        and #IRSENT
        beq anwait
        lda #ANNREG
        ldy #SKIR
        jsr wzptr
        lda #IRSENT
        jsr wzput
andone: rts

; anput: A into socket 1's transmit memory, at $5000 + (annwr & $0FFF), and
; annwr advanced. X is restored.
anput:  stx anx
        pha
        lda annwr+1
        and #$0F
        ora #ANNTX
        ldy annwr
        jsr wzptr
        pla
        jsr wzput
        inc annwr
        bne anpdone
        inc annwr+1
anpdone: ldx anx
        rts

annwr:  .byte 0, 0              ; announce: socket 1's Sn_TX_WR
anx:    .byte 0                 ; anput: X
anntag: .text "CASSOLINK"
        .byte 1
annend:

; rxdone: the bytes read given back to the chip, Sn_RX_RD and RECV.
rxdone: ldy #SKRXRD
        jsr wzsock
        lda rxrd+1
        jsr wzput
        lda rxrd
        jsr wzput
        lda #CMRECV
        jmp wzcmd

; wzlisten: socket 0 closed, opened for TCP on the shim's port, and
; listening.
wzlisten: lda #CMCLOSE
        jsr wzcmd
        ldy #SKMR
        jsr wzsock
        lda #$01                ; TCP
        jsr wzput
        ldy #SKPORT
        jsr wzsock
        lda SHIMPORT
        jsr wzput
        lda SHIMPORT+1
        jsr wzput
        lda #CMOPEN
        jsr wzcmd
        lda #CMLISTEN
        jsr wzcmd

; wzsync: where the chip's pointers are, with nothing read or put.
wzsync: ldy #SKTXWR
        jsr wzsock
        lda WZDATA,x
        sta txwr+1
        lda WZDATA,x
        sta txwr
        ldy #SKRXRD
        jsr wzsock
        lda WZDATA,x
        sta rxrd+1
        lda WZDATA,x
        sta rxrd
        lda #0
        sta rxn
        sta rxn+1
        sta txn
        rts

; wzcmd: the command in A to socket 0, and the wait until the chip takes it.
wzcmd:  pha
        ldy #SKCR
        jsr wzsock
        pla
        jsr wzput
wcwait: ldy #SKCR
        jsr wzsock
        lda WZDATA,x
        bne wcwait
        rts

; wzstat: socket 0's state in A.
wzstat: ldy #SKSR
        jsr wzsock
        lda WZDATA,x
        rts

; wzsock: the pointer at socket 0's register Y. X is slotx.
wzsock: lda #SKREG

; wzptr: the pointer at A (high) and Y (low). X is slotx.
wzptr:  ldx slotx
        sta WZHI,x
        tya
        sta WZLO,x
        rts

; wzput: A at the pointer, which then advances; the entry sets the address.
wzput:  sta WZDATA
        rts

        else
; pollbyte: a byte received, in A with the carry set, or the carry clear with
; none. X and Y are changed. A IIgs's port is read through the shim here.
pollbyte: bit SHIMPAS
        bpl pbacia
        lda #1                  ; input ready
        jsr SHIMPSTAT
        bcc pbnone
        jsr SHIMPREAD
        sec
        rts
pbacia: ldx slotx
        lda ACIASTAT,x
        and #RDRF
        beq pbnone
        lda ACIADATA,x
        sec
        rts
pbnone: clc
        rts

; gscc: getbt on a IIgs's port, its 8530 read directly: the firmware calls
; take about 130 cycles a byte at 1 MHz, and a byte comes every 89 at 115,200
; baud. The reads are absolute, set for the port at entry. A build with
; faults has no room for them, and reads a IIgs's port through the shim,
; which is fast enough at 19,200 baud or slower.
        ifndef FAULTS
gscc:
gzstat: lda SCCBCMD
        lsr a                   ; register 0, bit 0: a byte received
        bcs gzdata
        inc tmo
        bne gscc
        jsr gbround
        jmp gscc
gzdata: lda SCCBDATA
        jmp gbgot
        endif

        ifdef GSFAST
; stray: a byte that isn't a packet's start. The PC sends at 115,200 baud after
; it starts again or 230,400 fails, and a byte read at twice its speed is
; never $C1 or a reserved byte: its bit 0 is the rest of the start bit, and
; each bit after it is read twice, so bits 1 and 2 are the same, and so are bits
; 5 and 6. After three groups of such bytes with a pause ahead of each, and no
; packet, the port goes back to 115,200.
stray:  lda waited
        beq sydone
        inc strays
        lda strays
        cmp #3
        bcc sydone

; spdown: a IIgs's port from 230,400 baud back to 115,200; nothing at another
; speed. A, X, and Y are changed.
spdown: lda SHIMSPEED
        and #$0F
        cmp #$01
        bne sydone
        eor SHIMSPEED
        jsr SHIMSCC
        jmp showconn
sydone: rts

strays: .byte 0                 ; the groups since the last packet
        endif

; gbpas: getbt through the card's firmware.
gbpas:  sty pasavy
gpwait: lda #1                  ; input ready
        jsr SHIMPSTAT
        bcs gpgot
        lda tmo
        adc #PASPOLLS
        sta tmo
        bcc gpwait
        jsr gbround
        jmp gpwait
gpgot:  jsr SHIMPREAD
        ldy pasavy
        jmp gbgot

; getbt: the next byte of a packet, waited for as long as it takes. The PC's
; reserved bytes are handled here: an escaped byte is put back as it was, a
; heartbeat is counted, and a resync or a Cancel ends the wait and what it is
; for. The carry is clear, X and Y are saved and restored, and getbtq is the
; same routine, as a timeout is the cassette build's alone. At 115,200 baud a
; byte comes every 89 cycles at 1 MHz, so the way to a byte already received
; is short.
getbt:
getbtq: stx savex
        ldx #0
        stx tmo
        stx waited
        bit SHIMPAS
        ifndef FAULTS
        bvs gscc
        endif
        bmi gbpas
gbslot: ldx slotx
gbwait: lda ACIASTAT,x
        and #RDRF
        bne gbread
        inc tmo
        bne gbwait
        jsr gbround
        jmp gbslot
gbread: lda ACIADATA,x
gbgot:  ldx savex
        cmp #$DC
        bcc gbdone
        cmp #$E0
        bcc gbres
        clc
gbdone: rts

; putraw: a byte through the 6551. X and Y are saved and restored. The store
; is absolute, set for the port at startup: an indexed store reads its
; address first, and a read of the 6551's data register clears its receive
; flag.
;
; A byte that can't be sent in about a second and a half is dropped, as is
; every byte after it until the transmitter empties again. With the PC's
; port closed, its adapter's CTS line is false and the 6551 sends nothing, so
; without the limit the program would wait here forever, and never count
; the PC's silence or read the keyboard. tmo is free here: getbt sets it.
putraw: stx savex
        bit SHIMPAS
        bmi pwpas
        ldx slotx
        pha
        lda #0
        sta tmo
        sta tmo+1
pbwait: lda ACIASTAT,x
        and #TDRE
        bne pwsend
        lda txstuck
        bne pwdrop
        inc tmo
        bne pbwait
        inc tmo+1
        bne pbwait              ; 65,536 rounds of 22 cycles
        inc txstuck
pwdrop: pla
        ldx savex
        rts
pwsend: lda #0
        sta txstuck
        pla
pbsta:  sta ACIADATA
        ldx savex
        rts

txstuck: .byte 0                ; a byte was dropped, and the 6551 hasn't sent since

; pwpas: putraw through the card's firmware, or on a IIgs's port, to its 8530
; directly, as gscc reads it.
pwpas:
        ifndef FAULTS
        bvc pwcard
        pha
pzstat: lda SCCBCMD
        and #SCCTBE
        beq pzstat
        pla
pzdata: sta SCCBDATA
        rts
pwcard:
        endif
        sty pasavy
        pha
pwwait: lda #0                  ; ready for output
        jsr SHIMPSTAT
        bcc pwwait
        pla
        pha
        jsr SHIMPWRITE
        pla
        ldy pasavy
        ldx savex
        rts

pasavy: .byte 0                 ; Y across a firmware call
        endif
        endif
        endif

        ifndef CASSETTE
        ifdef BUFFERED
; getbt: the next byte of a packet, waited for as long as it takes, with the
; bytes put sent first. The PC's reserved bytes are handled here: an escaped
; byte is put back as it was, a heartbeat is counted, and a resync or a Cancel
; ends the wait and what it is for. The carry is clear, X and Y are saved and
; restored, and getbtq is the same routine, as a timeout is the cassette
; build's alone.
getbt:
getbtq: stx savex
        sty wsavy
        lda #0
        sta tmo
        sta waited
        lda rxn
        ora rxn+1
        bne gbwait
        jsr flush
gbwait: jsr pollbyte
        bcs gbhave
        ifdef NETWORK
        lda tmo
        adc #PASPOLLS
        sta tmo
        bcc gbwait
        else
        inc tmo
        bne gbwait
        endif
        jsr gbround
        jmp gbwait
gbhave: ldx savex
        ldy wsavy
        cmp #$DC
        bcc gbdone
        cmp #$E0
        bcc gbres
        clc
gbdone: rts
        endif

; gbres: a reserved byte, with X and Y as getbt was given them. A heartbeat
; counts the motor's run-on in the wait at main, unless the PC is at work,
; and ends a gap; the first of a wait starts one. A heartbeat that was
; received before getbt looked for it is not used, as part of its time was
; not counted. This work ends before the byte after a heartbeat is lost, at
; 115,200 baud and 1 MHz.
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
        clc
        rts
gbbeat: lda beat
        beq gbfirst
        lda waited
        beq gbrun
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
gbrun:  lda op
        ora inpkt
        ora busy
        bne gbagain
        lda idles
        beq gbagain
        dec idles
        bne gbagain
        jsr motoroff
gbagain: jmp getbt

; setgap: the measure's starting value, 50 ms on the fastest Apple. Too long
; is safe, as silence is then found late; too short would report a PC gone
; that isn't.
setgap: lda #<(FLOOR * FASTEST)
        sta gap
        lda #>(FLOOR * FASTEST)
        sta gap+1
        rts

; gbround: a round of 256 polls with no byte. The first of a wait clears the
; counts, and with a silent PC it follows a byte, so the PC is back. The rest
; of a packet can follow that byte at any time, and the row for the PC takes
; longer to draw than a byte to arrive, so pcback draws it later. X and Y
; are saved unless a key is sent, which happens where getbt's caller needs
; neither.
;
; The 6551 stores one byte, and at 115,200 baud and 1 MHz the next replaces it
; 88 cycles later. So with the 6551 read directly, the work is in parts of
; about 50 cycles, and a byte received by the end of one ends the round. X is
; slotx then.
gbround: lda waited
        bne grcount
        sta el+1
        sta periods
        sta quietn+1
        lda #1
        sta el
        sta quietn
        sta waited
        lda pcflag
        cmp #PCSILENT
        bcc grquiet
        dec pcflag              ; from PCENDED to PCSILENT when no byte came
grquiet: rts
grcount: inc quietn
        bne grgap
        inc quietn+1
        bne grgap
        dec quietn+1            ; the most it counts
grgap:  inc el
        bne grcmp
        inc el+1
grcmp:
        ifndef BUFFERED
        lda SHIMPAS
        bne grtest
        lda ACIASTAT,x
        and #RDRF
        bne grback
grtest:
        endif
        lda el
        cmp gap
        bne grkey
        lda el+1
        cmp gap+1
        bne grkey
        lda #0
        sta el
        sta el+1
        inc periods
        lda periods
        cmp #SILENT
        beq grsilent
        cmp #GONE
        beq grgone
        ifndef BUFFERED
        lda SHIMPAS
        bne grkey
        lda ACIASTAT,x
        and #RDRF
        bne grback
        endif
grkey:
        ifdef W5100
        lda quietn              ; the socket checked about each second
        and #$3F
        bne grkeys
        jsr wzcheck
grkeys:
        endif
        lda op                  ; the keys, in the wait at main alone, apart
        ora inpkt               ; from Escape with a silent PC
        bne gresc
        lda $C000
        bpl grback
        ldx fsmode
        bne grfull
        cmp #$9B                ; Escape ends CassoLink
        bne grsend
        sta $C010
        jmp exitlink
grfull: ldx beat                ; after a heartbeat alone, as a request comes
        beq gresc               ; soon after Ready
grfkey: and #$DF                ; V turns a Full Send's verification on or off,
        cmp #$D6                ; and Q ends it
        beq grkeyed
        cmp #$D1
        beq grkeyed
gresc:  lda $C000
        cmp #$9B
        bne grback
        lda pcflag
        cmp #PCSILENT
        bcc grback
        jmp escape
grback: rts
grsend: and #$DF                ; F requests a Full Send
        cmp #$C6
        bne grback
grkeyed: sta $C010
        jsr sendkey
        ifdef BUFFERED
        jmp flush
        else
        rts
        endif

; grsilent: the PC silent. The row for the PC has it until pcback. With no
; packet received yet the row reads that the program waits for one. In the
; middle of a packet, whose rest can arrive while the row is drawn, it is drawn
; only once the packet is dropped.
grsilent: lda pcflag
        beq grback
        cmp #PCSILENT
        bcs grback
        lda #PCSILENT
        sta pcflag
        lda #0
        sta pclost
        bit inpkt
        bpl grdraw
        rts

; grgone: the PC gone. The motor stops, and the history has it once, or a Full
; Send's screen. The label and the bars stay, and so does the wait; but a
; packet cut off here has no resync coming, so it is dropped, and Ready
; follows.
grgone: lda pclost
        bne grdrop
        inc pclost
        jsr grdraw
grdrop: lda inpkt
        beq grback
grend:  lda pcflag
        beq grready
        lda #PCENDED
        sta pcflag
        jsr showpc
grready: jmp resync

; escape: Escape with a silent PC: the operation ends, or a Full Send, and the
; standard screen is drawn.
escape: sta $C010
        jsr motoroff
        jsr kmapoff
        lda fsmode
        beq grend
        jsr fsleave
        jmp grend

; grdraw: the row for the PC drawn, or with the PC gone, what grlost does. X, Y,
; and the zero page both use are saved, for getbt's callers and sendack.
grdraw: txa
        pha
        tya
        pha
        ldx #grzpend-grzp-1
gdsave: ldy grzp,x
        lda $0000,y
        pha
        dex
        bpl gdsave
        lda pclost
        bne gdlost
        jsr showpc
        jmp gdback
gdlost: jsr grlost
gdback: ldx #0
gdload: ldy grzp,x
        pla
        sta $0000,y
        inx
        cpx #grzpend-grzp
        bne gdload
        pla
        tay
        pla
        tax
        rts
grzp:   .byte ptr, ptr+1, scr, scr+1, tmp, tmp2
grzpend:

; grlost: the motor off, and the line for a lost link. While a Full Send or a
; krunch's block map is on the history's rows, the line is drawn once they are
; the history again. A Full Send's screen has its end instead of a pause's
; prompt.
grlost: jsr motoroff
        ifdef GSFAST
        jsr spdown
        endif
        lda pcflag
        beq gldone
        lda fsmode
        ora kmapon
        bne gllater
        jmp lostlog
gllater: sta lostdue
        lda fsmode
        beq gldone
        jsr fsclear
        ldx #FSPROMPT
        jsr fsrow
        ldx #<fslost
        lda #>fslost
        jmp textat
gldone: rts

pclost: .byte 0                 ; nonzero once a PC that is gone has been reported
lostdue: .byte 0                ; nonzero while the history's line for it is not drawn
wkpolls: .byte 0                ; wkwait: its polls, in parts of a getbt round
        endif

        ifdef CASSETTE
slow:                           ; no machine with a fast speed has a cassette port
fast:   rts
fastm:  .byte 0
        else
; slow: 1 MHz on a IIgs or a //c Plus, for code counted in cycles; fast: the
; fast speed again. The calls nest, and nslow counts them, so delayms can be
; called at 1 MHz. A IIgs's bits 0 to 3 of its speed register don't change. A
; //c Plus runs at 1 MHz for about 50 ms after each access to its drive or to
; ZIPPORT5, so fast has nothing to do there, and a loop with no such access
; calls cpslow on each round. A, X, Y, and the carry are saved.
slow:   inc nslow
        ifndef BUFFERED
        jsr cpslow
        endif
        bit fastm
        bpl sldone
        pha
        lda CYAREG
        and #$7F
        sta CYAREG
        pla
sldone: rts

fast:   dec nslow
        bne sldone
        bit fastm
        bpl sldone
        pha
        lda CYAREG
        ora #$80
        sta CYAREG
        pla
        rts

fastm:  .byte 0                 ; bit 7 set on a IIgs, bit 6 on a //c Plus
nslow:  .byte 0                 ; slow's calls not yet ended by fast

; gsinit: the machine's kind in fastm, from readid's bytes. On a IIgs the
; speed the shim didn't store is stored in SHIMGS, with bit 0 set, and slot 6's
; motor detector in bit 2, which is then turned off, and the machine is at
; 1 MHz until main. A //c Plus's control word is stored, and the
; accelerator turned on with the serial port's bit clear, so its I/O doesn't
; set 1 MHz, and the bits of ports 5 and 6 set. Other machines have the speaker
; at $C036, so it is accessed only on a IIgs.
gsinit: lda readyrom+4
        beq gicp
        lda #$80
        sta fastm
        lda SHIMGS
        bne giset
        lda CYAREG
        and #$80
        ora #1
giset:  sta SHIMGS
        lda CYAREG
        and #$04
        ora SHIMGS
        sta SHIMGS
        lda CYAREG
        and #$FB
        sta CYAREG
        jmp slow
gicp:
        ifndef BUFFERED
        lda readyrom            ; a //c Plus: $06 at $FBB3, $00 at $FBC0,
        eor #$06                ; and ROM 05 at $FBBF
        ora readyrom+1
        bne gino
        lda readyrom+2
        cmp #$05
        bne gino
        lda #$40
        sta fastm
        lda #>cpword
        pha
        lda #<cpword
        pha
        lda #$05
        pha
        jsr ZIPCALL
        lda slotx               ; bit 1 for port 1 and bit 2 for port 2
        lsr a
        lsr a
        lsr a
        eor #$FF
        and cpword
        ora #$60
; cpset: a //c Plus's control word set, its low byte in A, which also turns the
; accelerator on. The call takes the word itself on the stack.
cpset:  tax
        lda cpword+1
        pha
        txa
        pha
        lda #$06
        pha
        jsr ZIPCALL
        sta DHIRESOFF
        endif
gino:   rts

        ifndef BUFFERED
cpword: .word 0                 ; a //c Plus's control word as the program found it

; cpslow: 1 MHz on a //c Plus for about 50 ms from here.
cpslow: bit fastm
        bvc csdone
        bit ZIPPORT5
csdone: rts

; gsload: the speed the shim expects: 1 MHz, with a //c Plus's control word as
; the program found it. cpoff: that word, and the accelerator off.
gsload: jsr slow
        bit fastm
        bvc csdone
cpoff:  lda cpword
        jsr cpset
        lda #$5A                ; $5A four times unlocks the accelerator
        ldx #4
gropen: sta ZIPLOCK
        dex
        bne gropen
        lda #$02                ; off
        sta ZIPLOCK
        lda #$A5                ; locked
        sta ZIPLOCK
        rts
        endif

; gsrestore: a IIgs's or a //c Plus's speed as it was ahead of CassoLink;
; nothing on other machines. X is changed.
gsrestore: lda SHIMGS
        bit fastm
        bpl grcp
        and #$84
        sta tmp
        lda CYAREG
        and #$7B
        ora tmp
        sta CYAREG
        jmp grclear
grcp:
        ifndef BUFFERED
        bvc grdone
        asl a                   ; the carry clear when it was off
        bcs grcpon
        jsr cpoff
        jmp grclear
grcpon: lda cpword
        jsr cpset
        endif
grclear: lda #0
        sta SHIMGS
grdone: rts
        endif

; slowplay: play at 1 MHz.
slowplay: jsr slow
        jsr play
        jmp fast

; putb: a byte through the chip. In Debug builds, the fault armed for the
; operation is applied to it first. A, X and Y are saved and restored.
        ifdef FAULTS
putb:   sta fltorig
        jsr fltbyte
        bcs pbdrop
        jsr putraw
        lda fltorig
        rts
pbdrop: lda fltorig
        clc
        rts

; fltbyte: the byte in A, flipped, or dropped with the carry set, or sent
; after a stall, when it is the one at the offset counted down from the
; operation's first byte; otherwise as it is, with the carry clear. X and Y
; are saved.
fltbyte: pha
        lda fltact
        beq fbsend
        cmp #FLTSTALL+1
        bcs fbsend
        lda fltcnt
        ora fltcnt+1
        ora fltcnt+2
        beq fbhit
        lda fltcnt
        bne fbdec0
        lda fltcnt+1
        bne fbdec1
        dec fltcnt+2
fbdec1: dec fltcnt+1
fbdec0: dec fltcnt
fbsend: pla
        clc
        rts
fbhit:  lda fltact
        sta fltkind
        lda #0                  ; one byte, once
        sta fltact
        lda fltkind
        cmp #FLTDROP
        beq fbdrop
        cmp #FLTSTALL
        beq fbstall
        pla
        eor #$01
        clc
        rts
fbdrop: pla
        sec
        rts
fbstall: lda fltms
        sta fltleft
fbunit: lda fltleft
        beq fbsend
        lda #250
        jsr delayms
        dec fltleft
        jmp fbunit

; fltmatch: Z set when the fault armed for the operation is the kind in A,
; for `track` and `sector`, which then disarms it once the operation ends.
; X and Y are saved.
fltmatch: cmp fltact
        bne fmdone
        lda track
        cmp flttrk
        bne fmdone
        lda sector
        cmp fltsec
        bne fmdone
        lda #1                  ; read: disarmed when the operation ends
        sta fltdone
        lda #0                  ; Z set again
fmdone: rts

; dofault: the fault for the next operation: its kind, then the offset of the
; byte as three bytes, least significant first, or the track and the
; sector, then a stall's length in quarter seconds. Then Ready again.
dofault: lda PKTBUF
        sta fltpend
        lda PKTBUF+1
        sta fltcnt
        sta flttrk
        lda PKTBUF+2
        sta fltcnt+1
        sta fltsec
        lda PKTBUF+3
        sta fltcnt+2
        lda PKTBUF+4
        sta fltms
        jmp main

fltpend: .byte 0                ; the kind armed for the next operation, or 0
fltact:  .byte 0                ; the kind armed for this one, or 0
fltkind: .byte 0
fltdone: .byte 0                ; a sector's fault was applied in this operation
fltcnt:  .byte 0, 0, 0          ; the bytes left before the one changed
flttrk:  .byte 0
fltsec:  .byte 0
fltms:   .byte 0                ; quarter seconds
fltleft: .byte 0
fltorig: .byte 0
        else
putb    = putraw
        endif

; rlebeg and rleend: where a module writes a packet whole, for the network and
; W5100 builds. rlebeg returns the address in A (low) and Y (high), and in X
; 0 when the packet is written at the address and up, or 1 when every byte is
; written to the one address, the W5100's data port. There is room for
; RLEROOM bytes. The carry is set where there's no such place: a build with
; faults, whose bytes go through putb, the 6551 and the cassette builds, and a
; W5100 whose transmit memory wraps too soon. rleend sends the packet:
; rletot is its length, and for the W5100 rlehdr is its envelope's length,
; command and check, written over the four bytes after its start.
RLEROOM  = 800
rletot:  .word 0
rlehdr:  .byte 0, 0, 0, 0
        ifndef FAULTS
        ifdef NETWORK
rlebeg: lda txn+1               ; a datagram with room for RLEROOM more
        bne rbflush
        lda txn
        cmp #<(LINKMAX-RLEROOM)
        bcc rbroom
rbflush: jsr flush
rbroom: lda prst+1
        ldy prst+2
        ldx #0
        clc
        rts
rleend: lda prst+1
        clc
        adc rletot
        sta prst+1
        lda prst+2
        adc rletot+1
        sta prst+2
        lda txn
        clc
        adc rletot
        sta txn
        lda txn+1
        adc rletot+1
        sta txn+1
        rts
RLEPLACE = 1
        endif
        ifdef W5100
        ifndef NETWORK
rlebeg: lda txn                 ; the bytes put before it, sent first
        beq rbempty
        jsr flush
rbempty: lda txwr+1             ; the slow way where the packet would wrap the ring
        and #$0F
        cmp #>($1000-RLEROOM)
        bcs rbnone
        ora #TXMEM
        ldy txwr
        jsr wzptr
        txa                     ; X is slotx: the data port's address
        clc
        adc #<WZDATA
        ldy #>WZDATA
        ldx #1
        clc
        rts
rbnone: sec
        rts
rleend: lda txwr                ; the envelope's length, command and check, from its second byte
        clc
        adc #1
        tay
        lda txwr+1
        adc #0
        and #$0F
        ora #TXMEM
        jsr wzptr
        lda rlehdr
        jsr wzput
        lda rlehdr+1
        jsr wzput
        lda rlehdr+2
        jsr wzput
        lda rlehdr+3
        jsr wzput
        lda txwr
        clc
        adc rletot
        sta txwr
        lda txwr+1
        adc rletot+1
        sta txwr+1
        lda #1
        sta txn
        jmp flush
RLEPLACE = 1
        endif
        endif
        endif
        ifndef RLEPLACE
rlebeg: sec
        rts
rleend: rts
        endif

; rawbeg: an empty datagram with room for a whole Block plain packet, so a
; module reads a block into it in place and sends it with rleend. Its address
; is returned in A (low) and Y (high). The carry is set with no such room to
; offer: in every build but the network one, and in a build with faults.
        ifndef FAULTS
        ifdef NETWORK
rawbeg: lda txn
        ora txn+1
        beq rwroom
        jsr flush
rwroom: lda prst+1
        ldy prst+2
        clc
        rts
RAWPLACE = 1
        endif
        endif
        ifndef RAWPLACE
rawbeg: sec
        rts
        endif

; putblk: the 512 bytes at the page in A and the next put, as putb puts each.
; The network and W5100 builds copy them into the datagram or the chip's
; transmit memory in one pass; a build with faults puts each through putb,
; so a fault can land in a block. X and Y are saved and restored.
pkpage:  .byte 0
pkx:     .byte 0
pky:     .byte 0
        ifndef FAULTS
        ifdef NETWORK
putblk: stx pkx
        sty pky
        sta pksrc+2
        lda txn+1               ; room for 512 more in the datagram
        cmp #>(LINKMAX-512)
        bcc pkroom
        jsr flush
pkroom: lda prst+1
        sta pkdst+1
        lda prst+2
        sta pkdst+2
        ldx #2
        ldy #0
pksrc:  lda $FF00,y
pkdst:  sta $FFFF,y
        iny
        bne pksrc
        inc pksrc+2
        inc pkdst+2
        dex
        bne pksrc
        lda prst+2
        clc
        adc #2
        sta prst+2
        lda txn+1
        clc
        adc #2
        sta txn+1
        ldx pkx
        ldy pky
        rts
PUTBLK   = 1
        endif
        ifdef W5100
        ifndef NETWORK
putblk: stx pkx
        sty pky
        sta pksrc+2
        sta pkpage
        lda txwr+1              ; the slow way where the block would wrap the ring
        and #$0F
        cmp #$0E
        bcs pkslow
        ora #TXMEM
        ldy txwr
        jsr wzptr
        lda pksrc+2
        sta pksrc1+2
        inc pksrc1+2
        ldy #0
pksrc:  lda $FF00,y
pkdst:  sta WZDATA
        iny
        bne pksrc
pksrc1: lda $FF00,y
pkdst1: sta WZDATA
        iny
        bne pksrc1
        lda txwr+1
        clc
        adc #2
        sta txwr+1
        lda #1                  ; sent with the bytes put before it
        sta txn
        jsr flush
        ldx pkx
        ldy pky
        rts
PUTBLK   = 1
        endif
        endif
        endif
        ifndef PUTBLK
putblk: stx pkx
        sty pky
        sta pkpage
        endif
pkslow: lda pkpage
        sta pkslld+2
        ldx #2
        ldy #0
pkslld: lda $FF00,y
        jsr putb
        iny
        bne pkslld
        inc pkslld+2
        dex
        bne pkslld
        ldx pkx
        ldy pky
        rts


; ---------------------------------------------------------------------------
; Tables
; ---------------------------------------------------------------------------

; mktables: INVTAB from the write table, and the CRC table.
mktables: ldy #0
        lda #0
mkinv0: sta INVTAB,y
        iny
        bne mkinv0
        ldx #63
mkinv1: lda wrtab,x
        tay
        txa
        sta INVTAB,y
        dex
        bpl mkinv1

        ldx #0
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

        ldx #63                 ; for each 6-bit group, its two bits for each
mkaux:  txa                     ; third of the sector, swapped as written
        and #3
        tay
        lda swap2,y
        sta AUXT0,x
        txa
        lsr a
        lsr a
        and #3
        tay
        lda swap2,y
        sta AUXT1,x
        txa
        lsr a
        lsr a
        lsr a
        lsr a
        tay
        lda swap2,y
        sta AUXT2,x
        dex
        bpl mkaux

        ldy #0                  ; encode's tables
mkenc:  tya
        and #3
        tax
        lda swap2,x
        sta ENCT0,y
        asl a
        asl a
        sta ENCT1,y
        asl a
        asl a
        sta ENCT2,y
        iny
        bne mkenc
        rts

; The 6-and-2 write table: the 64 values a data nibble can have.
wrtab:  .byte $96, $97, $9A, $9B, $9D, $9E, $9F, $A6
        .byte $A7, $AB, $AC, $AD, $AE, $AF, $B2, $B3
        .byte $B4, $B5, $B6, $B7, $B9, $BA, $BB, $BC
        .byte $BD, $BE, $BF, $CB, $CD, $CE, $CF, $D3
        .byte $D6, $D7, $D9, $DA, $DB, $DC, $DD, $DE
        .byte $DF, $E5, $E6, $E7, $E9, $EA, $EB, $EC
        .byte $ED, $EE, $EF, $F2, $F3, $F4, $F5, $F6
        .byte $F7, $F9, $FA, $FB, $FC, $FD, $FE, $FF

; A byte's two low bits, swapped, in the auxiliary groups' order.
swap2:  .byte $00, $02, $01, $03


; ---------------------------------------------------------------------------
; The drive
; ---------------------------------------------------------------------------

; motoron: select the drive, start its motor, read mode, and wait for it to
; come up to speed, unless that drive's motor is running already.
motoron:
        ifndef CASSETTE
        lda #RUNON
        sta idles
        endif
        ldx diskx
        lda drive
        cmp spinning
        bne monstart
        lda Q6L,x
        lda Q7L,x
        rts
monstart: sta spinning
        lda drive
        cmp #2
        beq mon2
        lda DRIVE1,x
        jmp mon
mon2:   lda DRIVE2,x
mon:    lda MOTORON,x
        lda Q6L,x
        lda Q7L,x
        lda #250
        jmp delayms

motoroff: ldx diskx
        lda MOTOROFF,x
        lda #0
        sta spinning
        rts

; seek: the arm to `track`. Unknown at first, the arm is taken to track 0
; from as far out as it can be, as the boot ROM does. Then the track is
; checked against an address field, and when the arm turns out to be on
; another track, as DOS also allows for, it steps on from there. On a track
; with no address fields, such as an unformatted one, the arm is not moved
; further.
seek:   jsr slow
        jsr seekto
        lda #3
        sta vtries
skcheck: jsr rdaddr
        bcs sknext
        lda atrk
        cmp track
        beq skdone
        asl a
        ldx drive
        sta curhalf-1,x
        jsr seekto
sknext: dec vtries
        bne skcheck
skdone: jmp fast

seekto: ldx drive
        lda curhalf-1,x
        cmp #$FF
        bne seekknown
        lda #80
        sta curhalf-1,x
        lda #0
        sta target
        jsr stepto
seekknown: lda track
        asl a
        sta target
        jsr stepto
        rts

; stepto: one half-track at a time to `target`: the next phase on, a pause,
; the last one off; at the end, a settling pause and the phase off.
stepto: ldx drive
        lda curhalf-1,x
        cmp target
        beq stepdone
        bcc stepup
        sec
        sbc #1
        jmp stepmove
stepup: clc
        adc #1
stepmove: ldy curhalf-1,x       ; the phase that is on
        sta curhalf-1,x
        and #3
        asl a
        ora diskx
        tax
        lda PHASEON,x
        lda #12
        jsr delayms
        tya
        and #3
        asl a
        ora diskx
        tax
        lda PHASEOFF,x
        jmp stepto
stepdone: lda #25
        jsr delayms
        lda curhalf-1,x
        and #3
        asl a
        ora diskx
        tax
        lda PHASEOFF,x
        rts

; protected: the carry is set, with err, when the disk is write-protected.
protected: jsr wpsense
        bcc wpok
        lda #ERRPROTECT
        sta err
        sec
        rts
wpok:   clc
        rts

; wpsense: C is set when the disk is write-protected, and err isn't
; changed. Q7 stays low, so the drive is never in write mode.
wpsense: ldx diskx
        lda Q6H,x
        lda Q7L,x
        asl a
        lda Q6L,x
        rts

; findsector: the address field of `sector` on `track`. The carry is set,
; with err, after enough tries to have passed it several times over.
findsector: lda #48
        sta tries
        lda #0
        sta misses
fsloop: jsr rdaddr
        bcc fshit
        jsr missed
        bcs fsnone
        bcc fsnext
fshit:  lda #0
        sta misses
        lda atrk
        cmp track
        bne fsnext
        lda asec
        cmp sector
        bne fsnext
        clc
        rts
fsnext: dec tries
        bne fsloop
fsnone: lda #ERRNOTFND
        sta err
        sec
        rts

; anynib: the carry is set, with tmp2 zero, when the drive doesn't return a
; nibble in about 0.1 seconds. MAME's empty drive doesn't return any. Callers wait here
; rather than in their read loops forever: counting slows a poll past the
; few cycles a nibble is in the latch, so those loops don't count. X is the
; drive's slot.
anynib: ldx diskx
        lda #0
        sta tmp
        lda #32
        sta tmp2
nbwait: lda Q6L,x
        bmi nbok
        dec tmp
        bne nbwait
        dec tmp2
        bne nbwait
        sec
        rts
nbok:   clc
        rts

; rdaddr: the next address field, its volume, track, sector and checksum in
; avol to achk. The carry is set when none turns up in about a revolution, or
; its epilogue or its checksum is wrong, or when the drive doesn't return a
; nibble (anynib).
rdaddr: jsr anynib
        bcs rafail
        lda #0
        sta tmp
        lda #32
        sta tmp2
ra1:    dec tmp
        bne ra1w
        dec tmp2
        beq rafail
ra1w:   lda Q6L,x
        bpl ra1w
ra1c:   cmp #$D5
        bne ra1
ra2:    lda Q6L,x
        bpl ra2
        cmp #$AA
        bne ra1c
ra3:    lda Q6L,x
        bpl ra3
        cmp #$96
        beq ra3ok
        cmp #$B5                ; a 13-sector disk's address field
        bne ra1c
        sta saw13
        beq ra1
ra3ok:  sta saw16
        ldy #0
ra4:    lda Q6L,x
        bpl ra4
        sec
        rol a
        sta tmp
ra5:    lda Q6L,x
        bpl ra5
        and tmp
        sta avol,y
        iny
        cpy #4
        bne ra4
ra6:    lda Q6L,x               ; the epilogue's first nibble, before it passes
        bpl ra6
        cmp #$DE
        bne rafail
        lda avol
        eor atrk
        eor asec
        cmp achk
        bne rafail
        clc
        rts
rafail: sec
        rts

; readraw: the data field after the address field just read, its 86 two-bit
; groups at (dst) and its 256 six-bit values at (dstp), not yet decoded. The
; carry is set when it is not found or its checksum is wrong. Decoding takes
; longer than the gap to the next sector, so a track read stores the raw form.
readraw: ldx diskx
        ldy #32                 ; the data prologue comes within a few nibbles
rd1:    dey
        beq rrbad
rd1w:   lda Q6L,x
        bpl rd1w
rd1c:   cmp #$D5
        bne rd1
rd2:    lda Q6L,x
        bpl rd2
        cmp #$AA
        bne rd1c
rd3:    lda Q6L,x
        bpl rd3
        cmp #$AD
        bne rd1c

        lda #0                  ; the running value
        ldy #0
rdaux:  sty tmp
rdauxw: ldy Q6L,x
        bpl rdauxw
        eor INVTAB,y
        ldy tmp
        sta (dst),y
        iny
        cpy #86
        bne rdaux
        ldy #0
rdpri:  sty tmp
rdpriw: ldy Q6L,x
        bpl rdpriw
        eor INVTAB,y
        ldy tmp
        sta (dstp),y
        iny
        bne rdpri
rdchk:  ldy Q6L,x
        bpl rdchk
        eor INVTAB,y
        bne rrbad
        clc
        rts
rrbad:  sec
        rts


; readtrack: each requested sector of `track` into RAWBUF, raw, two pages per
; physical sector, taken as its address field passes. The carry is set, with
; err, when some are not read after several revolutions.
readtrack: jsr slow
        ldx #15
        lda #0
rtclear: sta PENDING,x
        dex
        bpl rtclear
        ldy #0
rtmark: lda PKTBUF+3,y
        and #15
        tax
        lda #1
        sta PENDING,x
        iny
        cpy count
        bne rtmark
        lda count
        sta left
        lda #96                 ; address fields to look at: six revolutions
        sta tries
        lda #RTPAGES
        sta pages
        lda #0
        sta misses
rtloop: jsr rdaddr
        php
        lda tmp2                ; zero: no address field in a revolution
        beq rtfree
        jsr charge
        bcc rtspent
rtfree: plp
        bcc rthit
        jsr missed
        bcs rtnone
        bcc rtnext
rtspent: plp
        jmp rtnone
rthit:  lda #0
        sta misses
        lda atrk
        cmp track
        bne rtnext
        ldx asec
        cpx #16
        bcs rtnext
        lda PENDING,x
        beq rtnext
        stx sector
        ifdef FAULTS
        lda #FLTUNREAD          ; the sector passed by as if not found
        jsr fltmatch
        beq rtnext
        endif
        jsr rawslot
        jsr readraw
        bcs rtnext
        ldx sector
        lda #0
        sta PENDING,x
        dec left
        beq rtdone
rtnext: dec tries
        bne rtloop
rtnone: jsr firstpend
        lda #ERRNOTFND
        sta err
        sec
        jmp fast
rtdone: clc
        jmp fast

; charge: the pages of nibbles rdaddr read to find an address field, whole
; or damaged, taken from pages, with the carry clear once they run out. A
; track with few address fields ends after about six revolutions, as one
; with sixteen a revolution does after 96 fields. A revolution with no
; address field is counted in misses instead.
charge: lda #32
        sec
        sbc tmp2
        bne chg1
        lda #1
chg1:   sta tmp
        lda pages
        sec
        sbc tmp
        sta pages
        rts

; firstpend: `sector` at the first physical sector readtrack didn't read, for
; the error.
firstpend: ldx #0
fpfind: lda PENDING,x
        bne fpfound
        inx
        cpx #15
        bne fpfind
fpfound: stx sector
        rts

; missed: after rdaddr failed. A whole revolution with no address field,
; after which tmp2 is zero, counts in misses; the carry is set at eight
; in a row, which is no disk or an unformatted one, rather than going on
; through all 96 tries. Eight is past a motor coming up to speed.
missed: lda tmp2
        bne mskeep
        inc misses
        lda misses
        cmp #8
        rts
mskeep: clc
        rts

; rawslot: dst and dstp at `sector`'s two pages in RAWBUF, its 86 groups and
; its 256 values.
rawslot: lda sector
        asl a
        clc
        adc #>RAWBUF
        sta dst+1
        clc
        adc #1
        sta dstp+1
        lda #0
        sta dst
        sta dstp
        rts
; writepass: each of Write sectors' sectors written from its stream in
; WSLOTS as its address field passes, so the sectors that follow one another
; around the track are written in one revolution. The streams are built
; first, so writing can start the moment an address field has passed. The
; carry is set, with err and sector, when some are not written after several
; revolutions.
writepass: jsr slow
        ldx #15
        lda #0
wpclear: sta PENDING,x
        dex
        bpl wpclear
        ldy #0
wpmark: lda PKTBUF+3,y
        and #15
        tax
        lda #1
        sta PENDING,x
        iny
        cpy count
        bne wpmark
        lda count
        sta left
        lda #96                 ; address fields to look at: six revolutions
        sta tries
        lda #0
        sta misses
wploop: jsr rdaddr
        bcc wphit
        jsr missed
        bcs wpnone
        bcc wpnext
wphit:  lda #0
        sta misses
        lda atrk
        cmp track
        bne wpnext
        ldx asec
        cpx #16
        bcs wpnext
        lda PENDING,x
        beq wpnext
        lda #0
        sta PENDING,x
        txa
        asl a
        clc
        adc #>WSLOTS
        ldy #<WSTART
        jsr play
        dec left
        beq wpdone
wpnext: dec tries
        bne wploop
wpnone: jmp rtnone              ; the first sector not written, for the error
wpdone: clc
        jmp fast

; encode: SECBUF as 6-and-2: WRAUX's 86 two-bit groups, then WRPRI's 256
; six-bit values, as DiskFieldFormat lays them out; the last two groups
; have no third byte. encodeto puts them on page A and the page after it.
encode: lda #>WRAUX
encodeto: sta enauxst+2
        clc
        adc #1
        sta enprist+2
        ldx #0
enaux:  ldy SECBUF,x
        lda ENCT0,y
        ldy SECBUF+86,x
        ora ENCT1,y
        cpx #84
        bcs enauxst
        ldy SECBUF+172,x
        ora ENCT2,y
enauxst: sta WRAUX,x
        inx
        cpx #86
        bne enaux
        ldx #0
enpri:  lda SECBUF,x
        lsr a
        lsr a
enprist: sta WRPRI,x
        inx
        bne enpri
        rts
; slotpage: ptr at the first of `sector`'s two pages in WSLOTS.
slotpage: lda sector
        asl a
        clc
        adc #>WSLOTS
        sta ptr+1
        lda #0
        sta ptr
        rts

; getnibs: the host's Sector nibbles into `sector`'s stream in WSLOTS, at
; its data field's place, from NIBSTART on the first page to NIBEND on the
; second. The carry is set when it fails its CRC, and in the cassette build
; on a timeout. Any other packet, or one for another sector, is dropped. The
; nibbles are stored as they arrive: at 115,200 baud a byte comes every 89
; cycles, too few for the CRC as well.
getnibs: jsr getenvt
        ifdef CASSETTE
        bcs gnfail
        cmp #CMDCANCEL
        bne gncmd
        jmp cancel
gncmd:
        endif
        cmp #CMDNIBS
        bne gnother
        jsr getbtq              ; track
        bcs gnfail
        jsr getbtq              ; sector
        bcs gnfail
        cmp sector
        bne gnother
        jsr slotpage
        ldy #<NIBSTART
        ifdef W5100
        lda #0
        jsr getrun
        inc ptr+1
        lda #NIBEND
        jsr getrun
        else
gnfirst: jsr getbtq
        bcs gnfail
        sta (ptr),y
        iny
        bne gnfirst
        inc ptr+1
gnsecond: jsr getbtq
        bcs gnfail
        sta (ptr),y
        iny
        cpy #NIBEND
        bne gnsecond
        endif
        jsr getbtq
        bcs gnfail
        sta tmp
        jsr getbtq
        bcs gnfail
        sta tmp2
        jsr getbtq              ; the payload's EOR; the CRC checks the nibbles
        bcs gnfail
        dec ptr+1
        ldy #0
        sty crclo
        sty crchi
        ldy #<NIBSTART
gncrc1: lda (ptr),y
        jsr crcupd
        iny
        bne gncrc1
        inc ptr+1
gncrc2: lda (ptr),y
        jsr crcupd
        iny
        cpy #NIBEND
        bne gncrc2
        lda crclo
        cmp tmp
        bne gnfail
        lda crchi
        cmp tmp2
        bne gnfail
        clc
        rts
gnother:
        ifndef CASSETTE
        jmp getnibs
        endif
gnfail: sec
        rts

; frameslot: the parts of `sector`'s stream around its nibbles: five
; self-sync bytes from WSTART and the data prologue before them, the
; epilogue and the end mark after, ending at the second page's end.
frameslot: jsr slotpage
        lda #0
        ldy #<WSTART
fssync: sta (ptr),y
        iny
        cpy #<SYNCEND
        bne fssync
        lda #$D5
        sta (ptr),y
        iny
        lda #$AA
        sta (ptr),y
        iny
        lda #$AD
        sta (ptr),y
        inc ptr+1
        ldy #NIBEND
        lda #$DE
        sta (ptr),y
        iny
        lda #$AA
        sta (ptr),y
        iny
        lda #$EB
        sta (ptr),y
        iny
        lda #PEND
        sta (ptr),y
        rts

; cmpnibs: `sector`'s raw values in RAWBUF compared with the nibbles of its
; stream in WSLOTS, decoded as the read decodes them. The carry is set, with
; err, when they differ. The read checked the data field's checksum.
cmpnibs: jsr rawslot
        jsr slotpage
        lda #<NIBSTART
        sta ptr
        lda #0
        sta tmp2
        ldy #0
cnaux:  jsr cnnext
        cmp (dst),y
        bne cnbad
        iny
        cpy #86
        bne cnaux
        ldy #0
cnpri:  jsr cnnext
        cmp (dstp),y
        bne cnbad
        iny
        bne cnpri
        clc
        rts
cnbad:  lda #ERRVERIFY
        sta err
        sec
        rts

; cnnext: the nibble at (ptr) as the read decodes it, EOR the value before
; it, in A and tmp2; ptr on. X is overwritten.
cnnext: ldx #0
        lda (ptr,x)
        tax
        lda INVTAB,x
        eor tmp2
        sta tmp2
        inc ptr
        bne cnndone
        inc ptr+1
cnndone: rts

; putdata: a data field into the stream: D5 AA AD, the 342 nibbles of the
; 86 groups on page A and the 256 values on the page after it, each the EOR
; of its value with the one before, the checksum and DE AA EB. The nibbles
; go through stores whose addresses are stepped in place, in less time than
; putstream takes.
putdata: sta pdaux+2
        clc
        adc #1
        sta pdpri+2
        lda #$D5
        jsr putstream
        lda #$AA
        jsr putstream
        lda #$AD
        jsr putstream
        lda ptr
        sta pdst+1
        lda ptr+1
        sta pdst+2
        lda #0
        sta tmp2                ; the value before
        ldx #0
pdaux:  lda WRAUX,x
        tay
        eor tmp2
        sty tmp2
        tay
        lda wrtab,y
pdst:   sta $FFFF
        inc pdst+1
        bne pdanext
        inc pdst+2
pdanext: inx
        cpx #86
        bne pdaux
        lda pdst+1
        sta pdst2+1
        lda pdst+2
        sta pdst2+2
        ldx #0
pdpri:  lda WRPRI,x
        tay
        eor tmp2
        sty tmp2
        tay
        lda wrtab,y
pdst2:  sta $FFFF
        inc pdst2+1
        bne pdpnext
        inc pdst2+2
pdpnext: inx
        bne pdpri
        lda pdst2+1
        sta ptr
        lda pdst2+2
        sta ptr+1
        ldy tmp2
        lda wrtab,y
        jsr putstream
        lda #$DE
        jsr putstream
        lda #$AA
        jsr putstream
        lda #$EB
        jmp putstream
; putstream: A at (ptr), and ptr on. X and Y are saved and restored.
putstream: sty savex
        ldy #0
        sta (ptr),y
        ldy savex
        inc ptr
        bne psdone
        inc ptr+1
psdone: rts

; buildformat: FSTREAM, a whole track of 26 pages: the first gap, then for
; each sector 0 to 15 its address field, 5 self-sync bytes, a data field and
; fgap self-sync bytes. The data fields are zeros, or with fdata set, the
; sectors in ENCBUF. A sector is 368 bytes and its gap, so the first gap is
; 768 - 16 * fgap self-sync bytes and the stream always fills its pages. The
; stream takes longer to write than a revolution, so its end lands in the
; first gap; the host picks fgap for the drive's measured speed so the 16
; sectors take a little less than a revolution. A revolution at 300 rpm is
; about 204,100 cycles at the //c's speed, and the sectors with gaps of 10
; take about 195,600.
buildformat: ldy #0
        lda #0
bfzero: sta SECBUF,y
        iny
        bne bfzero
        jsr encode
        lda #<FSTREAM
        sta ptr
        lda #>FSTREAM
        sta ptr+1
        lda fgap                ; 768 - 16 * fgap: 16 * fgap in tmp2:tmp
        asl a
        asl a
        asl a
        asl a
        sta tmp
        lda fgap
        lsr a
        lsr a
        lsr a
        lsr a
        sta tmp2
        lda #0
        sec
        sbc tmp
        sta gap1lo
        lda #3
        sbc tmp2
        sta gap1hi
bfgap1: lda gap1lo
        ora gap1hi
        beq bfsecs
        lda #0
        jsr putstream
        lda gap1lo
        bne bfg1dec
        dec gap1hi
bfg1dec: dec gap1lo
        jmp bfgap1
bfsecs:
        lda #0
        sta sector
bfsec:  lda #$D5
        jsr putstream
        lda #$AA
        jsr putstream
        lda #$96
        jsr putstream
        lda volume
        jsr put44
        lda track
        jsr put44
        lda sector
        jsr put44
        lda volume
        eor track
        eor sector
        jsr put44
        lda #$DE
        jsr putstream
        lda #$AA
        jsr putstream
        lda #$EB
        jsr putstream
        ldx #5
bfgap2: lda #0
        jsr putstream
        dex
        bne bfgap2
        lda #>WRAUX             ; zeros, or the sector's own values
        ldx fdata
        beq bfdata
        jsr encpage
bfdata: jsr putdata
        ldx fgap
bfgap3: lda #0
        jsr putstream
        dex
        bne bfgap3
        inc sector
        lda sector
        cmp #16
        bne bfsec
        dec sector              ; the status ends on the last sector, 15
        lda #PEND               ; the end mark, after the stream's 26 pages
        jmp putstream

gap1lo: .byte 0                 ; buildformat: the first gap's count
gap1hi: .byte 0

; put44: A as two 4-and-4 nibbles: the odd bits, then the even.
put44:  sta tmp
        lsr a
        ora #$AA
        jsr putstream
        lda tmp
        ora #$AA
        jmp putstream



; ---------------------------------------------------------------------------
; Timing
; ---------------------------------------------------------------------------

; delayms: about A milliseconds at the //c's 1.02 MHz. Y is saved and
; restored, and X is not used.
delayms: sty savex
        jsr slow
dlouter:
        ifdef BUFFERED
        ldy #203
        else
        jsr cpslow              ; 19 cycles, in place of four rounds
        ldy #199
        endif
dlinner: dey
        bne dlinner
        sec
        sbc #1
        bne dlouter
        ldy savex
        jmp fast


; ---------------------------------------------------------------------------
; The status screen
; ---------------------------------------------------------------------------

ROW0 = $0400                    ; the title and the PC, and in 80 columns the connection
ROW1 = $0480                    ; the connection in 40 columns
ROW2 = $0500                    ; where the link goes
ROWLB = $0600                   ; row 4: the label of the user's operation
ROWD1 = $0780                   ; row 7: drive 1, its bar and its map
ROWB1 = $0428
ROWD2 = $0528                   ; row 10: drive 2, its bar and its map
ROWB2 = $05A8
ROWER = $06A8                   ; row 13: the last error, when there is one
ROWHIST = $0728                 ; row 14: the history's title, its lines below
LOGROWS = 8                     ; the history's lines, rows 15 to 22
BARCELLS = 35                   ; one a track
ROWKEYS = $07D0                 ; row 23: the keys
KEYSCOL = 4                     ; centered on the standard screen
FSKEYSCOL = 3                   ; and in a Full Send
        ifdef CASSETTE
PCGONE = 5                      ; seconds with no reply before the PC is gone
IDLEOFF = 18                    ; Idles, 110 ms apart, before the motor stops
silent = $18                    ; seconds since the PC's last reply
tmolen = $19                    ; getbt's timeout, in about seconds
        endif
FIELD = 12
scr = $13                       ; and $14: the field being drawn
vtries = $15                    ; seek: address fields left to check
acky = $16                      ; sendack: its third byte
pcflag = $17                    ; nonzero once the PC has replied
        ifndef CASSETTE
PCHERE = 1                      ; pcflag: the PC is there
PCROW = 2                       ; it is back, and its row isn't drawn yet
PCSILENT = 3                    ; it is silent
PCENDED = 4                     ; it is silent, and a wait ended with no byte from it
        endif
left = $1A                      ; readtrack: sectors not yet read
spinning = $1B                  ; the drive whose motor is running, or 0
dst = $1C                       ; and $1D: a raw sector's 86 groups
dstp = $1E                      ; and $1F: its 256 values
sbyte = $20                     ; sendsector: the byte being sent
pct = $21                       ; showstatus: the percentage
pcsum = $22                     ; and $23: percent's running sum

; drawscreen: clear the text page's rows and draw the labels. The 8 bytes
; after each 120 are the screen holes, where the firmware stores a serial
; port's settings and the 80-column mode, in both memories. Clearing them
; breaks the port and DOS after CassoLink ends.
drawscreen: lda #$A0
        jsr dspage
        bit wide
        bpl dsmain
        sta PAGE2ON
        jsr dspage
        sta PAGE2OFF
dsmain:
dsdone: jsr fschrome
        jsr showconn
        jsr showaddr
        jmp showstatus

; dspage: the rows of one memory's page filled with A.
dspage: ldy #$77
dsclear: sta $0400,y
        sta $0480,y
        sta $0500,y
        sta $0580,y
        sta $0600,y
        sta $0680,y
        sta $0700,y
        sta $0780,y
        dey
        bpl dsclear
        rts

titletxt: .text "CassoLink"
        .byte 0

; 40 or 80 columns. wide has its high bit set for 80, whose odd columns are in
; main memory and even ones in auxiliary memory, selected by PAGE2 under 80STORE.
PAGE2OFF = $C054
PAGE2ON  = $C055
wide:     .byte 0
rowwidth: .byte 40
lcase:    .byte 0               ; bit 7 set on a machine with lowercase: a //e, //c or IIgs

; col40: 40 columns, as the shim and BASIC expect.
col40:  sta $C00C
        sta $C000
        sta PAGE2OFF
        lda #0
        sta wide
        lda #40
        sta rowwidth
        rts

; canwide: the carry clear when the machine has 80 columns: a //e, //c or IIgs
; whose auxiliary text page holds what is written to it, apart from the main
; page's.
canwide: lda $FBB3
        cmp #$06
        bne cwno
        lda $0400
        sta tmp
        sta $C001
        sta PAGE2ON
        lda #$A5
        sta $0400
        cmp $0400
        bne cwfail
        lda #$5A
        sta $0400
        cmp $0400
        bne cwfail
        sta PAGE2OFF
        sta $C000
        lda $0400
        cmp tmp
        bne cwno
        clc
        rts
cwfail: sta PAGE2OFF
        sta $C000
cwno:   sec
        rts

; docols: Set columns.
docols: jsr col40
        lda PKTBUF
        beq dcdraw
        jsr canwide
        bcs dcdraw
        sta $C00D
        sta $C001
        lda #$80
        sta wide
        lda #80
        sta rowwidth
dcdraw: lda #$FF
        sta bardrawn
        sta bardrawn+1
        jsr drawscreen
        jmp main

; textat: puttext for the text whose address is in X (low) and A (high).
textat: stx ptr
        sta ptr+1
        ; falls through

; puttext: the 0-terminated text at (ptr) into the field from Y.
puttext: sty tmp
        ldy #0
pttext: lda (ptr),y
        beq ptdone
        sty tmp2
        ldy tmp
        jsr putch
        sty tmp
        ldy tmp2
        iny
        bne pttext
ptdone: ldy tmp
        rts

; putch: A into the field at Y, and Y on, in inverse left of barcells, so that
; text over a bar inverts where the bar has passed. Nothing is drawn at a Y of 40 or
; more, so a text from a row's start is never drawn on the row below it. A
; lowercase letter is drawn as a capital on a ][ or ][ plus, and in inverse
; while the primary characters are selected, which have no inverse lowercase.
putch:  cpy rowwidth
        bcs pcnext
        cmp #$61
        bcc pcbar
        cmp #$7B
        bcs pcbar
        bit lcase
        bpl pccaps
        cpy barcells
        bcs pcnorm
        bit RDALTCHAR
        bpl pccaps
        and #$7F                ; inverse lowercase, $60 to $7F in the alternate characters
        bcc pcput
pccaps: and #$DF
pcbar:  cpy barcells
        bcs pcnorm
        and #$3F
        bcc pcput
pcnorm: ora #$80
pcput:  bit wide
        bmi pcwide
        sta (scr),y
pcnext: iny
        rts
pcwide: sty pcy
        pha
        tya
        lsr a
        tay
        pla
        bcs pcmain
        sta PAGE2ON
        sta (scr),y
        sta PAGE2OFF
        jmp pcwdone
pcmain: sta (scr),y
pcwdone: ldy pcy
        iny
        rts
pcy:    .byte 0


; putdec2: A in decimal, with a leading zero below 10, so a track or sector
; is always two digits and the percentage after it stays in place.
putdec2: cmp #10
        bcs putdec
        pha
        lda #'0'
        jsr putch
        pla

; putdec: A in decimal, without leading zeros, into the field from Y.
putdec: ldx #0                  ; hundreds
pdh:    cmp #100
        bcc pdh2
        sbc #100
        inx
        bne pdh
pdh2:   sta tmp2
        txa
        beq pdt
        ora #'0'
        jsr putch
        lda #1                  ; a hundreds digit forces the tens
        sta tmp
        bne pdt1
pdt:    sta tmp
pdt1:   lda tmp2
        ldx #0
pdtl:   cmp #10
        bcc pdt2
        sbc #10
        inx
        bne pdtl
pdt2:   sta tmp2
        txa
        ora tmp
        beq pdu
        txa
        ora #'0'
        jsr putch
pdu:    lda tmp2
        ora #'0'
        jmp putch

; showconn: the title and the PC on the top row, and the port and the speed the
; 6551 is set to: a //c's port, or a card's slot. They are at the top row's right
; edge in 80 columns, and on the row below in 40, where both don't fit.
showconn: ldx #<ROW0
        lda #>ROW0
        jsr fullrow
        ldx #<ROW1
        lda #>ROW1
        jsr fullrow
        lda rowwidth
        sta pcend
        bit wide
        bmi scwide
        jsr conndraw
        jmp showpc
scwide: pha                     ; with a row width of 0 nothing is drawn, and Y
        lda #0                  ; ends at the connection's length
        sta rowwidth
        ldy #0
        jsr conndraw
        sty pcend
        pla
        sta rowwidth
        sec
        sbc pcend
        sta pcend
        tay
        lda #<ROW0
        sta scr
        lda #>ROW0
        sta scr+1
        jsr conndraw
        jmp showpc

; conndraw: the connection into the row at scr from Y.
conndraw:
        ifdef NETWORK
        lda SHIMCHIP            ; a LANceGS's chip, or an Uthernet's
        cmp #2
        bne cdthern
        lda #<connlan
        sta ptr
        lda #>connlan
        bne cdname              ; always
cdthern:
        endif
        lda #<conntext
        sta ptr
        lda #>conntext
cdname: sta ptr+1
        jsr puttext
        ifdef CASSETTE
        rts
        else
        ifdef IPNET
        lda slotx               ; the card and its slot, as UTHERNET II,
        lsr a                   ; SLOT 3; the port is in the address below
        lsr a
        lsr a
        lsr a
        jmp putdec
        else
        bit SHIMPAS             ; a card run through its firmware: Pascal
        bpl cdacia              ; firmware card, slot 3
        bvs cdgs
        ldx #<connpas
        lda #>connpas
        jsr textat
        lda slotx
        lsr a
        lsr a
        lsr a
        lsr a
        jmp putdec
cdgs:   ldx #<connport          ; a IIgs's port: Serial port 2, and its speed
        lda #>connport
        jsr textat
        jsr cdslot
        lda SHIMSPEED
        jmp cdspeed
cdacia: ldx #0                  ; what the 6551 is: a card or a //c's port,
        lda $FBB3               ; by cable or through a Wi-Fi modem, as
        eor #$06                ; SSC, SLOT 2 or WI-FI MODEM, PORT 2. A //c
        ora $FBC0               ; has $06 at $FBB3 and $00 at $FBC0
        bne scmodem
        ldx #4
scmodem: lda SHIMDIAL
        beq scname
        inx
        inx
scname: lda connnames,x
        sta ptr
        lda connnames+1,x
        sta ptr+1
        jsr puttext
        jsr cdslot
        ldx slotx
        lda ACIACTL,x
cdspeed: and #$0F
        ldx #0
scfind: cmp speeds,x
        beq scfound
        inx
        inx
        inx
        cpx #speedend-speeds
        bne scfind
scfound: lda speeds+1,x
        sta ptr
        lda speeds+2,x
        sta ptr+1
        jmp puttext

; cdslot: the slot's number, and the comma ahead of a speed.
cdslot: lda slotx
        lsr a
        lsr a
        lsr a
        lsr a
        jsr putdec
        ldx #<conncomma
        lda #>conncomma
        jmp textat
        endif
        endif

        ifdef CASSETTE
conntext: .text "Cassette ports (audio)"
        .byte 0
        else
        ifdef IPNET
        ifdef NETWORK
conntext: .text "Uthernet, slot "
        .byte 0
connlan: .text "LANceGS, slot "
        .byte 0
        else
conntext: .text "Uthernet II, slot "
        .byte 0
        endif

; putword: wnum in decimal, without leading zeros, into the field from Y.
putword: lda #0
        sta wlead
        ldx #4
pwdigit: lda #0
        sta wdig
pwsub:  lda wnum
        sec
        sbc pwtablo,x
        sta wbyte
        lda wnum+1
        sbc pwtabhi,x
        bcc pwout
        sta wnum+1
        lda wbyte
        sta wnum
        inc wdig
        bne pwsub
pwout:  lda wdig
        ora wlead
        bne pwput
        cpx #0
        bne pwnext
pwput:  lda wdig
        ora #'0'
        sta wlead
        jsr putch
pwnext: dex
        bpl pwdigit
        rts

pwtablo: .byte <1, <10, <100, <1000, <10000
pwtabhi: .byte >1, >10, >100, >1000, >10000
        else
conntext: .byte 0
connpas: .text "Pascal firmware card, slot "
        .byte 0
connssc: .text "SSC, slot "
        .byte 0
connsscm: .text "Wi-Fi, slot "
        .byte 0
connport: .text "Serial port "
        .byte 0
connportm: .text "Wi-Fi, port "
        .byte 0
conncomma: .text ", "
        .byte 0
; The names above by card or port, then cable or modem. After the text, as
; the assembler sizes a forward < or > in .byte wrongly.
connnames: .byte <connssc, >connssc, <connsscm, >connsscm
        .byte <connport, >connport, <connportm, >connportm
        endif
        endif


; showaddr: below the connection, where the link goes when it has an
; address. A Wi-Fi modem's is DIALED: and the target it dialed, as the
; command has it after ATDT and its spaces. An Uthernet II's is its address
; and port, under the connection: in 80 columns at the right edge of the row
; below the top row, and in 40 on the row below the connection, from its
; first column. It is drawn after the connection, whose rows are cleared
; first.
showaddr:
        ifdef CASSETTE
        rts
        else
        ifdef IPNET
        ldx #<ROW2
        lda #>ROW2
        jsr fullrow
        bit wide
        bpl sadraw
        lda rowwidth            ; with a row width of 0 nothing is drawn, and
        pha                     ; Y ends at the address's length
        lda #0
        sta rowwidth
        ldy #0
        jsr sadraw
        sty salen
        pla
        sta rowwidth
        sec
        sbc salen
        tay
        lda #<ROW1
        sta scr
        lda #>ROW1
        sta scr+1
sadraw: lda #0
        sta sacount
saip:   ldx sacount             ; the address, a byte at a time, then the port
        lda SHIMADDR,x
        jsr putdec
        inc sacount
        lda sacount
        cmp #4
        beq saport
        lda #'.'
        jsr putch
        jmp saip
saport: lda #':'
        jsr putch
        lda SHIMPORT+1
        sta wnum
        lda SHIMPORT
        sta wnum+1
        jmp putword
        else
        lda SHIMDIAL
        bne sahas
        rts
sahas:  ldx #<ROW2
        lda #>ROW2
        jsr fullrow
        ldx #<addrlabel
        lda #>addrlabel
        jsr textat
        ldy #FIELD
        ldx #4
saskip: lda SHIMDIAL,x
        cmp #' '
        bne satext
        inx
        bne saskip
satext: lda SHIMDIAL,x          ; in capitals, for a ][+
        beq sadone
        cmp #'a'
        bcc sacaps
        and #$DF
sacaps: jsr putch
        inx
        bne satext
sadone: rts
        endif
        endif

pcend:  .byte 0                  ; the top row's column where the PC's blanks end
        ifdef IPNET
sacount: .byte 0                ; showaddr: the address's bytes drawn
salen:  .byte 0                 ; and in 80 columns, its length
        else
addrlabel: .text "Dialed"
        .byte $3A, 0
        endif

        ifndef W5100
s9600:   .text "9600"
         .byte 0
s19200:  .text "19200"
         .byte 0
s115200: .text "115200"
         .byte 0
s230400: .text "230400"
         .byte 0
s4800:   .text "4800"
         .byte 0
s2400:   .text "2400"
         .byte 0
s1200:   .text "1200"
         .byte 0
sother:  .text "Other"
         .byte 0
; The 6551's rate bits and their text; the last entry matches any other.
; After the text, as the assembler sizes a forward < or > in .byte wrongly.
speeds: .byte $0E, <s9600, >s9600
        .byte $0F, <s19200, >s19200
        .byte $00, <s115200, >s115200
        .byte $01, <s230400, >s230400
        .byte $0C, <s4800, >s4800
        .byte $0A, <s2400, >s2400
        .byte $08, <s1200, >s1200
speedend:
        .byte $FF, <sother, >sother
        endif

; showstatus: each drive's row and bar. A read or write has its bar, and any
; other time both are drawn with no text over them. A request with no share of
; the operation, as a Full Send's check, leaves its drive's bar as it is. During
; a Full Send the host sends the drives' rows.
showop:
showstatus: jsr percent
        sta pct
        lda fsmode
        bne stbar
        ldx #<ROWD1
        lda #>ROWD1
        jsr fullrow
        lda #1
        jsr stdrive1
        ldx #<ROWD2
        lda #>ROWD2
        jsr fullrow
        lda #2
        jsr stdrive1
        jmp stbar

showdrive:
showtrack:
showprog: jsr percent
        sta pct
stbar:  lda op
        beq stplain
        cmp #OPSPEED
        beq stplain
        cmp #OPDISK
        beq stplain
        lda phi
        beq stplain
        lda fsmode
        beq stslot
        lda bardrv              ; a block module's drive, or the Disk II's
        bne stfs
        lda drive
stfs:   beq stnone
        cmp #FSDRIVES+1
        bcs stnone
        jmp fsprog
stslot: ldx drive
        dex
        cpx #2
        bcs stplain
        lda pct
        sta barpct,x
        lda #1
        jmp drawbar
stplain: lda fsmode             ; a Full Send's rows are the host's
        bne stnone
        lda #0
        ldx #0
        jsr drawbar
        lda #0
        ldx #1
        jmp drawbar
stnone: rts

; stdrive1: the row at scr for the drive in A: its operation, or IDLE.
stdrive1: sta pcsum+1
        lda #'D'
        jsr putch
        lda pcsum+1
        ora #'0'
        jsr putch
        lda #$3A
        jsr putch
        lda #' '
        jsr putch
        lda #<oidle
        sta ptr
        lda #>oidle
        sta ptr+1
        ldx pcsum+1
        lda nodisk-1,x
        beq sdidle
        cmp #2
        beq sd13
        lda #<onodisk
        sta ptr
        lda #>onodisk
        sta ptr+1
        bne sdidle
sd13:   lda #<o13sec
        sta ptr
        lda #>o13sec
        sta ptr+1
sdidle: ldx pcsum+1             ; a note in place of IDLE or EMPTY; Y is
        lda noteoff-1,x         ; the row's column
        tax
        lda notes,x
        beq sdop
        ldx pcsum+1
        lda notelo-1,x
        sta ptr
        lda notehi-1,x
        sta ptr+1
sdop:   lda pcsum+1
        cmp drive
        bne sdput
        lda op
        beq sdput
        cmp #OPCAPT
        beq sdcapt
        cmp #OPSPEED
        bcs sdput
        asl a
        tax
        lda optext,x
        sta ptr
        lda optext+1,x
        sta ptr+1
        lda vflag
        beq sdput
        lda #<overify
        sta ptr
        lda #>overify
        sta ptr+1
sdput:  jmp puttext
sdcapt: ldx #<ocapt
        lda #>ocapt
        jmp textat

; drawbar: drive X + 1's bar, with the track and sector over it when A is
; nonzero, or FAILED after the drive's operation failed, and the percentage
; at the right edge. A drive with no share yet and no text has an empty row.
drawbar: sta barover
        stx barx
        lda barfail,x           ; FAILED is drawn as the track and sector are
        ora barover
        sta barover
        lda barrowlo,x
        sta scr
        lda barrowhi,x
        sta scr+1
        lda barpct,x
        ora barover
        bne dbdraw
        lda #$FF
        sta bardrawn,x
        jmp clrscr
dbdraw: ldy barpct,x
        lda barcelltab,y
        bit wide
        bpl dbtop
        asl a
dbtop:  sta bartop
        ldy #BARCELLS
        bit wide
        bpl dbwidth
        ldy #BARCELLS*2
dbwidth: sty barwidth
        lda barover
        beq dbcells
        lda bartop
        cmp bardrawn,x
        beq dbover
dbcells: lda bartop
        sta bardrawn,x
        sta barcells
        ldy #0
dbcell: lda #' '
        cpy bartop
        bcc dbput
        lda #'.'
dbput:  jsr putch
        cpy barwidth
        bne dbcell
        lda barover
        beq dbtext
dbover: ldx barx
        jsr barlen              ; the text centered over the bar
        sta barlength
        cmp barlast,x
        sta barlast,x
        bcs dbkeep              ; a shorter text leaves the old one's ends,
        jmp dbcells             ; so the cells are drawn again first
dbkeep: lda bartop
        sta barcells
        lda barwidth
        sec
        sbc barlength
        lsr a
        tay
        ldx barx
        jsr bartext
dbtext: lda #0
        sta barcells
        ldy barwidth
dbspace: lda #' '
        jsr putch
        cpy rowwidth
        bne dbspace
        ldx barx
        lda rowwidth
        sec
        sbc #2
        tay
        lda barpct,x
        cmp #10
        bcc dbpct2
        dey
        cmp #100
        bcc dbpct2
        dey
dbpct2: jsr putdec
        lda #'%'
        jmp putch

; bartext: from Y, FAILED when barfail at X is set, a block module's B and
; its block, or the track and sector: a capture's T07 or T07.25, a verify's
; T07, or T07 S05.
bartext: lda barfail,x
        beq bttrack
        ldx #<ofailed
        lda #>ofailed
        jmp textat
bttrack: lda bardrv
        beq btdisk
        lda #'B'
        jsr putch
        jmp putblknum
btdisk: lda #'T'
        jsr putch
        lda track
        jsr putdec2
        lda op                  ; a capture's quarter, as .25, .50 or .75
        cmp #OPCAPT
        beq btquart
        lda vflag
        bne btdone
        lda #' '
        jsr putch
        lda #'S'
        jsr putch
        lda sector
        jmp putdec2
btquart: ldx sector
        beq btdone
        lda #'.'
        jsr putch
        ldx sector
        lda qtens-1,x
        jsr putch
        lda #'5'
        ldx sector
        cpx #2
        bne btq5
        lda #'0'
btq5:   jmp putch
btdone: rts

; putblknum: barblk in decimal, four digits.
putblknum: lda barblk
        sta pcsum
        lda barblk+1
        sta pcsum+1
        ldx #3
pbdigit: lda #'0'
        sta tmp2
pbsub:  lda pcsum
        sec
        sbc pbtablo,x
        sta tmp
        lda pcsum+1
        sbc pbtabhi,x
        bcc pbput
        sta pcsum+1
        lda tmp
        sta pcsum
        inc tmp2
        bne pbsub
pbput:  lda tmp2
        jsr putch
        dex
        bpl pbdigit
        rts

pbtablo: .byte <1, <10, <100, <1000
pbtabhi: .byte >1, >10, >100, >1000

; fsprog: drive A's progress on its Full Send row, after the host's text:
; from column FSPCOL in 40 columns, and in 80 from the row's middle with a bar.
; Then the percentage at the row's end.
fsprog: sta fspdrv
        clc
        adc #FSDRIVE0-1
        tax
        lda fsrowlo,x
        sta scr
        lda fsrowhi,x
        sta scr+1
        lda #0
        sta barcells
        ldy #FSPCOL
        bit wide
        bpl fpclear
        ldy #FSPCOL80
fpclear: lda #' '
        jsr putch
        cpy rowwidth
        bne fpclear
        ldy #FSPCOL
        bit wide
        bpl fptext
        ldy #FSPCOL80
fptext: ldx fspdrv
        dex
        jsr bartext
        bit wide
        bpl fppct
        ldy #FSBAR80
        lda #'['
        jsr putch
        lda pct                 ; a cell a 4%
        lsr a
        lsr a
        clc
        adc #FSBAR80+1
        sta barcells
fpcell: lda #' '
        cpy barcells
        bcc fpput
        lda #'.'
fpput:  jsr putch
        cpy #FSBAR80+FSCELLS+1
        bne fpcell
        lda #0
        sta barcells
        lda #']'
        jsr putch
fppct:  lda rowwidth
        sec
        sbc #2
        tay
        lda pct
        cmp #10
        bcc fppct2
        dey
        cmp #100
        bcc fppct2
        dey
fppct2: jsr putdec
        lda #'%'
        jmp putch

fspdrv: .byte 0

; barlen: the length in A of the text drawbar puts over drive X + 1's bar:
; FAILED, a capture's T07 or T07.25, a verify's T07, or T07 S05.
barlen: lda barfail,x
        bne bl6
        lda op
        cmp #OPCAPT
        bne blread
        lda sector
        bne bl6
bl3:    lda #3
        rts
blread: lda vflag
        bne bl3
        lda #7
        rts
bl6:    lda #6
        rts

barrowlo: .byte <ROWB1, <ROWB2
barrowhi: .byte >ROWB1, >ROWB2
barpct:  .byte 0, 0             ; each drive's percentage
barover: .byte 0
barlength: .byte 0              ; the length of the text over the bar
barlast: .byte 0, 0             ; each drive's text length when last drawn
barx:    .byte 0
bartop:  .byte 0
barcells: .byte 0               ; putch inverts left of this column
bardrawn: .byte $FF, $FF        ; each bar's cells filled when last drawn
barfail: .byte 0, 0, 0, 0, 0, 0, 0, 0 ; each drive's last operation failed, until its next
bardrv:  .byte 0                ; a block module's Full Send drive, while it reads one
barblk:  .word 0                ; and the block
barwidth: .byte BARCELLS
; The cells filled at each percentage.
barcelltab:
        .byte 0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6
        .byte 7, 7, 7, 8, 8, 8, 9, 9, 9, 10, 10, 10, 11, 11, 11, 12, 12, 12, 13, 13
        .byte 14, 14, 14, 15, 15, 15, 16, 16, 16, 17, 17, 17, 18, 18, 18, 19, 19, 19, 20, 20
        .byte 21, 21, 21, 22, 22, 22, 23, 23, 23, 24, 24, 24, 25, 25, 25, 26, 26, 26, 27, 27
        .byte 28, 28, 28, 29, 29, 29, 30, 30, 30, 31, 31, 31, 32, 32, 32, 33, 33, 33, 34, 34
        .byte 35

stdrive:  .text " D"
          .byte 0
sttrack:  .byte $2C
          .text " T"
          .byte 0
stsector: .byte $2C
          .text " S"
          .byte 0

optext: .word oidle, oread, owrite, oformat

oidle:   .text "Idle"
         .byte 0
onodisk: .text "Empty or no recognized sectors"
         .byte 0
o13sec:  .text "13-sector disk"
         .byte 0
oread:   .text "Reading"
         .byte 0
owrite:  .text "Writing"
         .byte 0
oformat: .text "Formatting"
         .byte 0
overify: .text "Verifying"
         .byte 0
ocapt:   .text "Capturing"
         .byte 0
qtens:   .text "257"            ; a quarter's tens digit
ofailed: .text "Failed"
         .byte 0

; percent: the whole operation's percentage in A, plo plus index / count of
; the way from plo to phi, or plo with no count. Y is overwritten.
percent: lda #0
        sta pcsum
        sta pcsum+1
        ldx index
        beq pcdiv
pcmul:  lda phi
        sec
        sbc plo
        clc
        adc pcsum
        sta pcsum
        bcc pcmnext
        inc pcsum+1
pcmnext: dex
        bne pcmul
pcdiv:  ldx #0
        lda count
        beq pctdone
pcsub:  lda pcsum
        sec
        sbc count
        tay
        lda pcsum+1
        sbc #0
        bcc pctdone
        sta pcsum+1
        sty pcsum
        inx
        bne pcsub
pctdone: txa
        clc
        adc plo
        rts

; fullrow: scr at the row whose address is in X (low) and A (high), and the
; whole row cleared. Y is 0.
fullrow: stx scr
        sta scr+1
        ; falls through

; clrscr: the row at scr cleared. Y is 0, and X is kept.
clrscr: ldy #39
        lda #$A0
frclear: sta (scr),y
        dey
        bpl frclear
        bit wide
        bpl frdone
        sta PAGE2ON
        ldy #39
fraux:  sta (scr),y
        dey
        bpl fraux
        sta PAGE2OFF
frdone: ldy #0
        rts

; showpc: the title and the PC: waiting for its first reply, connected, or how
; long since its last reply.
showpc: lda #<ROW0
        sta scr
        lda #>ROW0
        sta scr+1
        ldy #0
        ldx #<titletxt
        lda #>titletxt
        jsr textat
        lda #$3A
        jsr putch
        lda #' '
        jsr putch
        ifdef CASSETTE
        lda silent
        bne spquiet
        endif
        ldx pcflag
        lda pctexthi,x
        pha
        lda pctextlo,x
        tax
        pla
        jsr textat
; spblank: the row at scr blank from Y to pcend.
spblank: cpy pcend
        bcs spdone
        lda #' '
        jsr putch
        jmp spblank
spdone: rts

        ifdef CASSETTE
spquiet: ldx #<pcnone
        lda #>pcnone
        jsr textat
        lda silent
        jsr putdec
        lda #'S'
        jsr putch
        jmp spblank
        endif

pctextlo: .byte <pcwait, <pcconn, <pcconn, <pcnone, <pcnone
pctexthi: .byte >pcwait, >pcconn, >pcconn, >pcnone, >pcnone

        ifdef CASSETTE
; pcok: a reply arrived. The line is drawn again only when it changes, as a
; command's reply follows. A first reply, or one after a silence, is a new
; connection, which starts with no error. A first reply also starts with empty
; bars, as the last PC's percentages no longer apply.
pcok:   lda pcflag
        bne pcback
        lda #0
        sta barpct
        sta barpct+1
        sta barfail
        sta barfail+1
        jsr stplain
        jmp pcnew
pcback: lda silent
        beq pcsame
pcnew:  lda #1
        sta pcflag
        lda #0
        sta silent
        sta err
        jsr showerr
        jmp showpc
pcsame: rts

; nopc: a second with no reply. The host ends its session after a few
; seconds with no packet, so after PCGONE of them the PC is gone: the label
; of its operation and the bars are cleared, and the PC is waited for again.
; Before a first reply there is no silence to count.
nopc:   lda pcflag
        beq npdraw
        inc silent
        lda silent
        cmp #PCGONE
        bcc npdraw
        lda #0
        sta pcflag
        sta silent
        jsr clrlabel
        lda #0                  ; and so are its operation and the bars
        sta op
        sta barpct
        sta barpct+1
        jsr stplain
        lda fsmode              ; a session with no PC is over
        beq nplog
        jsr fsleave
nplog:  jsr lostlog             ; and the history has the PC's leaving
npdraw: jmp showpc
        else

; pcback: a packet or a resync arrived, so the PC is there. The row is drawn
; only when that is new. It is called where the PC doesn't send, as a byte
; that arrives during the drawing is lost: after a packet, a resync, or a
; Hello, ahead of each Acknowledge, and in a pause.
pcback: lda pcflag
        cmp #PCHERE
        beq pcsame
        lda #PCHERE
        sta pcflag
        lda #0
        sta pclost
        jmp grdraw
pcsame: rts
        endif

; lostlog: the history's line for a PC that stopped replying, with --:-- for
; the time, as the Apple has no clock. It is drawn from here, as PKTBUF can
; have a request being served.
lostlog: jsr logroll
        ldx #<losttxt
        lda #>losttxt
        jmp textat

losttxt: .text "--:-- Link lost: no reply from the PC"
        .byte 0

pcwait: .text "Waiting"
        .byte 0
pcconn: .text "Connected"
        .byte 0
pcnone: .text "No reply "       ; and the seconds in the cassette build
        .byte 0
        ifndef CASSETTE
fslost: .text "Send ended incomplete"
        .byte 0
        endif

; showerr: the last operation's error, as ERROR: WRITE-PROTECTED DISK IN D2 or
; ERROR: BAD DATA D2, T17, S5, or the row cleared when it succeeded. During a
; Full Send the row is drive 7's, and each drive's row has its result.
showerr: lda fsmode
        bne sedone
        ldx #<ROWER
        lda #>ROWER
        jsr fullrow
        lda err
        beq sedone
        ldx #<ertext
        lda #>ertext
        jsr textat
        lda err
        lsr a
        lsr a
        lsr a
        cmp #errtextend-errtext
        bcc seknown
        lda #0
seknown: tax
        lda errtext,x
        sta ptr
        lda errtext+1,x
        sta ptr+1
        jsr puttext
        lda err                 ; write protection is the disk's: its drive
        cmp #ERRPROTECT
        bne senotwp
        lda drive
        jmp putdec
senotwp: cmp #ERRNOTFND          ; a sector that cannot be read or verified:
        bcc sedone              ; where it is, as the status row has it
        cmp #ERRLINK
        bcs sedone
        ldx #<stdrive
        lda #>stdrive
        jsr textat
        lda drive
        jsr putdec
        ldx #<sttrack
        lda #>sttrack
        jsr textat
        lda track
        jsr putdec2
        ldx #<stsector
        lda #>stsector
        jsr textat
        lda sector
        jmp putdec
sedone: rts
; The error codes are $10 apart, so the code shifted right three times is
; the index of its text's address; the first entry is for any other code.
ertext:  .text "Error"
         .byte $3A, $20, 0

errtext: .word eother, eprotect, enotfnd, edata, everify, elink, edrive, echanged
errtextend:

eother:   .text "Failed"
          .byte 0
eprotect: .text "Write-protected disk in D"
          .byte 0
enotfnd:  .text "No sector"
          .byte 0
edata:    .text "Bad data"
          .byte 0
everify:  .text "Verify failed"
          .byte 0
elink:    .text "Link data damaged"
          .byte 0
edrive:   .text "No such drive"
          .byte 0
echanged: .text "Disk changed"
          .byte 0

; dolabel: the host's text for the user's operation across the label row,
; then Ready again.
dolabel: jsr clrlabel
lbtext: cpy lenlo
        beq lbdone
        cpy rowwidth
        beq lbdone
        lda PKTBUF,y
        jsr putch
        jmp lbtext
lbdone: jmp main

; donote: the host's note for a drive, drawn on its row in place of IDLE or
; EMPTY OR NO RECOGNIZED SECTORS until another note replaces it: the drive,
; then at most NOTELEN characters. An empty text clears the note. Then Ready
; again.
donote: ldx PKTBUF
        dex
        cpx #2
        bcs ntdone
        lda noteoff,x
        tax                     ; X: the note's first character in notes
        ldy #1                  ; Y: the text's first character in the packet
ntcopy: cpy lenlo
        bcs ntend
        cpy #NOTELEN+1
        bcs ntend
        lda PKTBUF,y
        sta notes,x
        inx
        iny
        bne ntcopy              ; always
ntend:  lda #0
        sta notes,x
        jsr showstatus
ntdone: jmp main

; clrlabel: the label row cleared. Y is 0.
clrlabel: ldx #<ROWLB
        lda #>ROWLB
        jmp fullrow

; dolog: the PC's line drawn at the top of the history (logdraw). Then Ready
; again.
dolog:  jsr logdraw
        lda PKTBUF+2            ; ERR: the last operation's drive failed
        cmp #'E'
        bne lgmain
        lda PKTBUF+3
        cmp #'R'
        bne lgmain
        lda PKTBUF+4
        cmp #'R'
        bne lgmain
        ldx drive
        dex
        cpx #2
        bcs lgmain
        lda #1
        sta barfail,x
        lda fsmode
        bne lgmain
        lda #0
        jsr drawbar
lgmain: jmp main

; logdraw: the history moved down a row, its last line dropped, and the line
; in PKTBUF at its top: the time as HH:MM, then the text to lenlo.
logdraw: jsr logroll
        lda PKTBUF
        jsr put2
        lda #':'
        jsr putch
        lda PKTBUF+1
        jsr put2
        lda #' '
        jsr putch
        ldx #2
lgtext: cpx lenlo
        beq lgdone
        cpy rowwidth
        beq lgdone
        lda PKTBUF,x
        jsr putch
        inx
        bne lgtext
lgdone: rts

; logroll: the history moved down a row and its top row cleared, with scr at
; it and Y 0.
logroll: ldx #LOGROWS-1
lgscroll: lda logrowlo-1,x
        sta ptr
        lda logrowhi-1,x
        sta ptr+1
        jsr rowat
        ldy #39
lgcopy: lda (ptr),y
        sta (scr),y
        dey
        bpl lgcopy
        bit wide
        bpl lgnext
        sta PAGE2ON
        ldy #39
lgaux:  lda (ptr),y
        sta (scr),y
        dey
        bpl lgaux
        sta PAGE2OFF
lgnext:
        dex
        bne lgscroll
        ldx logrowlo
        lda logrowhi
        jmp fullrow

; put2: A, 0 to 99, as two digits from Y. X is overwritten.
put2:   ldx #0
p2tens: cmp #10
        bcc p2ones
        sbc #10
        inx
        bne p2tens
p2ones: sta tmp2
        txa
        ora #'0'
        jsr putch
        lda tmp2
        ora #'0'
        jmp putch

; The history's lines, rows 15 to 22 of the text page.
logrowlo: .byte $A8, $50, $D0, $50, $D0, $50, $D0, $50
logrowhi: .byte $07, $04, $04, $05, $05, $06, $06, $07

; ---------------------------------------------------------------------------
; A Full Send
; ---------------------------------------------------------------------------

FSPROMPT = 0                    ; the first of Wait for key's lines, by its index in logrowlo
FSROWS   = 11                   ; Session screen's rows: the title, the counts, a line and a row a drive
FSDRIVES = 8
FSDRIVE0 = 3                    ; the first drive's row, by its index in fsrowlo
FSPCOL   = 27                   ; a drive's progress in 40 columns: T07 S05 or B0732, then the percentage
FSPCOL80 = 40                   ; and in 80, with a bar after it
FSBAR80  = 48
FSCELLS  = 25
FSTONE   = 1                    ; its tone, in PKTBUF
FSFIRST  = 2                    ; the index of its first row, as a screen over 255 bytes comes in parts
FSTEXT   = 3                    ; and the start of its rows' text

; sendkey: Key with the code in A. It is sent at the next wait for a byte, or
; for a W5100 by flush.
sendkey: sta tmp
        ldx #0
skloop: lda keyhdr,x
        jsr putb
        inx
        cpx #keyend-keyhdr
        bne skloop
        lda tmp
        jsr putb
        lda tmp
        jmp putb

keyhdr: .byte $C1, $01, $00, CMDKEY, $C1 ^ $01 ^ $00 ^ CMDKEY
keyend:

; dowaitkey: a Full Send's pause. The motor is off and a key pressed during the
; transfer is dropped, so Space means the disks in the drives now. The request's
; first byte is nonzero while a line is typed, and every key is sent; the lines
; follow it. The prompt is drawn on the history's rows, which a Full Send
; keeps blank, and they are cleared again once a key is sent.
dowaitkey: jsr motoroff
        lda #OPDISK
        sta op
        jsr showop
        sta $C010
        lda PKTBUF
        sta wkany
        ifndef CASSETTE
        lsr inpkt
        endif
        lda #1
        sta left
        lda #FSPROMPT
        sta sbyte
wkline: ldx sbyte
        jsr fsrow
wkchar: ldx left
        cpx lenlo
        bcs wksec
        inc left
        lda PKTBUF,x
        beq wknext
        jsr putch
        jmp wkchar
wknext: inc sbyte
        jmp wkline
wksec:  lda #WKROUNDS
        sta tries
wkagain: jsr wkwait
        bcc wknone
        ifndef CASSETTE
        cmp #$9B
        bne wknoesc
        ldx pcflag
        cpx #PCSILENT
        bcc wknoesc
        jmp escape
wknoesc:
        endif
        ldx wkany
        bne wkkey
        cmp #$A0
        beq wkkey
        cmp #$B1
        beq wkkey
        cmp #$B2
        beq wkkey
        cmp #$D6
        beq wkkey
        cmp #$F6
        bne wkprefq
        lda #$D6
        bne wkkey
wkprefq: cmp #$D0
        beq wkkey
        cmp #$F0
        bne wkquitq
        lda #$D0
        bne wkkey
wkquitq:
        cmp #$F1
        beq wkquit
        cmp #$D1
        bne wkagain
wkquit: lda #$D1
        bne wkkey
wknone: lda #0
        jsr sendkey
        ifdef BUFFERED
        jsr flush
        endif
        jmp wksec
wkkey:  jsr sendkey
        jsr fsclear
        jmp main

; wkwait: the keyboard and the PC, for `tries` rounds: a key in A with the
; carry set, or the carry clear with none. The PC doesn't send a packet in a
; pause, so a packet's first byte is a new connection's, and the pause ends as
; for a Hello. A resync ends it with a Ready, and a Cancel as elsewhere.
wkwait: lda $C000
        bpl wkhost
        sta $C010
        sec
        rts
wkhost:
        ifdef CASSETTE
        lda #10
        jsr delayms
        else
        jsr pollbyte
        bcc wkidle
        cmp #$DF
        bne wkncan
        jmp cancel
wkncan: cmp #$DE
        beq wkend
        cmp #$C1
        beq wkhello
        jsr pcback              ; a heartbeat starts the PC's silence again
        lda #0
        sta waited
        beq wkwait              ; always
wkhello: jsr fsclear
        jmp dohello
wkend:  jsr fsclear
        jmp resync
wkidle:
        ifdef NETWORK
        lda #PASPOLLS
        else
        ifdef W5100
        lda #1
        else
        lda #WKPOLLS
        bit SHIMPAS
        bpl wkquiet
        lda #PASPOLLS
wkquiet:
        endif
        endif
        clc
        adc wkpolls
        sta wkpolls
        bcc wkcount
        ldx slotx
        jsr gbround
wkcount:
        ifdef BUFFERED
        inc tmo
        bne wkwait
        else
        lda #1
        bit SHIMPAS
        bpl wkadd
        lda #WKPAS
wkadd:  clc
        adc tmo
        sta tmo
        bcc wkwait
        endif
        ifdef W5100
        lda tries
        and #$1F
        bne wkround
        jsr wzcheck
wkround:
        endif
        endif
        dec tries
        bne wkwait
        clc
        rts

wkany:  .byte 0                 ; nonzero while a line is typed

; doscreen: the Session screen's rows, its tone, and Ready again. A session's
; first screen saves the history's rows in KHIST and blanks them, as a line
; there has no heading during a Full Send; fsleave draws them again.
doscreen: lda PKTBUF
        beq dsstore
        lda fsmode
        bne dsstore
        lda #0
        sta barpct
        sta barpct+1
        jsr khcopy
        jsr fsclear
        lda #1
        sta fssaved
dsstore: lda PKTBUF
        sta fsmode
        bne dsdraw
        jsr fsleave
        jmp main
dsdraw: jsr fschrome
        lda #FSTEXT
        sta left
        lda PKTBUF+FSFIRST
        sta sbyte
dsrow:  ldx sbyte
        lda fsrowhi,x
        pha
        lda fsrowlo,x
        tax
        pla
        jsr fullrow
        sty dscol
dschar: ldx left
        cpx lenlo
        bcs dssound
        inc left
        lda PKTBUF,x
        beq dsrown
        bpl dsplain
        and #$7F                ; a high bit is inverse
        ldy rowwidth
        sty barcells
dsplain: ldy dscol
        jsr putch
        sty dscol
        ldy #0
        sty barcells
        jmp dschar
dsrown: inc sbyte
        lda sbyte
        cmp #FSROWS
        bne dsrow
dssound: jsr fssound
        jmp main

; The rows of the Session screen: the title, the counts, a line, and each
; drive's row and map.
dscol:  .byte 0
fsrowlo: .byte <ROWLB, $80, $00, $80, $28, $A8, $28, $A8, $28, $A8, $28
fsrowhi: .byte >ROWLB, $06, $07, $07, $04, $04, $05, $05, $06, $06, $07

; fsclear: the rows a Full Send draws on cleared, and the label and history's.
fsclear: ldx #LOGROWS-1
fcclear: jsr fsrow
        dex
        bpl fcclear
        rts

; fsleave: back to the standard screen: the session's rows cleared, the
; history saved when the session began drawn again, and the heading, keys and
; drives drawn, with the bars empty.
fsleave: lda fssaved
        beq flnosave
        jsr khshow
flnosave: lda #0
        sta fssaved
        sta fsmode
        sta op                  ; no bar after the session from its last read
        sta barpct
        sta barpct+1
        sta sbyte
flrow:  ldx sbyte
        lda fsrowhi,x
        pha
        lda fsrowlo,x
        tax
        pla
        jsr fullrow
        inc sbyte
        lda sbyte
        cmp #FSROWS
        bne flrow
        jsr fschrome
        jmp showstatus

; fschrome: the history's heading on the standard screen and the keys on the
; last row, for either screen. During a Full Send the heading's row is drive
; 8's.
fschrome: lda fsmode
        bne fcnohead
        ldx #<ROWHIST
        lda #>ROWHIST
        jsr fullrow
        ldx #<histtxt
        lda #>histtxt
        jsr textat
fcnohead: ldx #<ROWKEYS
        lda #>ROWKEYS
        jsr fullrow
        lda #<keystxt
        sta ptr
        lda #>keystxt
        sta ptr+1
        ldy #KEYSCOL
        lda fsmode
        beq fckeys80
        lda #<fskeystxt
        sta ptr
        lda #>fskeystxt
        sta ptr+1
        ldy #FSKEYSCOL
fckeys80: bit wide
        bpl fckeys
        tya
        clc
        adc #20
        tay
fckeys: jmp puttext

histtxt: .text "History"
        .byte $3A, 0
keystxt: .text "F"
        .byte $3A
        .text " Full Send   Press Esc to exit"
        .byte 0
fskeystxt: .text "V"
        .byte $3A
        .text " Verify  P"
        .byte $3A
        .text " Prefix  Q"
        .byte $3A
        .text " CassoLink"
        .byte 0

; fsrow: scr at the history row of index X, and the row cleared. Y is 0.
fsrow:  jsr rowat
        jmp clrscr

; rowat: scr at the history row of index X.
rowat:  lda logrowlo,x
        sta scr
        lda logrowhi,x
        sta scr+1
        rts

; fssound: the tone, by $C030, with the request's byte: one note for a finished
; disk, two for a duplicate, a low pair for bad sectors, four rising for an
; image that booted on the host and a buzz for one that did not. Nothing else is
; happening: the drive is not being read and the host is waiting for Ready.
fssound: lda PKTBUF+FSTONE
        beq fsndone
        cmp #5
        beq fsnboot
        cmp #6
        beq fsnfail
        cmp #4
        beq fsnprot
        cmp #2
        beq fsndup
        bcs fsnbad
        lda #40
        ldx #255
        jmp beep
fsndup: lda #40
        ldx #120
        jsr beep
        lda #27
        ldx #180
        jmp beep
fsnbad: lda #140
        ldx #80
        jsr beep
        lda #200
        ldx #60
        jmp beep
fsndone: rts
fsnprot: lda #60                ; three rising notes for a likely copy-protected disk
        ldx #100
        jsr beep
        lda #40
        ldx #120
        jsr beep
        lda #27
        ldx #160
        jmp beep

fsnboot: lda #40                ; four quick rising notes for an image that booted
        ldx #70
        jsr beep
        lda #32
        ldx #90
        jsr beep
        lda #27
        ldx #110
        jsr beep
        lda #20
        ldx #255
        jmp beep
fsnfail: lda #200               ; a low buzz, then a lower one, for an image that did not
        ldx #160
        jsr beep
        lda #240
        ldx #200
        jmp beep

; beep: X half-cycles of about 9 times A CPU cycles each.
beep:   stx tmp
        sta tmp2
        jsr slow
bpcycle:
        ifndef BUFFERED
        bit fastm
        bvc bpclick
        bit ZIPPORT5
bpclick:
        endif
        lda $C030
        ldy tmp2
bpwait: nop
        nop
        dey
        bne bpwait
        dec tmp
        bne bpcycle
        jmp fast


; ---------------------------------------------------------------------------
; Krunch
; ---------------------------------------------------------------------------

; Krunch: the Apple Pascal volume's files moved toward its start in directory
; order, which combines its free space, as the Filer's K does. The directory
; is read first, and its CRC compared with the host's, so the disk is the one
; the host checked.
;
; A file is moved a part at a time, each part the blocks up to the end of a
; track at both places: read into RAWBUF, written from streams in WSLOTS and
; read back. Only then is its entry in the directory changed, read and
; written back in the one or two sectors its first and next blocks are in.
; Until then the entry indicates the old blocks, which the copy overwrites
; only where the old and new places overlap, and the new place is free space
; or blocks of the file being moved. So when a krunch stops at any point,
; every other file is whole, and the file being moved is whole unless its
; places overlap.
;
; After the request the program reads nothing from the host but a Cancel,
; between files, so a link that drops doesn't stop it.
;
; While it runs, the history's rows have a map of the volume's blocks, as at
; kmapshow, with each part's blocks drawn as they are read and
; written, and a moved file's old blocks drawn as free once its entry is
; written.
KMAPROWS = 7                    ; the block map's rows, the history's first seven
KMAPCOLS = 40                   ; and its cells in a row, two columns each in 80 columns
KMAPEND  = KMAPROWS * KMAPCOLS  ; its cells, a 140 KB disk's blocks
KMAPPAST = KMAPEND + 1          ; the first block a part can't end at in the map
KSDONE   = 0                    ; a block in its final place: its character in inverse
KSMOVE   = 1                    ; a file's block to move: its character, or # for a space
KCFILL   = $A3                  ; that #
KCFREE   = $AE                  ; a free block: .
KCREAD   = $52                  ; a block being read: a flashing R
KCWRITE  = $57                  ; a block being written: a flashing W
KCOFF    = $A0                  ; a block past the volume's end: a space
KCINVSP  = $20                  ; an inverse space
KLEGCOL80 = 15                 ; the legend's column in 80 columns, centered
KNAMEAT  = 6                    ; a directory entry's name length, then its name
KNAMEMAX = 15                   ; the characters a name has at most

dokrunch: jsr modoff           ; the disk buffers, and the module on them
        lda PKTBUF+1
        sta kcrc
        lda PKTBUF+2
        sta kcrc+1
        lda #0
        sta PKTBUF+1            ; track 0, no sectors, and 0 to 100%
        sta PKTBUF+2
        sta PKTBUF+3
        sta kfiles
        sta kmoved
        sta kmoved+1
        lda #100
        sta PKTBUF+4
        lda #OPREAD
        jsr begin
        bcs krend
        jsr protected
        bcs krend
        jsr kchclear
        jsr krdir
        bcs krend
        jsr krplan
        bcs krend
        jsr krprog              ; the request was taken
        jsr kmapshow
        lda #1
        sta kslot
krfile: lda kcnt
        cmp kslot
        bcc krend
        jsr krentry
        bcs krend
        inc kslot
        jmp krfile
krend:  jsr kmapoff
        lda kfiles              ; the status has the files moved
        sta index
        jmp opdone

; krdir: the directory's eight sectors read from track 0 and decoded in
; order, each entry's first and next blocks into the tables, the file count
; into kcnt and the volume's blocks into keov. The carry is set, with err, when a sector doesn't read,
; the CRC differs from the host's, or the count is past 77.
krdir:  ldx #7
krdlist: lda blkphys+4,x        ; blocks 2 to 5
        sta PKTBUF+3,x
        dex
        bpl krdlist
        lda #8
        sta count
        jsr readtrack
        bcs krdfail
        lda #0
        sta crclo
        sta crchi
        sta kfield
        sta kentry
        sta kj
krdsec: ldx kj
        lda blkphys+4,x
        sta sector
        jsr rawslot
        jsr decodesec
        ldy #0
krdbyte: lda SECBUF,y
        jsr crcupd
        jsr krdfield
        iny
        bne krdbyte
        inc kj
        lda kj
        cmp #8
        bne krdsec
        lda crclo
        cmp kcrc
        bne krdchg
        lda crchi
        cmp kcrc+1
        bne krdchg
        lda kcnthi
        bne krdbad
        lda kcnt
        cmp #78                 ; 77 entries at most
        bcs krdbad
        clc
        rts
krdchg: lda #ERRCHANGED
        sta err
        sec
        rts
krdbad: lda #ERRDATA
        sta err
krdfail: sec
        rts

; krdfield: the directory byte at SECBUF,Y, byte kfield of entry kentry: the
; volume's blocks and file count from the volume's entry, and each file's
; first and next blocks and, by krname, its name. Y isn't modified.
krdfield: lda SECBUF,y
        ldx kentry
        bne kfent
        ldx kfield
        cpx #14
        bne kfeovhi
        sta keov
kfeovhi: cpx #15
        bne kfcntlo
        sta keov+1
kfcntlo: cpx #16
        bne kfcount
        sta kcnt
kfcount: cpx #17
        bne kfstep
        sta kcnthi
        jmp kfstep
kfent:  ldx kfield
        beq kff0
        dex
        beq kff1
        dex
        beq kff2
        dex
        beq kff3
        jsr krname
        jmp kfstep
kff0:   ldx kentry
        sta KFLO,x
        jmp kfstep
kff1:   ldx kentry
        sta KFHI,x
        jmp kfstep
kff2:   ldx kentry
        sta KNLO,x
        jmp kfstep
kff3:   ldx kentry
        sta KNHI,x
kfstep: inc kfield
        lda kfield
        cmp #26                 ; an entry's bytes
        bne kfdone
        lda #0
        sta kfield
        inc kentry
kfdone: rts

; krname: the directory byte in A, byte kfield of entry kentry, of a file the
; volume counts: its name's length, or a character of its name, put in KCHAR
; at the block of its place in the name when the file has that block and the
; map has its cell. Y isn't modified.
krname: sty kny
        ldx kcnthi
        bne krndone
        ldx kentry
        cpx kcnt
        beq krnfile
        bcs krndone
krnfile: ldy kfield
        cpy #KNAMEAT
        bne krnchar
        sta knlen
        jmp krndone
krnchar: pha
        tya
        sec
        sbc #KNAMEAT+1          ; the character's place in the name
        bcc krnpop
        cmp #KNAMEMAX
        bcs krnpop
        cmp knlen
        bcs krnpop
        clc
        adc KFLO,x
        sta kcb
        lda KFHI,x
        adc #0
        sta kcb+1
        lda kcb                 ; a block of the file's
        cmp KNLO,x
        lda kcb+1
        sbc KNHI,x
        bcs krnpop
        lda kcb                 ; and of the map's
        cmp #<KMAPEND
        lda kcb+1
        sbc #>KMAPEND
        bcs krnpop
        pla
        and #$7F                ; in capitals, and ? for a control character
        cmp #$60
        bcc krnupper
        and #$5F
krnupper: cmp #' '
        bcs krnput
        lda #'?'
krnput: jsr kchput
        jmp krndone
krnpop: pla
krndone: ldy kny
        rts

; krplan: ktotal, the blocks the krunch moves, with each entry checked: its
; next block past its first, and its first not before the end of the file
; ahead of it. kat is then the first data block. The carry is set, with
; ERRDATA, when an entry fails.
krplan: lda #0
        sta ktotal
        sta ktotal+1
        jsr krfirst
        lda #1
        sta kslot
kpnext: lda kcnt
        cmp kslot
        bcc kpdone
        jsr krlength
        bcc kpbad
        ora kblocks
        beq kpbad
        ldx kslot
        lda KFLO,x
        cmp kat
        lda KFHI,x
        sbc kat+1
        bcc kpbad
        jsr krstays
        beq kpstay
        clc
        lda ktotal
        adc kblocks
        sta ktotal
        lda ktotal+1
        adc kblocks+1
        sta ktotal+1
kpstay: jsr krpast
        inc kslot
        jmp kpnext
kpdone: jsr krfirst
        clc
        rts
kpbad:  lda #ERRDATA
        sta err
        sec
        rts

; krfirst: kat at the first data block, 6.
krfirst: lda #6
        sta kat
        lda #0
        sta kat+1
        rts

; krlength: kblocks, entry kslot's length, with A its high byte. The carry is
; clear when its next block is before its first.
krlength: ldx kslot
        sec
        lda KNLO,x
        sbc KFLO,x
        sta kblocks
        lda KNHI,x
        sbc KFHI,x
        sta kblocks+1
        rts

; krstays: Z set when entry kslot starts at kat.
krstays: ldx kslot
        lda KFLO,x
        cmp kat
        bne ksdone
        lda KFHI,x
        cmp kat+1
ksdone: rts

; krpast: kat past entry kslot's new place.
krpast: clc
        lda kat
        adc kblocks
        sta kat
        lda kat+1
        adc kblocks+1
        sta kat+1
        rts

; krentry: entry kslot moved to kat, when it starts past it, then kat past
; it. A Cancel is taken after a moved file's entry is written. The carry is
; set, with err, when a read or write fails.
krentry: jsr krlength
        jsr krstays
        beq kestay
        ldx kslot
        lda KFLO,x
        sta ksrc
        lda KFHI,x
        sta ksrc+1
        lda kat
        sta kdst
        lda kat+1
        sta kdst+1
        lda kblocks
        sta kleft
        lda kblocks+1
        sta kleft+1
kepart: lda kleft
        ora kleft+1
        beq keentry
        jsr krpart
        bcs kefail
        jsr krprog
        jmp kepart
keentry: jsr krdirent
        bcs kefail
        inc kfiles
        jsr kmapfree
        jsr pollcancel
kestay: jsr krpast
        clc
kefail: rts

; krpart: the next part of the move, up to the end of a track at ksrc and at
; kdst, or kleft blocks: read from ksrc's track, then written at kdst's and
; read back. ksrc, kdst and kmoved step on and kleft down by its blocks. The
; carry is set, with err, when a read or write fails.
krpart: lda ksrc
        and #7
        sta ksoff
        lda kdst
        and #7
        sta kdoff
        lda #8
        sec
        sbc ksoff
        sta klen
        lda #8
        sec
        sbc kdoff
        cmp klen
        bcs kpkeep
        sta klen
kpkeep: lda kleft+1
        bne kpread
        lda kleft
        cmp klen
        bcs kpread
        sta klen
kpread: lda ksoff
        jsr kplist
        lda ksrc
        ldx ksrc+1
        jsr ktrack
        sta track
        lda #OPREAD
        sta op
        jsr seek
        jsr kshow
        lda #KCREAD
        jsr kmarksrc
        jsr readtrack
        bcc kpframe
        rts                     ; the carry set, with err
kpframe: lda #KSMOVE
        jsr kmarksrc
        lda #0
        sta kidx
kpslot: lda ksoff              ; each destination sector's stream, from
        asl a                   ; the source sector in its place
        clc
        adc kidx
        tax
        lda blkphys,x
        asl a
        clc
        adc #>RAWBUF
        sta kpage
        lda kdoff
        asl a
        clc
        adc kidx
        tax
        lda blkphys,x
        sta sector
        lda kpage
        jsr mkslot
        inc kidx
        lda kidx
        lsr a
        cmp klen
        bne kpslot
        lda kdoff
        jsr kplist
        lda kdst
        ldx kdst+1
        jsr ktrack
        sta track
        lda #KCWRITE
        jsr kmarkdst
        jsr kwrite
        bcs kpfail
        jsr kmovechars
        lda #KSDONE
        jsr kmarkdst
        clc
        lda kmoved
        adc klen
        sta kmoved
        bcc kpstep1
        inc kmoved+1
kpstep1: clc
        lda ksrc
        adc klen
        sta ksrc
        bcc kpstep2
        inc ksrc+1
kpstep2: clc
        lda kdst
        adc klen
        sta kdst
        bcc kpstep3
        inc kdst+1
kpstep3: sec
        lda kleft
        sbc klen
        sta kleft
        bcs kpdone2
        dec kleft+1
kpdone2: clc
kpfail: rts

; kplist: PKTBUF+3 on, the sectors of klen blocks from block A of a track,
; two a block, and count.
kplist: asl a
        tax
        ldy #0
kplsec: lda blkphys,x
        sta PKTBUF+3,y
        inx
        iny
        tya
        lsr a
        cmp klen
        bne kplsec
        sty count
        rts

; ktrack: the track of the block in A, low byte, and X, high byte, in A.
ktrack: stx tmp
        lsr tmp
        ror a
        lsr a
        lsr a
        rts

; kwrite: the sectors listed from PKTBUF+3, count of them, written on `track`
; from their streams in WSLOTS and read back, up to three times. The carry is
; set, with err and sector, when the last attempt fails.
kwrite: lda #OPWRITE
        sta op
        jsr seek
        lda #3
        sta ktries
kwtry:  lda #ERRNONE
        sta err
        jsr kshow
        jsr writepass
        bcs kwnext
        lda #1                  ; VERIFYING, as startverify draws it
        sta vflag
        jsr kshow
        jsr verifysecs
        jsr endverify
        bcc kwdone
kwnext: dec ktries
        bne kwtry
        sec
kwdone: rts

; krdirent: entry kslot's first block set to kat and its next block to kat
; plus kblocks, in the one or two directory sectors those four bytes are in:
; read, changed, written back and read back. The carry is set, with err, when
; that fails.
krdirent: lda #0
        sta kpos
        sta kpos+1
        ldx kslot
kdpos:  clc                     ; kpos: the entry's offset, 26 bytes a slot
        lda kpos
        adc #26
        sta kpos
        bcc kdposnext
        inc kpos+1
kdposnext: dex
        bne kdpos
        lda kat
        sta kpatch
        lda kat+1
        sta kpatch+1
        clc
        lda kat
        adc kblocks
        sta kpatch+2
        lda kat+1
        adc kblocks+1
        sta kpatch+3
        lda kpos+1              ; the directory sectors of kpos and kpos + 3
        sta kdsec
        clc
        lda kpos
        adc #3
        lda kpos+1
        adc #0
        sta kdsec+1
        ldx kdsec
        lda blkphys+4,x
        sta PKTBUF+3
        lda #1
        sta count
        ldx kdsec+1
        cpx kdsec
        beq kdread
        lda blkphys+4,x
        sta PKTBUF+4
        inc count
kdread: lda #0
        sta track
        lda #OPREAD
        sta op
        jsr seek
        jsr kshow
        jsr readtrack
        bcs kdfail
        ldx kdsec
        jsr kdpatch
        ldx kdsec+1
        cpx kdsec
        beq kdwrite
        jsr kdpatch
kdwrite: jmp kwrite             ; the sectors as listed for the read
kdfail: rts

; kdpatch: directory sector X, as read into RAWBUF, decoded, with the bytes of
; kpatch put in at kpos where they fall in it, and encoded into its stream.
kdpatch: stx kj
        lda blkphys+4,x
        sta sector
        jsr rawslot
        jsr decodesec
        ldy #0
kdpbyte: tya
        clc
        adc kpos
        tax
        lda kpos+1
        adc #0
        cmp kj
        bne kdpnext
        lda kpatch,y
        sta SECBUF,x
kdpnext: iny
        cpy #4
        bne kdpbyte
        jsr encode
        lda #>WRAUX
        jmp mkslot

; decodesec: the raw sector at (dst) and (dstp) decoded into SECBUF, as
; sendsector decodes it.
decodesec: ldy #85
dcaux:  lda (dst),y
        tax
        lda AUXT0,x
        sta AUXA0,y
        lda AUXT1,x
        sta AUXA1,y
        lda AUXT2,x
        sta AUXA2,y
        dey
        bpl dcaux
        ldy #0
dcbyte: lda (dstp),y
        asl a
        asl a
        ora AUXA0,y
        sta SECBUF,y
        iny
        bne dcbyte
        rts

; mkslot: `sector`'s stream in WSLOTS, framed as for Write sectors, with the
; data field from the 86 groups on page A and the 256 values on the next.
mkslot: pha
        jsr frameslot
        dec ptr+1
        lda #<SYNCEND
        sta ptr
        pla
        jmp putdata

; kshow: the drive's row, and its bar at the krunch's percentage, kmoved of
; ktotal, each halved to fit a byte. count is saved and restored.
kshow:  lda count
        pha
        clc
        lda kmoved
        adc #1
        sta tmp2
        lda kmoved+1
        adc #0
        lsr a
        lda tmp2
        ror a
        sta index
        clc
        lda ktotal
        adc #1
        sta tmp2
        lda ktotal+1
        adc #0
        lsr a
        lda tmp2
        ror a
        sta count
        jsr showstatus
        pla
        sta count
        rts

; krprog: the percentage drawn, and Krunch progress sent with it and the
; files moved.
krprog: jsr kshow
        ldx #0
kpghdr: lda kproghdr,x
        jsr putb
        inx
        cpx #kprogend-kproghdr
        bne kpghdr
        lda #0
        sta peor
        lda pct
        jsr putpe
        lda kfiles
        jsr putpe
        lda peor
        jsr putb
        ifdef BUFFERED
        jsr flush               ; at once, as nothing is read until the krunch ends
        endif
        rts

kproghdr: .byte $C1, $02, $00, CMDKPROG, $C1 ^ $02 ^ $00 ^ CMDKPROG
kprogend:

; kmapshow: the block map drawn over the history, which is saved in KHIST
; first, with BLOCKS for its heading and a legend on its last row. Each block
; is a cell, 40 to a row from block 0 at the top left, and two characters
; wide in 80 columns. A file's name is across its blocks, a character a cell
; from its first, as far as its blocks go. The boot blocks, the directory and
; each file that stays where it is are drawn as done, in inverse; each file to
; move as to move, its name in normal characters and # past it; and the rest
; as free, or blank past the volume's end. Blocks being read and written are
; a flashing R and W, so on a //e or //c the primary characters are selected
; while the map is drawn. The map has 280 cells, a 140 KB disk's blocks; a
; block past them isn't drawn. During a Full Send, whose screen is on the
; history's rows, no map is drawn.
kmapshow: lda fsmode
        beq kmsgo
        rts
kmsgo:  lda #0
        jsr khcopy
        lda #1
        sta kmapon
        lda $FBB3
        cmp #$06
        bne kmsprim
        lda RDALTCHAR
        sta kalt
        sta ALTCHAROFF
kmsprim:
        ldx #<ROWHIST
        lda #>ROWHIST
        jsr fullrow
        ldx #<kmaptxt
        lda #>kmaptxt
        jsr textat
        jsr fsclear
        lda #0                  ; free up to the volume's end, and blank past it
        sta kcfrom
        sta kcfrom+1
        lda keov
        sta kcto
        lda keov+1
        sta kcto+1
        lda #KCFREE
        jsr kcells
        lda #<KMAPEND
        sta kcto
        lda #>KMAPEND
        sta kcto+1
        lda #KCOFF
        jsr kcells
        lda #0                  ; the boot blocks and the directory
        sta kcfrom
        sta kcfrom+1
        sta kcto+1
        lda #6
        sta kcto
        lda #KSDONE
        jsr kcells
        lda #1
        sta kslot
kmsfile: lda kcnt
        cmp kslot
        bcc kmslegend
        jsr krlength
        ldx kslot
        lda KFLO,x
        sta kcfrom
        lda KFHI,x
        sta kcfrom+1
        lda KNLO,x
        sta kcto
        lda KNHI,x
        sta kcto+1
        jsr krstays
        beq kmsstay
        lda #KSMOVE
        bne kmsdraw
kmsstay: lda #KSDONE
kmsdraw: jsr kcells
        jsr krpast
        inc kslot
        jmp kmsfile
kmslegend: jsr krfirst
        ldx #LOGROWS-1
        jsr fsrow
        lda #<klegend
        sta ptr
        lda #>klegend
        sta ptr+1
        bit wide
        bpl kmsleg
        lda #<klegend80
        sta ptr
        lda #>klegend80
        sta ptr+1
        ldy #KLEGCOL80
kmsleg: jmp putinv

; kmapoff: the history drawn again over the block map, with its heading and
; the keys, and the alternate characters selected again if they were, when the
; map is drawn.
kmapoff: lda kmapon
        beq kmodone
        lda #0
        sta kmapon
        bit kalt
        bpl kmoprim
        sta ALTCHARON
kmoprim: jsr fschrome
        ; falls through

; khshow: the history's rows drawn from KHIST, and the line for a lost link
; that came while they weren't on the screen.
khshow: lda #1
        jsr khcopy
        ifndef CASSETTE
        lda lostdue
        beq kmodone
        lda #0
        sta lostdue
        jmp lostlog
        endif
kmodone: rts

; khcopy: the history's rows copied to KHIST when A is 0, or from it back onto
; the screen when A is 1: main memory's 40 bytes of each row and then, in 80
; columns, auxiliary memory's.
khcopy: sta khdir
        lda #<KHIST
        sta khbuf
        lda #>KHIST
        sta khbuf+1
        lda #0
        sta khaux
khpass: ldx #0
khrow:  lda khdir
        bne khback
        lda logrowlo,x          ; from the screen
        sta ptr
        lda logrowhi,x
        sta ptr+1
        lda khbuf
        sta scr
        lda khbuf+1
        sta scr+1
        jmp khbytes
khback: lda khbuf               ; onto the screen
        sta ptr
        lda khbuf+1
        sta ptr+1
        jsr rowat
khbytes: ldy #39
        bit khaux
        bpl khbyte
        sta PAGE2ON
khbyte: lda (ptr),y
        sta (scr),y
        dey
        bpl khbyte
        sta PAGE2OFF
        clc
        lda khbuf
        adc #40
        sta khbuf
        bcc khnext
        inc khbuf+1
khnext: inx
        cpx #LOGROWS
        bne khrow
        bit khaux
        bmi khdone
        bit wide
        bpl khdone
        lda #$80
        sta khaux
        bne khpass
khdone: rts

; kmarksrc: the cells of the part's source blocks, klen of them from ksrc,
; drawn in the style or as the screen code in A, as kcells draws them;
; kmarkdst: those of its destination blocks, from kdst.
kmarkdst: ldx #kdst-ksrc
        bne kmark
kmarksrc: ldx #0
kmark:  pha
        lda ksrc,x
        sta kcfrom
        clc
        adc klen
        sta kcto
        lda ksrc+1,x
        sta kcfrom+1
        adc #0
        sta kcto+1
        pla
        jmp kcells

; kmapfree: the cells of entry kslot's old blocks drawn as free once its entry
; indicates its new place, apart from those the new place covers.
kmapfree: clc
        lda kat
        adc kblocks
        sta kcfrom
        lda kat+1
        adc kblocks+1
        sta kcfrom+1
        ldx kslot
        lda KFLO,x
        cmp kcfrom
        lda KFHI,x
        sbc kcfrom+1
        bcc kmfnew
        lda KFLO,x
        sta kcfrom
        lda KFHI,x
        sta kcfrom+1
kmfnew: lda KNLO,x
        sta kcto
        lda KNHI,x
        sta kcto+1
        lda #KCFREE
        jmp kcells

; kcells: the cells of blocks kcfrom up to kcto, and not past the map's last,
; drawn when the map is drawn: in the style in A, KSDONE or KSMOVE, with each
; block's character in KCHAR, or as the screen code in A. kcfrom is left at
; the first block not drawn.
kcells: sta kcch
        lda kmapon
        beq kcdone
        lda kcto
        cmp #<KMAPEND
        lda kcto+1
        sbc #>KMAPEND
        bcc kcnext
        lda #<KMAPEND
        sta kcto
        lda #>KMAPEND
        sta kcto+1
kcnext: lda kcfrom
        cmp kcto
        lda kcfrom+1
        sbc kcto+1
        bcs kcdone
        jsr kcell
        inc kcfrom
        bne kcnext
        inc kcfrom+1
        jmp kcnext
kcdone: rts

; kcell: the cell of block kcfrom drawn in the style or as the screen code in
; kcch: on row kcfrom / 40 of the history's rows at kcfrom mod 40, which in 80
; columns is the same offset in both memories and so two columns. There a
; name's character is in the left column, auxiliary memory's, and a space of
; its kind in the right; any other cell is the same code twice. A block past
; the map isn't drawn.
kcell:  lda kcfrom
        sta kcv
        lda kcfrom+1
        sta kcv+1
        ldx #0
kcdiv:  lda kcv+1
        bne kcsub
        lda kcv
        cmp #KMAPCOLS
        bcc kcput
kcsub:  sec
        lda kcv
        sbc #KMAPCOLS
        sta kcv
        lda kcv+1
        sbc #0
        sta kcv+1
        inx
        cpx #KMAPROWS
        bne kcdiv
        rts
kcput:  jsr rowat
        lda kcch
        sta kcode
        sta kcright
        cmp #KSMOVE+1
        bcs kcdraw
        lda kcfrom              ; a style, with the block's character
        sta kcb
        lda kcfrom+1
        sta kcb+1
        jsr kchget
        ldx kcch
        bne kcmove
        and #$3F                ; done: in inverse
        sta kcode
        lda #KCINVSP
        bne kcpair
kcmove: cmp #' '
        bne kcname
        lda #KCFILL             ; to move, with no character: # in both columns
        sta kcode
        sta kcright
        bne kcdraw
kcname: ora #$80
        sta kcode
        lda #KCOFF
kcpair: sta kcright
kcdraw: ldy kcv
        bit wide
        bmi kcwide
        lda kcode
        sta (scr),y
        rts
kcwide: lda kcright
        sta (scr),y
        lda kcode
        sta PAGE2ON
        sta (scr),y
        sta PAGE2OFF
        rts

; kchclear: each block's character in KCHAR a space.
kchclear: lda #' '
        ldy #0
kcclear: sta KCHAR,y
        sta KCHAR+KMAPEND-256,y
        iny
        bne kcclear
        rts

; kchget: A, the character in KCHAR of block kcb, which is in the map. Y is
; overwritten.
kchget: ldy kcb
        lda kcb+1
        bne kcghigh
        lda KCHAR,y
        rts
kcghigh: lda KCHAR+256,y
        rts

; kchput: A put in KCHAR as the character of block kcb, which is in the map.
; Y is overwritten.
kchput: ldy kcb
        pha
        lda kcb+1
        bne kcphigh
        pla
        sta KCHAR,y
        rts
kcphigh: pla
        sta KCHAR+256,y
        rts

; kmovechars: the characters of the part's source blocks, klen of them from
; ksrc, copied to its destination blocks from kdst, first to last, which is
; safe as the destination is before the source. Nothing is copied for a source
; past the map.
kmovechars: clc
        lda ksrc
        adc klen
        sta kcb
        lda ksrc+1
        adc #0
        sta kcb+1
        lda kcb
        cmp #<KMAPPAST
        lda kcb+1
        sbc #>KMAPPAST
        bcs kmcdone
        lda #0
        sta kmi
kmcnext: lda kmi
        cmp klen
        beq kmcdone
        clc
        adc ksrc
        sta kcb
        lda ksrc+1
        adc #0
        sta kcb+1
        jsr kchget
        pha
        clc
        lda kmi
        adc kdst
        sta kcb
        lda kdst+1
        adc #0
        sta kcb+1
        pla
        jsr kchput
        inc kmi
        jmp kmcnext
kmcdone: rts

; putinv: the 0-terminated text at (ptr) into the field from Y, as puttext
; draws it, with each character whose high bit is set in inverse, and each
; byte below $20 as the flashing character $40 above it.
putinv: sty tmp
        ldy #0
pitext: lda (ptr),y
        beq pidone
        sty tmp2
        ldy tmp
        cmp #' '
        bcs pinorm
        ora #$40
        jsr pcput               ; the screen code as it is
        jmp pinext
pinorm: ldx #0
        cmp #$80
        bcc piput
        and #$7F
        ldx rowwidth
piput:  stx barcells
        jsr putch
pinext: sty tmp
        ldy tmp2
        iny
        bne pitext
pidone: ldx #0
        stx barcells
        ldy tmp
        rts

kmaptxt: .text "Blocks"
        .byte $3A, 0
; The legend, a high bit for inverse, and in 80 columns with its cells doubled.
klegend: .byte $A0
        .text " done  # to go  . free  "
        .byte KCREAD-$40
        .text " read  "
        .byte KCWRITE-$40
        .text " write"
        .byte 0
klegend80: .byte $A0, $A0
        .text " done   ## to go   .. free   "
        .byte KCREAD-$40, KCREAD-$40
        .text " read   "
        .byte KCWRITE-$40, KCWRITE-$40
        .text " write"
        .byte 0

kcrc:    .byte 0, 0             ; the host's CRC of the directory
kcnt:    .byte 0                ; the volume's file count
kcnthi:  .byte 0
kslot:   .byte 0                ; the entry being moved, from 1
kfiles:  .byte 0                ; the files moved
kat:     .byte 0, 0             ; where the next file starts once moved
ktotal:  .byte 0, 0             ; the blocks to move
kmoved:  .byte 0, 0             ; and moved so far
kblocks: .byte 0, 0             ; the entry's length
ksrc:    .byte 0, 0             ; the next block to move
kdst:    .byte 0, 0             ; and where it goes
kleft:   .byte 0, 0             ; the entry's blocks left to move
klen:    .byte 0                ; krpart: its blocks
ksoff:   .byte 0                ; its first block's place in the source track
kdoff:   .byte 0                ; and in the destination track
kidx:    .byte 0                ; the sector being framed
kpage:   .byte 0                ; its source's first page in RAWBUF
ktries:  .byte 0                ; kwrite: attempts left
kpos:    .byte 0, 0             ; krdirent: the entry's offset in the directory
kpatch:  .byte 0, 0, 0, 0       ; its new first and next blocks
kdsec:   .byte 0, 0             ; the directory sectors they are in
kj:      .byte 0                ; a directory sector, 0 to 7
kfield:  .byte 0                ; krdfield: the byte in the entry
kentry:  .byte 0                ; and the entry
keov:    .byte 0, 0             ; the volume's blocks
kmapon:  .byte 0                ; nonzero while the block map is drawn
kcfrom:  .byte 0, 0             ; kcells: the next block to draw
kcto:    .byte 0, 0             ; and the block after the last
kcch:    .byte 0                ; their screen code
kcv:     .byte 0, 0             ; kcell: the block, less 40 for each row above it
khdir:   .byte 0                ; khcopy: 1 back onto the screen
fssaved: .byte 0                ; nonzero while KHIST has the history from before a Full Send
khaux:   .byte 0                ; its high bit set for auxiliary memory's columns
khbuf:   .byte 0, 0             ; where the row goes in KHIST, or comes from
kalt:    .byte 0                ; kmapshow: bit 7 set when the alternate characters were selected
kcode:   .byte 0                ; kcell: the cell's screen code
kcright: .byte 0                ; and in 80 columns its right column's
kcb:     .byte 0, 0             ; kchget and kchput: the block
kmi:     .byte 0                ; kmovechars: the block being copied
kny:     .byte 0                ; krname: Y as it came
knlen:   .byte 0                ; the name's length

; lccheck: READYCARD in readymap when a language card is present and free,
; for the capture module's build that stores a turn there. A byte of the
; card's bank 2 is changed and read back, and put back. A card with ProDOS
; in it, whose global page has a JMP at $BF00 and at $BF03, isn't free: the
; turn would be written over ProDOS, and the program's exit returns to
; BASIC under it. The ROM is selected at the end. It is here, after the
; player's page, as the W5100 build with faults has too few bytes left
; before that page.
READYCARD = $04
lccheck: lda #$4C
        cmp $BF00
        bne lcram
        cmp $BF03
        beq lcdone
lcram:  bit $C083               ; read twice: bank 2 read and written
        bit $C083
        ldx $D000
        inc $D000
        cpx $D000
        stx $D000
        beq lcrom               ; no card: the ROM's byte
        lda readymap
        ora #READYCARD
        sta readymap
lcrom:  bit $C082
lcdone: rts

; Each block of a track's two sectors, as ProDOS and Apple Pascal map them;
; blocks 2 to 5, the directory, are from the fifth.
blkphys: .byte 0, 2, 4, 6, 8, 10, 12, 14, 1, 3, 5, 7, 9, 11, 13, 15

        .byte 0

; The end of the program, where selfcrc stops.
progend:
