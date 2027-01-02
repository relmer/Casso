# The link program's memory map

Main memory on the Apple while the link program runs. Update this file in the
same change as any address in `Program.s`, `Shim.s` or `Modules/*.s`.

The program must fit in 48K, so a II or II+ with no language card can run it.
The language card and auxiliary memory are not used: a 48K machine lacks
them, and ProDOS uses both.

| Range | Contents | Link types |
|---|---|---|
| `$0000-$00FF` | Zero page, saved at `$3900` and restored on quit | all |
| `$0100-$01FF` | Stack | all |
| `$0400-$07FF` | Text screen, and its auxiliary half in 80 columns | all |
| `$0800-$37FF` | The program, from `.org $0800`. `TheProgram_EndsBelowItsPageBuffer` fails past `$37FF` | all |
| `$3800-$38FF` | `PAGEBUF`: a page packet's 256 bytes | all |
| `$3900-$39FF` | `ZPSAVE`: the zero page as the shim found it | all |
| `$3A00-$3FFF` | The shim | serial, W5100, cassette |
| `$4000-$40FF` | `INVTAB`: nibble to 6-bit value | all |
| `$4100-$42FF` | `CRCLO`, `CRCHI`: CRC-16/XMODEM tables | all |
| `$4300-$43FF` | `SECBUF`: a sector to write | all |
| `$4400-$46FF` | The overlay area: see below | all |
| `$4700-$4755` | `WRAUX`: a write's 86 two-bit groups | all |
| `$4800-$48FF` | `WRPRI`: a write's 256 six-bit values | all |
| `$4900-$49FF` | `PKTBUF`: a command's payload, up to 255 bytes | all |
| `$4980-$498F` | `PENDING`: a read's sectors not yet read, over `PKTBUF`'s end, during a read | all |
| `$4A00-$4BFF` | `WSTREAM`: a sector's write stream | all |
| `$4C00-$4CBF` | `AUXT0` to `AUXT2` | all |
| `$4D00-$4E01` | `AUXA0` to `AUXA2`: a sector's bits, 86 a third | all |
| `$4E10-$4F27` | `KCHAR`: Krunch's block-map characters | all, during a krunch |
| `$4F28-$4FFF` | Unused | all |
| `$5000-$8FFF` | Disk buffers (`RAWBUF`, `FSTREAM`, `WSLOTS`, `ENCBUF`) and the module area (`MODBASE` to `MODLIMIT`) | all |
| `$9000-$92FF` | `ENCT0` to `ENCT2`: encode tables | all |
| `$9300-$957F` | `KHIST`: the history's rows, saved during a krunch or a Full Send | all |
| `$9580-$95FF` | Unused | all |
| `$9600-$BFFF` | DOS, left in place so a quit returns to it | serial, W5100 |
| `$9600-$A1FF` | The network shim's frames (`RXFRM`, `TXFRM`) | network |
| `$B000-$BFFF` | The network shim | network |
| `$9600-$B9FF` | `RXBUF`, `TXBUF`: a burst received and one to send | cassette |

## The module area, `$5000-$8FFF`

A module (`Modules/*.s`) is loaded at `MODBASE` by the PC. One module is
loaded at a time. The area is also the disk buffers, so a floppy read or
write clears `modok`, and the PC loads the module again before its next
request. A module's buffers follow its code in the area. Measure track is a
module, so the program has room for the link's waits.

The modules and their ids: 1 capture, 2 block, 3 13-sector, 4 raw write,
5 Sider, 6 drive test, 7 step test, 8 disk scan, 9 measure.

The diagnostics modules, drive test, step test and disk scan, each have a
results area, `dtarea`, the five pages after the module's code, starting on
a page boundary. It is part of the module's image, so it is zeros when the
module is loaded, and Send results sends it a page at a time. Its first 8
bytes are the header every diagnostics module uses: the test, its status,
the slot, the drive, the pass, the pattern, and the tracks or positions
done. The test's data follows. `DiagCommon.s`, which each of the three
includes, lists the fields. The step test module's read table, `QRTAB`, is
the page after its image. The program's own disk reads and writes use the
same area for their buffers, so they clear `modok` and the results with it.

## The overlay area, `$4400-$46FF`

768 bytes, for code loaded by the PC that must stay loaded alongside a module:
the Full Send screen code. Krunch's file tables (`KFLO`, `KFHI`, `KNLO`, `KNHI`)
are at `$4400-$45FF` during a krunch, so a krunch clears the overlay and the PC
loads it again.

The scenario rig fills the area with a pattern once the link is ready, and
`AssertOverlayUntouched` checks it at the end of the file operations, a disk's
read and write, and a Full Send, on every machine the serial link runs on.
Those passed on 2026-11-28 with the overlay not yet in use. The network,
W5100 and cassette builds share every address here but have no such check.
