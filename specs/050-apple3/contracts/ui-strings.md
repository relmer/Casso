# Contract: new UI strings

The owner approves every string here before it ships (FR-034).
Sentence case throughout. **Status** is `proposed` until approved.

## Machine list and settings

| Where | String | Status |
|---|---|---|
| Machine list | Apple /// | approved 2026-11-18 |
| Machine list | Apple /// Plus | approved 2026-11-18 |
| Machine page, memory | Memory | approved 2026-11-18 |
| Machine page, memory options | 128K, 256K | approved 2026-11-18 |
| Machine page, slots | Slot 1, Slot 2, Slot 3, Slot 4 | approved 2026-11-18 |
| Slot options | Empty, ProFile interface card | approved 2026-11-18 |
| Ports page row | Serial port: | approved 2026-11-18 |
| Ports page row, the external drives (the //c's label) | Disk port: | approved 2026-12-28 |
| Ports page, Disk port row text | Empty; Disk ///; 2 Disk /// drives; 3 Disk /// drives | approved 2026-12-28 |
| Ports page, Disk port options (the Slots page's label) | Drives: 0, 1, 2, 3 | approved 2026-12-28 |
| Machine page, ports | Joystick port A, Joystick port B | approved 2026-11-18 |
| Printing page, ImageWriter II on the Apple ///'s port | ImageWriter II on the serial port | approved 2026-12-28 |
| Machine page, joystick port options | None, Player 1, Player 2 | approved 2026-12-23 |
| Controllers page, button line label | PB3: (player 2's second button on the Apple ///, beside the existing PB0: to PB2:) | approved 2026-12-26 |
| Machine page, Apple /// Plus checkbox | Text interlace | approved 2026-12-26 |
| Machine page, Apple /// row label | Apple II emulation: | approved 2026-12-30 |
| Machine page, Apple II emulation options | Off, Applesoft BASIC, Integer BASIC | approved 2026-12-30 |
| Message when a language is picked and the emulation disk is not downloaded (title Apple II emulation; buttons Download, Cancel) | Apple II emulation needs the Apple II Emulation disk, which hasn't been downloaded. Download it now? | approved 2026-12-30 |
| Message when that download fails (title Apple II emulation) | The Apple II Emulation disk could not be downloaded. %1 | approved 2026-12-30 |
| Disk picker row for the emulation disk, and its label in download messages | Apple II Emulation | approved 2026-12-30 |
| Download list description of the emulation disk | Apple II Emulation disk for the Apple /// | approved 2026-12-30 |
| Monitor list | Apple Monitor /// | approved 2026-11-18 |
| Keyboard page, the Apple ///'s numeric keypad row (it was "Keypad 0-9, period and minus") | Keypad 0-9, period, minus, and Enter | approved 2026-12-31 |
| Desk page | ProFile placement | approved 2026-11-18 |
| Desk page options | On the computer, To the side, Hidden | approved 2026-11-18 |

## Menus and drives

| Where | String | Status |
|---|---|---|
| Disk menus, drop targets | Drive 3, Drive 4 | approved 2026-11-18 |
| Disk menu, drive 4 rows | Insert drive &4..., E&ject drive 4, Write-pr&otect disk 4, Salva&ge readable sectors..., Inspect disk 4..., Save screenshot as disk 4's th&umbnail | approved 2026-11-18 |
| Disk menu access keys | On the Apple ///, the drive 3 rows (shared with the //c Plus) have the drive 1 rows' keys W, l, d and m. Each drive's rows are in a submenu of the drive, so no menu has the same key twice | as built |
| Command line help | --disk3: Insert this image into drive 3, on an Apple /// with that drive. --disk4: the same for drive 4. | approved 2026-11-18 |
| Drive tips | Built-in drive | approved 2026-11-18 |
| Desk drive tips | Built-in drive; Disk ///, drive 2 (3, 4) | approved 2026-11-18 |
| Drive bar titles | Drive 1 - Built-in; Drive 2 - Disk /// (3, 4) | approved 2026-11-18 |
| Tip over the text interlace switch on the desk's Apple /// Plus | Text interlace: on; Text interlace: off | approved 2026-12-26 |
| Startup disk list, SOS driver disk | Apple /// SOS drivers | approved 2026-12-26 |
| Startup disk list, SOS driver disk tip | Drivers for SOS on an Apple ///, including the ProFile driver a 10 MB drive requires. From the Washington Apple Pi library, disk III.SYS.02. | approved 2026-12-26 |
| Keyboard map, //e and //c models | Left Alt+Ctrl+F12: (open Apple symbol)-Control-Reset; Right Alt+Ctrl+F12: (closed Apple symbol)-Control-Reset | approved 2026-12-26 |
| Keyboard map, Apple key rows, every machine with them | The symbol alone, with no words after it | asked for by the owner, 2026-12-26 |
| Keyboard map, Joystick mode on a /// | X / Z: Buttons 0 and 1 (no "either Alt fires too") | approved 2026-12-26 |
| Keyboard map | The F12 row (Reset) is absent on the //e, //c, and //c Plus | no new text |
| Status bar emulation cell, on the Apple /// and Apple /// Plus only | Emulation: Off; Emulation: Applesoft BASIC; Emulation: Integer BASIC. It replaces "(Apple II mode)" after the machine's name | approved 2026-12-30 |
| Status bar emulation cell, when a boot of the emulation disk started the mode | Emulation: Apple II | approved 2026-12-30 |
| Status bar emulation cell, tooltip | Apple II emulation (a change restarts the machine) | approved 2026-12-30 |
| Status bar emulation cell, menu | Off, Applesoft BASIC, Integer BASIC | approved 2026-12-30 |
| Status bar speed, 1 MHz mode | 2 MHz (1 MHz software requested); at twice the speed, 4 MHz (2 MHz software requested) | approved 2026-12-21 |
| Status bar speed, 1 MHz mode, when the bar is too narrow for every label | 2 MHz (1 MHz SW REQ) | requested by the owner 2026-12-30 |

## Messages

| Where | String | Status |
|---|---|---|
| Missing ROM | the existing missing-ROM message, with "Apple3.rom" | approved 2026-11-18 |
| Feature not available | Not available on the Apple /// | approved 2026-11-18 |
| --disk3 or --disk4 past the machine's drives | This machine has no drive %1. | approved 2026-11-18 |
| An image that isn't a 16-sector 5.25-inch disk opened on a /// | The Apple /// can't open %1: it boots only 16-sector 5.25-inch disks. | approved 2026-12-26 |
| The same, on the machine picker's row for the ///, and with "Your Apple ///" for the saved machine | Your Apple /// boots only 16-sector 5.25-inch disks | approved 2026-12-26 |
| `DISK INSERT` and `DISK EJECT` past the machine's drives | This machine has no drive %1. | approved 2026-11-18 |
| `DISK EJECT` with other text | DISK EJECT requires a drive only, such as D1. (was "DISK EJECT takes D1 or D2 only.") | approved 2026-12-26 |
| MCP `insert_disk`, `eject_disk` | insert_disk requires a path, and a drive from 1 to 4. eject_disk requires a drive from 1 to 4. | approved 2026-12-26 |
| MCP `insert_disk`, `eject_disk` drive description | 1 by default; only an Apple /// has drives 3 and 4 | approved 2026-12-26 |
| Command line help, machine list | Apple2, Apple2Plus, Apple2e, Apple2eEnhanced, Apple2c, Apple2cPlus, Apple3 or Apple3Plus | approved 2026-12-26 |
| Disk check, SOS disk with no kernel | The disk has a SOS file system but no SOS.KERNEL file. | approved 2026-12-26 |
| Disk check, no interpreter | The disk has SOS but no SOS.INTERP file. | approved 2026-12-26 |
| Disk check, no driver file | The disk has SOS but no SOS.DRIVER file. | approved 2026-12-26 |
| Disk check, damaged startup file | SOS reported that one of its startup files is invalid. | approved 2026-12-26 |
| Disk check, SYSTEM FAILURE screen | SOS stopped with a system failure. | approved 2026-12-26 |
| Disk check, I/O error at startup | SOS reported an I/O error while loading from the disk. | approved 2026-12-26 |
| Error label | Illegal address | approved 2026-11-18 |
| Error text | A bank applies only to addresses $2000-$9FFF, and this machine has banks 0 through %1. | approved 2026-11-18 |
| BASIC view, with no Business BASIC in memory | Business BASIC is not in memory. | approved 2026-12-30 |

## Debugger

| Where | String | Status |
|---|---|---|
| Panel titles | Memory and banking, VIA D, VIA E, Video, Character set, Keyboard, Floppy drives, Sound, Clock, Serial port, Joystick ports, Slots | approved 2026-11-18 |
| Registers pane | E, B, Z (labels); Environment, Bank, Zero page (tips) | approved 2026-11-18 |
| Environment bit tips | ROM at $F000, ROM select, Primary stack, Write protect $C000-$FFFF, Reset key, Video, I/O at $C000, 1 MHz | approved 2026-11-18 |
| Column heading | Bank | approved 2026-11-18 |
| Breakpoint kinds | Bank change, Environment change, Zero page change | approved 2026-11-18 |
| Breakpoint list | All banks | approved 2026-11-18 |
| Memory map legend | System bank, Bank %1, ROM, I/O, Write-protected | approved 2026-11-18 |
| Memory window bar | Current view, System bank, Bank %1 | approved 2026-11-18 |
| Memory window bar | ROM (entry in the bank list) | approved 2026-12-23 |
| Memory window bar tip | Show the memory mapped now, or one bank | approved 2026-12-23 |
| Memory window tab | Memory %1: %2, as "Memory 1: Bank 2" (%2 is the bank list's entry) | approved 2026-12-23 |
| Disassembly bar | Current view, System bank, Bank %1, ROM | approved 2026-12-23 |
| Disassembly bar tip | Disassemble the memory mapped now, or one bank | approved 2026-12-23 |
| Heat map bar tip, every machine | Show the memory mapped now, or one bank | approved 2026-12-23 |
| Bank list (name for screen readers) | Bank | approved 2026-12-23 |
| Disassembly Go to box hint, with banks | A hex address, PC, a symbol, or BANK2:3000 | approved 2026-12-23 |
| Disassembly Go to box hint, without banks | A hex address, PC, or a symbol | approved 2026-12-23 |
| Disassembly Go to box error, with banks | Type a hex address such as 0300, PC, or a symbol's name. For one bank, type BANK2:3000, SYSTEM:A000, or ROM:F000. | approved 2026-12-23 |
| Serial log port | Built-in | approved 2026-11-18 |
| Interrupts log source, Apple /// | VIA D, VIA E, Serial port | approved 2026-12-28 |
| Hard disks panel, Apple /// ProFile card | ProFile, slot %1; Lines, Drive, Busy (the Apple II card's rows, without Firmware) | approved 2026-12-28 |
| Drive controllers panel, Apple /// ProFile card | The Apple II card's rows | approved 2026-12-28 |
| Slot options, ProFile interface card | Not connected, ProFile 5 MB, ProFile 10 MB (the Apple II card's choices) | approved 2026-12-28 |
| Call stack, Profiler, automatic watches | `BANK2:$3000` ahead of an address in a bank | approved 2026-12-28 |
| Memory panel row | Apple II emulation | approved 2026-11-18 |
| Memory panel mapping rows in Apple II emulation | Main RAM, I/O, Slot ROM, ROM | approved 2026-12-23 |
| Video panel row | Apple II emulation | approved 2026-12-23 |
| Video panel, Mode | 40-column text; 40-column color text; 80-column text; 280 x 192, monochrome; 280 x 192, 16 colors; 560 x 192, monochrome; 140 x 192, 16 colors | approved 2026-12-28 |
| Video panel in Apple II emulation, Mode and switches | text, hi-res, lo-res, with ", mixed"; TEXT, MIXED, HIRES (the Apple II panel's text) | approved 2026-12-28 |
| Memory log event, Apple /// | Environment $74 to $F4; Zero page $18 to $1A; Bank 2 to 5 | approved 2026-12-28 |
| Sound log source and event, Apple /// | DAC, level $15; Beeper, started | approved 2026-12-28 |
| Video log event, Apple /// | COLOR on, SCROLL off (with the Apple II's TEXT, 80COL, and PAGE2) | approved 2026-12-28 |
| Error for a BASIC command with no Business BASIC program in memory | no Business BASIC | approved 2026-12-28 |
| VIA E panel, port A bit | Apple II lockout | approved 2026-12-26 |
| MAP command, Apple /// ranges | system bank, bank %1 (with the existing ROM, I/O and nothing) | approved 2026-12-23 |
| Right-click menus of the Apple /// and its built-in drive | Hide Apple /// case, Show Apple /// case | approved 2026-12-27 |
| Settings, Keyboard tab, Apple /// layout choice (replaces the Keyboard map dialog's check box) | Apple keys: Same as Apple II; Apple /// positions | approved 2026-12-29 |
| Casso Explorer and disk inspector chip, Apple /// disk with no file system | Apple /// | approved 2026-12-29 |
| Casso Explorer and `CassoCli disk`, File system of an Apple /// disk with none | None (SOS boot sector), None (Apple /// boot sector) | approved 2026-12-29 |
| Casso Explorer and disk inspector chip, 5.25-inch SOS volume (was ProDOS) | SOS | approved 2026-12-30 |
| Casso Explorer and `CassoCli disk`, listing heading of a SOS volume (was ProDOS disk) | SOS disk | approved 2026-12-30 |
| Casso Explorer, File system of a SOS volume in a folder's list and in a collection's results (was ProDOS) | SOS | approved 2026-12-30 |
| `BASICLOAD` and `BASICCLEAR` error on a machine with Integer BASIC (the text of the other BASIC commands) | no Applesoft BASIC: Applesoft BASIC is not in memory. The $D000 bank has other code. | approved 2026-12-30 |
| `BASICLOAD` errors for a Business BASIC listing | Line 64000 is too high. The highest line number in Business BASIC is 63999. Line 10 has no statement. Business BASIC would delete that line. Line 10 is too long for a Business BASIC line once tokenized. | approved 2026-12-30 |
| The same errors for an Applesoft BASIC or Integer BASIC listing, in the debugger, Casso Explorer, and `CassoCli basic` | Line 64000 is too high. The highest line number in Applesoft BASIC is 63999. Line 10 has no statement. Applesoft BASIC would delete that line. (Integer BASIC: 32767) | approved 2026-12-30 |
| `BASICLOAD` error for a listing larger than Business BASIC's memory | file not loadable: The listing is too large for Business BASIC's program memory. | approved 2026-12-30 |
| BASIC program pane, first filter of the Load and Save dialogs on an Apple /// | Business BASIC listings | approved 2026-12-30 |
| Notice for a BASIC listing dropped on an Apple /// with no Business BASIC in memory | %1 was not loaded as a BASIC program: Business BASIC is not in memory. | approved 2026-12-30 |
| `DISK` reply, Apple /// (was Slot 6, drive %1) | Drive %1: %2; Drive %1: empty | approved 2026-12-30 |
| Insert disk window, Last used of a disk in an Apple /// drive (was In slot 6 drive %1) | In drive %1 | approved 2026-12-30 |
| `U` reply, the line at the stop with an extended access | 6814: B1 BC    LDA  ($BC),Y  ; -> BANK0:289C | approved 2026-12-30 |
| Disassembly Operand and result, the line at the stop with an extended access | BANK0:289C=00 in place of $089C=00 | approved 2026-12-30 |
