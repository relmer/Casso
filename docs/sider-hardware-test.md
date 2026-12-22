# Testing a real Sider

Casso's support for the First Class Peripherals Sider was written from the
card's ROM and from a drive formatted in MAME. Nobody on the project has the
hardware. This test collects facts from a real drive that neither source can
supply: what the host adapter's status register reads, what a partition
table written on real hardware looks like, and whether the spare tracks at
the end of the drive can be read.

**The test only reads.** The Apple-side program sends the drive three
commands: test drive ready, read, and request sense. Its code has no write,
format or parameter command. Nothing on the drive changes.

## What is required

- An Apple ][, ][ Plus, //e or IIgs with the Sider's card in a slot. The
  Sider is a 10 MB Sider, a 20 MB Sider ][ or a Sider D2, with the Multi-OS
  ROM (DOS 3.3, CP/M, ProDOS and Pascal on one drive). The ProDOS-only 40 MB
  and 90 MB Siders are a different design. The report runs on one too, and
  its files are worth sending.
- A CassoLink connection from the Apple to a Windows PC: a Super Serial Card
  and a serial cable, or an Uthernet II.
- A Windows 10 or 11 PC with the test build of Casso Explorer.
- A floppy drive on the Apple. The link program starts from a floppy or is
  sent to the Apple by Casso Explorer; it is never installed on the Sider.

## Steps

1. Turn on the Sider, then the Apple. Wait for the Sider's menu, or for
   the boot it normally does, so the drive is up to speed.
2. Start Casso Explorer on the PC and connect to the Apple with CassoLink.
   The Apple appears under **CassoLink** in the navigation pane.
3. Right-click the Apple's connection in the navigation pane and choose
   **Sider report...**.
4. Pick an empty folder for the files.
5. Wait for the report. It takes a few minutes: it reads the card's ROM, the
   partition table, a few sectors of each partition, one sector of each
   spare track, and a short run of blocks for timing.
6. Casso Explorer then offers to pull the whole drive. This copies every
   sector to the PC, so its length depends on the link. As an estimate, a 20 MB
   drive at 115,200 baud is half an hour to an hour, and less when much of
   the drive is empty. Choose
   **Yes** if the drive's contents can be shared and the time is available.
   Choose **No** otherwise; the report is complete without it.
7. When the report is done, the folder is in the message on screen.

## What to send back

Everything in the folder:

| File | Contents |
|---|---|
| `SiderReport.txt` | The findings as text. It is readable; look it over first. |
| `SiderReport.bin` | The bytes read: the card's ROM, the status samples and the sectors the report read. |
| `SiderDrive.img` | The whole drive, when the pull was accepted. |

`SiderDrive.img` is a copy of the entire drive, files included. Don't send
it if the drive has anything private on it. `SiderReport.bin` contains the boot
sector, the partition table and the directory sectors of each partition, so
it has file and volume titles and no file contents.

## If something goes wrong

- **"No Sider was found."** The report lists what each slot's card looks
  like. Send the files anyway: an unrecognized card or ROM is a finding.
- **A read error in the report.** The report continues past it and lists the
  drive's sense bytes. That is a finding too.
- **The report stops or the link drops.** Cancel, reconnect and run it
  again. Send the partial files from the first run as well.
- Press **Cancel** at any time. The files written so far stay in the folder.
