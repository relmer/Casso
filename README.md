# Casso

[![CI](https://github.com/relmer/Casso/actions/workflows/ci.yml/badge.svg?branch=master&event=push)](https://github.com/relmer/Casso/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/github/license/relmer/Casso?cacheSeconds=300)](LICENSE)
<!--
[![Downloads](https://img.shields.io/github/downloads/relmer/Casso/total)](https://github.com/relmer/Casso/releases)
-->

Casso is your Apple II Swiss Army knife: emulator, debugger, 6502/65C02
assembler, and disk manager, all in one Windows app, written in C++ with hardware-accelerated
DirectX rendering and a multithreaded core.

<h2 align="center">Take the tour at <a href="https://cassoemu.com">CassoEmu.com</a></h2>

<p align="center">Pick an Apple II and watch the whole desk change to match, from the 1977 ][ to the //c Plus.<br />Then download Casso and fire it up for real.</p>

Today it emulates the Apple II family and the Apple ///:

- Apple ][
- Apple ][+
- Apple //e
- Apple //e Enhanced
- Apple //c
- Apple //c Plus
- Apple ///
- Apple /// Plus

On the horizon:

- Apple IIgs
- Atari 400/800
- Commodore VIC-20, 64

The [casso-rocks demo disk](Apple2/Demos) asks which monitor you have and draws
the cassowary for it: a color screen groups the same double hi-res framebuffer
into 16-color cells, a monochrome one shows all 560 dots, and an image authored
for either reads as noise on the other. Here it is in three of the built-in themes:

<table align="center" width="100%">
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/theme-skeuomorphic.png" alt="The Skeuomorphic theme on an Apple //e: the casso-rocks demo on a modeled desk with Monitor II switched to color, the cassowary in 16-color double hi-res, and two Disk II drives stacked beside the monitor" width="100%" /><br /><sub>Skeuomorphic on the //e</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/theme-skeuomorphic-2c.png" alt="The Skeuomorphic theme on an Apple //c: a Monitor //c and the auto-hidden drive bar, raised over the desk, the cassowary dithered to one bit in green phosphor" width="100%" /><br /><sub>Skeuomorphic on the //c</sub></td>
</tr>
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/theme-phosphor.png" alt="The Phosphor theme: the same demo in green phosphor with scanlines, under green terminal chrome in a monospaced font" width="100%" /><br /><sub>Phosphor on green</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/theme-dark-modern.png" alt="The Dark Modern theme: the same demo on an amber monitor under flat dark chrome, the cassowary dithered to one bit across all 560 dots" width="100%" /><br /><sub>Dark Modern on amber</sub></td>
</tr>
</table>

<p align="center"><sub>Switching machines swaps the whole modeled stack. Themes hot-swap from <b>Settings &#8594; Theme</b> with no restart and no machine reset, and full screen is the picture alone. See <a href="#themed-chrome">Themed chrome</a>.</sub></p>

`CassoCli` accelerates the retro development loop, with no need for third-party tools:

- **Assembler** — from-scratch, AS65-compatible, and assembles Merlin and ca65
- **Linker** — links cc65 object files and libraries, or builds from ca65 source
  in one step
- **Disk management** — create, initialize, catalog, read and write files,
  logical or physical sectors, and ProDOS blocks, across `.woz`, `.dsk`, `.do`,
  `.po`, `.nib` and `.nb2`
- **Disassembler**: turns a 6502 or 65C02 binary into as65, Merlin or ca65
  source that assembles to the same bytes
- **Headless execution** — assemble and run 6502 code with no GUI
- **Scripted debugging** — run debugger commands from a script, or let an AI
  assistant drive Casso over MCP
- **Launches the emulator** — with a machine and disks already selected

## Contents

- [What's New](#whats-new)
- [Features](#features)
- [Install](#install)
- [Requirements](#requirements)
- [Quick Start](#quick-start)
- [Project Structure](#project-structure)
- [Apple ///](docs/Apple3.md)
- [Assembler](docs/Assembler.md)
- [Debugger tutorial](docs/Debugger-Tutorial.md)
- [Debugger reference](docs/Debugger-Reference.md)
- [Architecture](ARCHITECTURE.md)
- [Why "Casso"?](#why-casso)
- [Acknowledgments and Attributions](#acknowledgments-and-attributions)
- [Contributing](#contributing)
- [License](#license)

## What's New

<!-- Feature the 3-5 most recent substantial releases here in full. A release
     that takes almost no space, such as 1.26, stays here without counting
     toward that. When one rolls off, move its write-up to docs/WhatsNew.md
     and add a row to the Earlier releases table. -->

The last few releases, in brief. [CHANGELOG.md](CHANGELOG.md) has the granular
history, and [ARCHITECTURE.md](ARCHITECTURE.md) covers the emulator's internals.

<a id="v1-36"></a>
### [Unreleased · 1.36] To the Wayback Machine, Sherman!

_\<tardis noises\>vworp vworp vworp\</tardis noises\>_

The debugger has arrived! It's a Christmas miracle! Hit F7 to check it out--it's
bigger on the inside.

And it didn't come alone--also in Santa's bag of toys: an Apple ///, CP/M, 3 MB
of RAM for your //e, a test bench for your real disk drives, and an MCP server, so
an AI assistant can do the typing.

<p align="center"><img src="Assets/debugger-1-36.png" alt="Casso's debugger in the Skeuomorphic theme, stopped at a breakpoint in a demo that draws the sun and the moon crossing the sky. The Wayback Machine runs across the top, a strip of small screen pictures from morning through sunset to a crescent moon at night. The pointer is on the sunset, and a large preview shows a cassowary on a hill in front of the setting sun. Behind it are 6502 source with a heat column, the call stack, autos, registers, and a memory window. Below are the console listing the running loop and its breakpoint, the instruction trace, the heat map with the running code in yellow to red above the data it reads in blue, and the profiler's flame graph." width="100%" /><br /><sub>Hover over the Wayback Machine's history to see any moment of Christmas Past, then simply click to time travel to it.</sub></p>

#### Go back in time

You step one instruction too far. The bug already happened, the byte is already
wrong, and it's time to start over. Again.

Or just step back. Every step command has a reverse twin, and Reverse continue
runs the program backward to a breakpoint. So put a breakpoint on the byte that's
wrong, run backward, and stop right where it was written.

The **Wayback Machine** across the top of the window is a filmstrip of the
session. Click a picture, and the machine is back at that moment: memory,
disks, sound chips, everything. Change a byte there, press F5, and the program
goes on from that point instead.

#### See what your program is really doing

**The heat map** shows all of memory at once, auxiliary memory included, and lights
up as the program runs: code in yellow to red, reads in blue, writes in purple.
Watch a game draw, spot a busy loop, and find memory that was read before anything
wrote it. Ctrl+Alt+click a byte to go back to the moment it was last written. The
same colors run down the side of your source.

**The profiler** shows where the time goes, as a list of routines, a call tree, or
a flame graph. It works on history, so you can profile the last ten seconds after
they happen. Zoom the timeline in until each bar is a few cycles wide.

**Every device has a panel.** Watch the Disk II's head move, the soft switches
flip, and the notes, levels, and waveforms of a Mockingboard's voices. If the card
talks, you get the phonemes and formants too.

**The logs list what happened, and when**: disk, sound, video, serial, network,
memory, interrupts, input, and DOS and ProDOS calls. Most have a graph you can
zoom, and the serial log's goes from the whole session down to a single bit on the
wire. XMODEM, YMODEM, ZMODEM, and Kermit packets are decoded, with a label on
every field.

#### Stop anywhere

Stop on an address, a source line, a read or write of a byte, an opcode, an
interrupt, a scanline, a track and sector, a ProDOS block, or a line of BASIC.
Add a condition, or have the breakpoint print a message and go on.

#### Your language, your source

Debug at the source level, with symbols: your labels, variables, comments, and
line numbers, instead of a wall of hex.

- **Assembly**: assemble with `-g` in as65, Merlin, or ca65, and step through your
  source. The value of each operand is beside its line.
- **Applesoft BASIC**: step by statement or line, watch variables change, and stop
  on the error before `ONERR` gets it.
- **Business BASIC**: step by line and watch variables on the Apple ///, from
  release 1.0 to 1.3.
- **C**: build with llvm-mos and see your locals, structs, and pointers with their
  types. Programs from cc65 step by C line.

#### Your habits

If your fingers know AppleWin, the Apple II Monitor, GSSquared, or WinDbg, type
the commands you already know. The keys are Visual Studio's unless you pick
AppleWin's or GSSquared's. The windows work like Visual Studio's too: dock, float,
tab, or auto-hide every pane. Casso saves your breakpoints, watches, and symbols
for each disk and program, and restores them the next time you run it.

New to all this? The debugger offers a tour the first time you pause. Then try the
[tutorials](docs/Debugger-Tutorial.md), and look things up in the
[reference](docs/Debugger-Reference.md).

#### Let an AI assistant drive

`CassoCli mcp` is an MCP server, so an assistant such as Claude can use Casso by
itself. It can boot a disk, type, look at the screen, set breakpoints, change
memory, and run backward. Ask it why your program crashes, and then go make a
sandwich. Every call it makes is listed in the debugger's console, in case you'd
like to check its work.

If you used the installer, this is the setup for most clients. Change the folder
to the one with your disks and programs:

```json
{
  "mcpServers": {
    "casso": {
      "command": "cassocli",
      "args": ["mcp", "--allow-path", "C:\\Work\\Game"]
    }
  }
}
```

An assistant needs your OK before it changes the past. Disk writes are real, so
use copies of your disks. The [guide for AI
assistants](docs/DebuggerForAgents.md) has the rest.

Prefer your robots dumber? `CassoCli debug` runs debugger commands from a script,
with no window, so you can test your program every time you build it.

#### The Apple ///: some reassembly no longer required

Apple shipped the /// without a fan, and the chips worked loose in their
sockets. The official fix was to lift it a few inches and drop it on the desk.

You can stop doing that. (Miss it? If there's interest, I'm happy to add the
occasional random error, which you fix by picking up the 3D model and dropping it.)

Casso now emulates the **Apple ///** and the **Apple ///
Plus**, on a desk with a Monitor ///, up to four Disk /// drives, and a ProFile
hard disk. That's 5 or 10 whole megabytes. They boot SOS disks and run Business
BASIC.

And if you're more of an Apple II person, so was everyone else. Click Emulation
on the status bar, and the /// runs your Apple ][+ disks. The
[Apple /// guide](docs/Apple3.md) has the details.

<p align="center"><img src="Assets/apple3-1-36.png" alt="An Apple /// on the desk with a Monitor ///, a ProFile hard disk, and an external Disk ///. Business BASIC has a program listing and a color bar chart on the screen." width="70%" /><br /><sub>Business BASIC on an Apple ///. No lifting required.</sub></p>

#### CP/M: A&gt; new way to run WordStar

In 1980, Microsoft's first hardware product put a second processor in the Apple
II, so it could run somebody else's software. Now you can add the **SoftCard** to a
][, ][+, or //e, the **Premium SoftCard IIe** to a //e, or an Applied Engineering
**Z-RAM** to a //c.

Boot a CP/M disk, and there's your `A>`. WordStar and Turbo Pascal run, `^KD` and
all. The debugger works on Z80 code too, because of course it does.

<p align="center"><img src="Assets/cpm-1-36.png" alt="WordStar under CP/M on an Apple //e, with a few lines of text below its menu." width="70%" /><br /><sub>WordStar on a //e with a Premium SoftCard IIe</sub></p>

#### RamWorks III: 3 MB ought to be enough for anybody

Your //e can now have up to 3 MB in the auxiliary slot, or 48 times what it was
born with. In 1986, that took a very serious credit card. Now it takes one click
on the Slots tab.

And if 3 MB turns out not to be enough, add the memory expansion card in another
slot. It goes up to 8 MB, and a //e can have both, for a perfectly reasonable
11 MB.

#### Casso Drive Test: is it the disk or the drive?

It's the drive. Unless it's the disk.

The trouble with 40-year-old hardware is that it's 40 years old. So are the
floppies. Things fail, and **Casso Drive Test** helps you find out which one did.
Connect a real Apple II with CassoLink, and check a 5.25-inch drive's speed,
stepper, and alignment, and how well it reads and writes. The speed updates live
while you turn the adjustment screw, so you can put the strobe disk away.

If it was the disk after all, the read test lists the files on the bad sectors,
and a recovery scan saves what it can. Neither one writes to your disk. No
hardware handy? Take the tour on an example computer.

<p align="center"><img src="Assets/drive-test-1-36.png" alt="The Casso Drive Test page in Casso Explorer, with its tour open on the example computer." width="100%" /><br /><sub>The tour, on a computer that is always in alignment</sub></p>

#### Meanwhile, back at the emulator

**Pick up where you left off.** Casso saves the whole machine when you exit or
switch to another one, and resumes it when you come back. Leave a game on the //e,
go do something on the ///, and come right back to it. You can also save a state
from the File menu at any time. The disks go in the file with it, so you can send
a friend the exact moment before the final boss.

**Call a BBS, or anything else with a serial port.** `ATDT` works again, on a
Hayes-compatible modem that dials over the internet and answers calls too. Or
connect a real device to a COM port on your PC, another computer over TCP, or an
ImageWriter II. It all works with a Super Serial Card, a //c's two ports, or the
port on the ///. The [serial guide](docs/Serial.md) lists every connection.

**ca65 and its linker.** `CassoCli` now assembles ca65 source, links it with cc65
libraries, and builds libraries too. You can mix it with cc65's tools in one
build.

**A faster CassoLink.** Disks go over the cable or the network sooner: writing a
3.5-inch disk over an Uthernet II takes about a third of the time it did.

**Customizable keyboard shortcuts.** They're on the new Keyboard tab in Settings.

**A new Machine configuration window** (Ctrl+Shift+,) has all the settings for the
emulated machine. If a setting isn't where you left it, look there.

**Safer disks and truer hardware.** Writes to copy-protected and half tracks are
saved even when the image format has no room for them. Casso now has double lo-res
graphics, draws screens that switch video modes partway down, passes the mb-audit
Mockingboard tests, and fixes some hi-res and double hi-res colors.

<a id="v1-35"></a>
### [2026-12-25 · 1.35] Slots of fun

An Apple II with empty slots is a sad thing. This release fills more of them,
rebuilds the printer from the ground up, and gets your Wizardry party out of
the maze.

#### More cards, more memory

**A memory expansion card** adds 256 KB to 8 MB to a ][, ][+, or //e, and
ProDOS uses it as a RAM disk. The //c and //c Plus take up to 1 MB more.
With **a ThunderClock card**, ProDOS on the ][ and ][+ dates your files from your
PC's clock. Add **a second Disk II card** for four 5.25-inch drives, or **a second
Mockingboard** for more sound. In Settings, the cards are on the Slots tab, and
the //c's memory is on the Machine tab.

#### The printer: now in near letter quality

The first ImageWriter II was strictly draft mode. This one is a full 3D model,
lit like the rest of the desk scene, with a clear cover, a color ribbon
cartridge, and lamps that match the print quality your program picks. Turn it
with a drag, zoom in, and pan around while your pages print. If you like your
themes flat, you get the fanfold paper by itself.

<p align="center"><img src="Assets/printer-window.png" alt="The printer window in the Skeuomorphic theme: a lit 3D ImageWriter II with a clear cover, printing a Print Shop page in color that reads Casso, now with a better printer. A toolbar is above it, and a status bar and camera control are below." width="70%" /></p>

#### Wizardry: you are in a maze of twisty little passages, all alike

Wrong game, same problem. And your mage never learned DUMAPIC.

Select a Wizardry disk in Casso Explorer, and everyone on it is listed in the
preview, above a map of every maze level with a green dot on your party. No graph
paper required.

<p align="center"><img src="Assets/wizardry-1-35-party.png" alt="The Casso Explorer preview of a Wizardry I disk in the Dark theme. Five characters are listed with their stats and equipment, and Bart is dead. Below them, a map of maze level 1 has a green dot on Bart's party at 6 east, 6 north." width="633" /><br /><sub>Bart, dead on level 1, and the map to go find him</sub></p>

Click Edit characters for the rest. Teach your mage that spell, raise a level,
or rescue a party that has been lost since 1984. KADORTO brings back the dead.
So does the Status menu, and it never fails. It works with all five Wizardry
games. In Wizardry IV, you edit Werdna and the summoned monsters in each saved
game.

<table align="center" width="100%">
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/wizardry-1-35-editor.png" alt="The character editor on a Wizardry II disk. Bart, John Paul, Pious, Merla, and Dirty Dan are listed at the left. Merla, a level 3 elf mage, is selected, with boxes for attributes, status, hit points, age, and gold above the spells Merla knows: HALITO, MOGREF, KATINO, DILTO, and SOPIC." width="100%" /><br /><sub>Merla, a level 3 mage with 3 hit points</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/wizardry-1-35-spellbook.png" alt="Merla's spell book, headed Study up, test on Thursday. Mage and priest spells are listed by level with check boxes, and DUMAPIC, which reveals the party's location, is selected but not checked." width="100%" /><br /><sub>The spell book, and why Merla gets lost</sub></td>
</tr>
</table>

Swapping disks is quicker too. Right-click a floppy drive in Casso, and the menu
has an Insert command for the last disk you had in it, so going back and forth
between the game disk and the scenario disk takes two clicks.

#### Better copies of protected disks

CassoLink captures and writes tricky disks more reliably: half tracks, extra-wide
tracks, weak bits, and 13-sector disks. Casso also opens DOS 3.2 `.d13` images,
and mounts 5.25-inch 2IMG images in its Disk II drives.

#### Fixed: the Uthernet II on real hardware

The CassoLink disk could fail to find a real Uthernet II and report that there was
no serial card. If that happened to you, update Casso and make a new CassoLink
disk. The wizard can now use DHCP, so you don't have to pick an IP address, and
the 140K disk now boots from storage cards too.

#### New defaults and shortcuts

- Reset is now Ctrl+F12, and power cycle is Ctrl+Alt+P.
- New setups start on the Apple //e Enhanced with a color monitor.
- The drives hide until you point to them.
- The ][+ has a Language Card, so ProDOS boots on it.

<a id="v1-34"></a>
### [2026-12-11 · 1.34] We're off to see the wizard...

A new wizard makes setting up CassoLink the first time incredibly easy. Click
Get started, check off what you have, and the wizard picks the easiest way to
get CassoLink up and running on your Apple computer, then walks you through each step.
Have a Floppy Emu or a storage card? Save the disk image and boot it. Just a
serial cable? Type one short command on the computer, and the wizard writes the
CassoLink disk over the cable. In a few clicks your fresh boot disk is ready to
go. From then on, getting connected is as easy as booting that disk, with zero
keystrokes required.

<table>
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/cassolink-1-34-get-started.png" alt="The CassoLink page in Casso Explorer's Dark theme with no connections: a line about what CassoLink does, a rainbow Apple logo and a PC monitor joined by six dots, three of them lit, a large Get started button, and Take the CassoLink tour and Save CassoLink disk image buttons." width="100%" /><br /><sub>Where it starts</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/cassolink-1-34-wizard-checklist.png" alt="The Get started with CassoLink wizard in the Dark theme, on its What you have page: Apple //c chosen, the built-in serial port on port 1, a null-modem serial cable, and blank 5.25-inch floppies checked." width="100%" /><br /><sub>Check off what you have</sub></td>
</tr>
</table>

#### The Sider hard drive

The Sider from First Class Peripherals comes in 10 MB
and 20 MB, with a full 3D model beside the other drives, and it runs SiderWare
just as the real drive did. Start with a drive that's already partitioned, or
with an empty one and run the SiderWare installer yourself.

**Over CassoLink.** Link an Apple that has a Sider, and Casso Explorer lists
everything on it: the DOS 3.3, CP/M, ProDOS, and Pascal partitions, side by
side. Copy files in and out of any of them, or back up the whole drive to one
image file and restore it later. A Sider image file opens the same way.

#### A no-slot clock

The //e and //c family have a clock chip under the ROM, set
to your PC's time. The ProDOS disks Casso supplies and creates include a clock
driver, so ProDOS dates your files.

#### Floppies load fast

While a 5.25-inch or 3.5-inch disk is in use, the
machine runs at Maximum speed, and the status bar reads Max with
a floppy icon. Turn it off on the Disk page in Settings, or with
`fastFloppies` in a machine's config. For a copy-protected disk that checks
drive timing, right-click its drive and pick Load at real speed. Casso stores
that choice for the disk.

<a id="v1-33-2"></a>
### [2026-12-08 · 1.33.2] Let me give you the nickel tour

Casso Explorer has walkthroughs now. The first time it opens, a welcome card
offers a quick tour of the window, a card for each part of it. Each feature
also has a short walkthrough, which opens the first time you use it. On
cards about a menu or a disk, a pointer moves through the clicks. Sample
disks under the Casso node are there to practice on.

To see any walkthrough again, click See more at the end of the command bar
and choose Walkthroughs. Options turns off the automatic ones.

<table align="center" width="100%">
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/explorer-1-33-2-welcome.png" alt="Casso Explorer in the Dark theme on the Casso node, with the welcome card over the file list. The card is headed Welcome to Casso Explorer, has a paragraph each on disk images and CassoLink, and has No thanks, Show later and Take the tour buttons." width="100%" /><br /><sub>The welcome card on first launch</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/explorer-1-33-2-tour.png" alt="The fourth card of the tour, The Casso node, 4 of 13, pointing at the outlined Casso node in the navigation pane with Stock disks, Demo disks, Sample disks and Disks under it. The card has a paragraph on the folders the node lists and the disks under it, and Close, Show later, Back and Next buttons. The rest of the window is dimmed." width="100%" /><br /><sub>The tour's card on the Casso node</sub></td>
</tr>
</table>

<a id="v1-33"></a>
### [2026-12-04 · 1.33] The one with the shoebox full of floppies

My Apple //c has lived in a box at the back of my closet since the '90s. Now
and then I'd haul it out, plug it into an inappropriately large TV, and
horrify my kids with the chattering floppy drive noises, state-of-the-art HGR2
graphics, and 40-column text UI. That's a bit of an ordeal, and one of my
motivations in building Casso.

Next to it was the other box, a literal shoebox of nostalgia: 150+ mid-'80s
floppies, most double-sided. I needed to get those 300 disks into Casso.

ADTPro copied the first few across a null-modem cable, but every copy is
driven from the Apple's keyboard, and 300 disks is a lot of trips to the
Apple. Then label 300 mystery files by hand? CiderPress II can look inside
them, and it's impressively capable, but that made two tools for one job, with
a third to run the disks.

I wanted one.

So what do you get when you cross CiderPress II, ADTPro, File Explorer... and a
cassowary? **Casso Explorer**, of course.

Every Apple II.\
Every connection medium.\
Every disk image format.\
Every file type.\
And so much more.

It also took a lot more Apple than Casso had. Casso Explorer works with
3.5-inch disks, hard disks, serial cards and Ethernet cards, so Casso had to
emulate all of them first, to test against. This release is both: Casso
Explorer, and all the new hardware.

The last two months building Casso Explorer have been incredible. In a world
of "Minimum Viable Product" releases, I'm proud to have shipped a fully
feature-crept initial release instead. The kids remain horrified by the
clacking, whirring, and '80s graphics, but I regret nothing.

#### Casso Explorer: what's on all these disks?

It's such a faithful clone of Windows' File Explorer that I had to add a
title bar to tell them apart: tabs, a navigation pane, an address bar, search
and a preview pane. Except here, Apple II disk images open like folders, and
ShrinkIt and ZIP archives too. It does everything CiderPress II and ADTPro
do\*, in one unified experience. Then it keeps going.

And I know, nobody uses the preview pane in File Explorer, but trust me--you'll
find it indispensable in Casso Explorer. Keep reading.

_\*Required disclosure, per my legal department. The following minor gaps do
exist:_

- _Casso Explorer is Windows-only; CiderPress II and ADTPro also run on Macs
  and Linux._
- _The original ADT DOS client from the mid-'90s isn't supported, because you
  can simply make a CassoLink boot disk instead._
- _"Every file type" means every Apple II type CiderPress II previews, plus
  everything Windows already previews. Happy to add more file types on
  request._

_No purchase necessary. Void where prohibited. Some assembly required. Contents
may settle during shipping. Your mileage may vary. Do not taunt Happy Fun
Ball._

<table align="center" width="100%">
<tr>
  <td valign="top" width="100%" align="center"><img src="Assets/explorer-1-33-thumbnails.png" alt="Casso Explorer in the Skeuomorphic theme, with a folder of WOZ images as extra large icons. Each icon is the game's boot screen: Bandits, Apple Stellar Invaders, Archon, Choplifter, Hard Hat Mack, Karateka, Lode Runner, Rocky's Boots, Space Quarks, The Print Shop and Where in the World is Carmen Sandiego. In the preview pane, Karateka's boot screen is beside a picture of the disk, its WOZ metadata, and the line Boots on the enhanced Apple //e." width="900" /><br /><sub>Every disk's thumbnail is its boot screen</sub></td>
</tr>
</table>

**Every disk's thumbnail is its boot screen.** Casso Explorer boots each disk
in Casso's emulated Apples, with no window, and saves the picture. The preview
pane lists which Apples the disk boots on. And the 300 mystery captured disk
images? Now a folder of them looks like a shelf of game boxes.

**Every Apple II disk opens.** DOS 3.2 and 3.3, ProDOS, Pascal, CP/M, SOS and
HFS, on 5.25-inch, 3.5-inch and hard disk images, in WOZ, DSK, PO, NIB, 2MG,
HDV and Trackstar (APP) files. ShrinkIt, Binary II, AppleLink (ACU) and ZIP
archives open as folders too, and so do the disks inside them. A gzipped disk
image opens like any other.

**Each file is previewed as it appeared on the Apple.** Applesoft and
Integer BASIC are listed with syntax coloring. Hi-res, double hi-res and super
hi-res pictures appear on a color, green, amber or white monitor, with Casso's
CRT effects. AppleWorks documents, VisiCalc sheets and Merlin source are
formatted, and programs are disassembled with labels. Apple Pascal code files
are listed as p-code or decompiled to Pascal. Saved games from
Ultima, Wizardry and Infocom open as maps, rosters and stats.

<table align="center" width="100%">
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/explorer-1-33-basic.png" alt="Casso Explorer in the Dark theme with the ProDOS Users Disk open. The file list contains ANIMALS, BASIC.SYSTEM, CONVERT, FILER, HYPNOSIS, MOIRE, PRODOS and STARTUP with their dates, types, sizes and load addresses, and ANIMALS is listed in the preview pane as Applesoft BASIC with keywords, variables and strings in different colors." width="100%" /><br /><sub>An Applesoft program, listed</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/explorer-1-33-apple3-picture.png" alt="Casso Explorer in the Phosphor theme, green on black, with the Apple III System Demo disk open. PIE.PIC is selected and previewed on a green monochrome monitor: a pie chart of U.S. schools by grade level, from 1977." width="100%" /><br /><sub>An Apple /// picture in the Phosphor theme</sub></td>
</tr>
<tr>
  <td valign="top" colspan="2" align="center"><img src="Assets/explorer-1-33-savedgame.png" alt="Casso Explorer in the Dark theme with a folder of saved game disks from Infocom, Wizardry and Ultima. The Ultima III player disk is selected, and its saved game is previewed as the map of Sosaria with the party's position, above each character's stats." width="70%" /><br /><sub>An Ultima III saved game: the map and the party</sub></td>
</tr>
</table>

**Search inside the disks.** Search looks inside the disks too, and inside the
archives, and inside the disks inside the archives. Search a folder of images
for a file name, or for text inside a BASIC program or a document, and the
results list the files on the disks that contain it. Find duplicates lists the
disks and files that appear more than once across a collection.

**Files move like files.** Copy, rename and delete them, drag them from one
disk to another, or drag them out to Windows, where BASIC arrives as a
listing, text as text and pictures as PNG files. Drag a Windows file onto a
disk and it goes the other way. A disk image's right-click menu inserts it
into a running Casso, or boots it in a new one.

#### The Disk Inspector: what's wrong with this one?

Some disks in a shoebox don't boot. The Disk Inspector draws a floppy as the
disk itself, track by track and sector by sector, down to the flux timing of a
WOZ 2.1 image. It lists every problem on the disk and repairs the ones it can.
The block inspector does the same for 3.5-inch and hard disk volumes: it maps
the volume, decodes each block's fields, and compares two images file by file.

<table align="center" width="100%">
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/inspector-1-33-flux.png" alt="The Disk Inspector in the Dark theme with Bandits.woz open. The platter is tilted and zoomed in on the flux tracks, each cell colored by its timing, and the Flux tab plots the flux transitions of track 1.5 over a histogram of their intervals." width="100%" /><br /><sub>Flux timing on a copy-protected WOZ image</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/inspector-1-33-blocks.png" alt="The block inspector in the Dark theme with Total Replay's hard disk image open. The map colors each block by its use, and the volume directory block is selected, with its bytes beside the map and its fields decoded below them." width="100%" /><br /><sub>The block inspector on a ProDOS hard disk</sub></td>
</tr>
</table>

#### CassoLink: emptying the shoebox

**A real Apple II, in Casso Explorer.** Connect an Apple to the PC with a serial
cable, a Super Serial Card, an Uthernet II, or even the cassette ports, and its
drives appear in Casso Explorer's navigation pane beside the PC's. Copy files
and whole disks either way, all from the PC. The Apple doesn't require any
software first: Casso Explorer sends the link program to a bare Apple.

**Full Send conquers the shoebox.** Feed disks into every drive on the
Apple, up to eight in all, and the PC does the rest, without even a "next
disk" prompt. And if you forget to swap a disk after it's sent, don't worry
about it--CassoLink won't waste time sending duplicates unless you really want
it to.

**Every image is checked and labeled.** When an image lands on the
PC, Casso boots it with no window to confirm a good capture. A disk that
didn't boot is reported on the PC and on the Apple's screen, so it can be sent
again before it goes back in the box. The image gets a picture of its boot
screen as its thumbnail, and a name from its catalog or from the title on its
boot screen.

**Copy-protected disks come across too.** CassoLink reads a protected disk
whole: every nibble of every track, quarter tracks included, with the timing
between them. It saves the disk as a WOZ image that boots in Casso the way the
floppy boots on the Apple.

<p align="center"><img src="Assets/cassolink-1-33-drives.png" alt="Casso Explorer in the Dark theme, connected to a real Apple //c over a serial cable. The //c's two 5.25-inch drives are listed under CassoLink in the navigation pane: a DOS 3.3 disk in the internal drive and the CassoLink disk in drive 2. The DOS 3.3 disk is open, and HELLO, read from the Apple, is listed in the preview pane as Applesoft BASIC." width="100%" /><br /><sub>A real Apple //c's drives in the navigation pane, over a serial cable</sub></p>

<table>
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/cassolink-1-33-apple-main.png" alt="CassoLink on an Apple //c screen, green on black: Connected on serial port 2 at 115200 baud, both drives idle, and a history of the PC connecting and a Full Send." width="100%" /><br /><sub>CassoLink on the Apple</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/cassolink-1-33-apple-fullsend.png" alt="Full Send on an Apple //c screen, green on black: counts of disks sent, duplicates and bad disks, both drives idle, the Verify and file name prefix options, and the prompt to insert disks and press Space to begin." width="100%" /><br /><sub>Full Send, ready for the shoebox</sub></td>
</tr>
</table>

**And back again.** With the CassoLink ProDOS disk, disk images on the PC
appear on the Apple as ProDOS drives. CFFA and A2Pico storage cards in a PC
card reader open in Casso Explorer too: initialize a card for its adapter, copy
files and disk images onto it, and assign images to expose as drives.

#### The hardware it took

Every piece of hardware that Casso Explorer and CassoLink work with now runs
in Casso. The CassoLink programs, the 3.5-inch disks and the hard disks were
all built and tested on emulated Apples, in Casso's debugger*, before they ran
on real ones.

_*Debugger coming soon, and it will blow you away. (It came: see [1.36](#v1-36).)_

**The Apple //c Plus.** Apple's last 8-bit Apple II, with its 4 MHz
accelerator and its built-in 3.5-inch drive. More 5.25-inch and 3.5-inch drives
plug into its disk port.

**3.5-inch drives.** The Apple 3.5 Drive on the Apple II 3.5 Disk Controller
Card, and the UniDisk 3.5 on its interface card or on the //c's disk port. Both
read and write 800K images, WOZ included, with the sound of a real Sony
mechanism.

**Hard disks.** The ProFile on its interface card, SCSI and SmartPort hard disk
cards, and a fast hard disk firmware written for Casso. Whole collections such
as Total Replay boot from one hard disk image.

**The Super Serial Card and the Uthernet II.** Apple's serial card and an
Ethernet card, for the ][ through the Enhanced //e. Connect the serial card to
a file, or loop its output back to its input. The Uthernet II has access to
your network, with port forwards for programs that listen. CassoLink runs over
both, and over the //c's serial ports.

**Full 3D models.** The UniDisk 3.5, Apple 3.5 Drive, ProFile and
Apple's SCSI hard disk are CAD models built from photographs, with working
lights, slots and buttons. Drop a disk image on one to insert it.

<table align="center" width="100%">
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/desk-1-33-2cplus.png" alt="The desk scene for the Apple //c Plus: the platinum //c Plus monitor at ProDOS 2.4.3, booted from an 800K disk in the 3.5-inch drive beside it" width="100%" /><br /><sub>The //c Plus, booted from an 800K disk</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/desk-1-33-hd20sc.png" alt="The Apple //e desk scene: a Monitor II showing the Total Replay menu of 518 games, on two Disk II drives, with an Apple SCSI hard disk beside them" width="100%" /><br /><sub>Total Replay on a SCSI hard disk</sub></td>
</tr>
</table>

**A Slots tab in Settings.** Every slot is listed with its card. Pick a card for
a slot, choose how many drives it has and which firmware it runs, and swap cards
between slots. The //c and //c Plus get a Ports tab for their two serial ports
and the drives on their disk port.

<table align="center" width="100%">
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/settings-1-33-slots.png" alt="The Settings dialog on its Slots tab for an Enhanced //e: a printer card in slot 1, the Super Serial Card in slot 2, a Mockingboard C in slot 4, a UniDisk 3.5 card in slot 5 and a Disk II in slot 6. The Super Serial Card is selected, and its panel has its mode, baud rate, data format, parity and other settings, with pictures of its two banks of DIP switches set to match." width="100%" /><br /><sub>The Super Serial Card. Its DIP switches follow its settings.</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/settings-1-33-uthernet.png" alt="The Settings dialog on its Slots tab with an Uthernet II in slot 3. Its panel shows the DHCP address and gateway Casso provides, the card's MAC address with a New button, a switch for connections from other computers, and a port forwarding table with a row for adding a forward." width="100%" /><br /><sub>The Uthernet II, with its address and port forwards</sub></td>
</tr>
</table>

#### And a new window around it

The toolbar fits any window width, and a new status bar along the bottom has
quick access to the machine, its speed, the game controller, the mouse, the
monitor, the theme, the volume and the window zoom. In the Skeuomorphic theme
the drives can dock in a bar under the monitor, and in every theme they can
hide until the pointer nears the bottom of the window. Disk images are picked
in a new picker built from Casso Explorer, and double-clicking one in File
Explorer boots it. There's a new Phosphor theme too.

<p align="center"><img src="Assets/desk-1-33-docked-drives.png" alt="Casso in the Skeuomorphic theme running Miner 2049er from Total Replay on an Enhanced //e. Under the Monitor II, the drive bar has Drive 1, a Disk II, empty, and the HD20SC hard disk with Total Replay.hdv. The status bar along the bottom has Apple //e Enhanced, 1 MHz, Controller, Mouse, Monitor, Skeuomorphic, the volume and 100%." width="800" /><br /><sub>The drives docked under the monitor, and the new status bar</sub></p>

<a id="v1-32"></a>
### [2026-10-07 · 1.32] Shiny!

Casso now tells you when a new release is out. Once a day at startup it checks
GitHub, and when a newer version exists a short message appears in the title
bar. Click it to read what changed, including every version you skipped, and
choose Update now to install it and restart, or Update when closed to install it
the next time you close Casso. Copies installed from the MSIX package and from
the release zip both update in place. The download is checked before anything
is replaced, and the old copy is put back if anything goes wrong.

A new General page in Settings holds the update options, the download offers at
startup, and a link to the settings folder.

<table align="center" width="100%">
<tr>
  <td valign="top" width="100%" align="center"><img src="Assets/update-1-32-indicator.png" alt="The right end of Casso's title bar: a download arrow and the words 1.32.0 is calling, in blue, beside the minimize, maximize and close buttons" width="790" /><br /><sub>The title bar when a new release is out</sub></td>
</tr>
<tr>
  <td valign="top" width="100%" align="center"><img src="Assets/update-1-32-dialog.png" alt="The Casso update dialog on its What's new tab: the heading Everything's shiny, Cap'n. A new Casso's in the black, the line Casso 1.32.0 (released 2026-10-07) is available, and the 1.32 highlight, with a link to the release on GitHub and the Skip this version, Update when closed and Update now buttons" width="600" /><br /><sub>What's new since the version running</sub></td>
</tr>
</table>

<a id="v1-31"></a>
### [2026-10-06 · 1.31] Tape it to the limit

Casso now loads and saves cassette tapes on the Apple ][, ][+ and //e. Insert a
WAV, AIFF, MP3 or FLAC recording, type `LOAD` and press Play: the program loads
through the machine's own ROM, exactly as it did from a real tape. Fast loading,
on by default, runs the load at full speed while playing short slices of the
tape's audio at normal pitch, so a load that took minutes takes seconds. `SAVE`
records onto a blank tape, as a 16-bit or an 8-bit WAV. Loading was tested
against the 25 most-downloaded Apple II cassette titles on the Internet Archive.

The tapes play on a Panasonic RQ-309DS, the recorder Apple II owners actually
used. It has a full 3D model, shown beside the drives. All of it works:

- The six keys go down when pressed and latch the way the real mechanism does:
  Record and Play go down together, pressing any key releases the others, and
  Stop or Eject releases them all.
- The tape's spools and the recorder's spindles turn while the tape plays,
  fast-forwards or rewinds.
- The volume wheel on the front turns and sets the tape's volume.
- The counter under the recorder shows the tape position, and clicking it moves
  the tape to a time you type.
- The tape's name is handwritten on the cassette's label, a little differently
  for every tape.

The second drive and the recorder attach and detach from the Storage menu, or by
right-clicking them, so the recorder can be put away when you are not using
tapes.

In the flat themes the tape deck is one more slot in the drive band, beside the
drives, so it takes no extra room.

<table align="center" width="100%">
<tr>
  <td valign="top" width="39%" align="center"><img src="Assets/tape-1-31-desk.png" alt="The Apple //e desk scene: a Monitor II over two Disk II drives, with the Panasonic RQ-309DS cassette recorder beside them, a cassette in its well and Little Brick Out.wav and the counter 0:00 / 2:20 under it" width="100%" /><br /><sub>The recorder beside the drives</sub></td>
  <td valign="top" width="29%" align="center"><img src="Assets/tape-1-31-cassette.png" alt="A close view of the RQ-309DS from above: a cassette in the well under the smoked lid, with Little Brick Out handwritten in blue on its label, white hubs in the spool holes, the speaker grille behind, and the embossed Panasonic badge, condenser mic bars and key legends in front" width="100%" /><br /><sub>The tape's name, written on its label</sub></td>
  <td valign="top" width="32%" align="center"><img src="Assets/tape-1-31-darkmodern.png" alt="Casso in the Dark Modern theme at the DOS 3.3 prompt: the menu and toolbar above the picture, and the drive band below it with Drive 1, Drive 2 and the tape deck side by side, the deck showing Little Brick Out.wav, its Record, Rewind, Fast-forward, Play, Stop and Eject buttons and the counter at 0:00, with a magnified callout of the deck over the picture" width="100%" /><br /><sub>The tape deck in the Dark Modern drive band</sub></td>
</tr>
</table>

<a id="v1-30"></a>
### [2026-10-03 · 1.30] WOZ 2.1 flux support—great Scott!

Casso now supports WOZ 2.1 flux tracks. A flux track holds the timing of every
magnetic transition instead of a stream of bits, which is how Applesauce
preserves copy protection that depends on that timing. Flux tracks play back at
their recorded timing, and at the same speed as bit tracks. Support is
validated with Bandits, Minotaur, Fly Wars, Cyclod, Lemmings and Jellyfish.
Saving a disk with flux tracks leaves the tracks that weren't written to
unchanged.

WOZ disks with flux tracks can also be created in the create dialog or with
`CassoCli disk create --flux`. The `disk create` command can mix bit and flux
tracks on one disk.

Casso now mounts a WOZ disk with unreadable tracks read-only, so the rest of
the disk can be read, and offers to salvage it. Previously the disk failed to
mount.
<a id="v1-29"></a>
### [2026-09-29 · 1.29] Controllers Just Work™

Setting up controllers is now much simpler. Controllers are assigned to Player
1 and Player 2 automatically, in the order you connect them or the order you
first use them. Player 2's controller works the same way as Player 1's unless
you pick otherwise: as a joystick, one or two paddles, or an Atari joystick on
the other jack of the Sirius Joyport. In Joyport mode, every stick, D-pad and
fire button on the controller is mapped for you, so two Xbox controllers can
play a two-player Joyport game with no setup at all.

Profiles are now saved per input mode, so each controller keeps its own
joystick, paddle and Joyport setups, and switching between them no longer means
remapping. One controller's sticks or D-pad can work as separate paddles if you
like, and controllers, joysticks and flight sticks with a throttle or slider now
work like a real paddle's knob. The Controllers page also shows more responsive
views of sticks, paddles and buttons, and we may have snuck in an amusing
surprise or two there too.

<table align="center" width="100%">
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/controllers-1-29-twopaddles.png" alt="The Controllers page in Settings with one Xbox One S controller in Two paddles mode: its left stick X on PDL0 and right stick X on PDL1, each with a Paddle speed slider at 768/s and a live bar beside it at 206 and 76, with the A and B buttons on PB0 and PB1" width="100%" /><br /><sub>Two paddles on one controller</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/controllers-1-29-multiplayer.png" alt="The Controllers page in Settings for two players, both on Automatic: the Xbox Series X|S controller for Player 1 in Joystick mode and the Xbox One S controller for Player 2, whose mode follows Player 1 as Automatic (joystick), with the Series X|S left stick on PDL0 and PDL1 and its live stick readout off center" width="100%" /><br /><sub>Two players, assigned automatically</sub></td>
</tr>
</table>

<table align="center" width="100%">
<tr>
  <td valign="top" width="41%" align="center"><img src="Assets/controllers-1-29-joyport.png" alt="The Controllers page in Settings with the Sirius Joyport: Player 1 on Automatic with the Xbox Series X|S controller on the left jack, and Player 2 on Automatic with the Xbox One S controller, which resolves to the right jack. The left stick, right stick and D-pad all drive left/right and up/down, a scrolling list of buttons and triggers fires, and a top-down drawing of an Atari joystick lights its right marker" width="100%" /><br /><sub>Two players on the Joyport</sub></td>
  <td valign="top" width="59%" align="center"><img src="Assets/controllers-1-29-profiles.png" alt="The toolbar's controller picker on the Apple //e desk scene with Lode Runner running: a submenu for each player, and Player 1's submenu open under three headings, Controller with Automatic, the Xbox Series X|S controller, the Xbox One S controller checked and keys as a joystick, Mode with Joystick checked above the two Joyport jacks, Paddle and Two paddles, and Profile with Default checked and New... at the bottom" width="100%" /><br /><sub>Controller, mode and profile on the toolbar</sub></td>
</tr>
</table>

<a id="v1-26"></a>
### [2026-09-19 · 1.26] A real installer

Casso installs from an MSIX package, which adds it to Start and puts `casso`
and `cassocli` on PATH.

### Earlier releases

Each links to its full write-up in [docs/WhatsNew.md](docs/WhatsNew.md).

| Date | Release | Highlights |
|---|---|---|
| 2026-09-25 | [1.28](docs/WhatsNew.md#v1-28) | Sirius Joyport |
| 2026-09-24 | [1.27](docs/WhatsNew.md#v1-27) | Separate controller profiles for each player |
| 2026-09-16 | [1.25](docs/WhatsNew.md#v1-25) | Game controllers and joysticks |
| 2026-09-10 | [1.24](docs/WhatsNew.md#v1-24) | The //e's own character ROM, Applesoft round-trip fixes, and a faster //c startup |
| 2026-09-06 | [1.23](docs/WhatsNew.md#v1-23) | Mockingboard speech matched to the real chip, and source to a running disk in one step |
| 2026-08-31 | [1.22](docs/WhatsNew.md#v1-22) | Nibble images (`.nib`, `.nb2`), and disk decoding up to 100x faster |
| 2026-08-29 | [1.21](docs/WhatsNew.md#v1-21) | A real-time 3D desk scene: period monitors and drives modeled in CAD, lit and shadowed |
| 2026-08-27 | [1.20](docs/WhatsNew.md#v1-20) | `CassoCli disk`: make disks and move files on and off them, and AS65's exact command line |
| 2026-08-27 | [1.19](docs/WhatsNew.md#v1-19) | The Mockingboard speaks, driven by the SSI 263A's own ROM read off the die photographs |
| 2026-08-25 | [1.18.1](docs/WhatsNew.md#v1-18-1) | Monochrome monitors show all 560 dots of double hi-res |
| 2026-08-21 | [1.18](docs/WhatsNew.md#v1-18) | Merlin source assembles unmodified, verified against the Merlin Pro disk |
| 2026-08-20 | [1.17](docs/WhatsNew.md#v1-17) | Salvage a damaged `.woz` into a structurally correct copy |
| 2026-08-10 | [1.16](docs/WhatsNew.md#v1-16) | Create blank, bootable disks in the app, and a write-protect toggle |
| 2026-07-28 | [1.15](docs/WhatsNew.md#v1-15) | MousePaint works again on the //c |
| 2026-07-26 | [1.14](docs/WhatsNew.md#v1-14) | An emulated ImageWriter II with a live 3D preview and real print-head sound |
| 2026-07-25 | [1.13](docs/WhatsNew.md#v1-13) | Emulation and rendering performance |
| 2026-07-22 | [1.12](docs/WhatsNew.md#v1-12) | The first skeuomorphic CRT monitor |
| 2026-07-19 | [1.11](docs/WhatsNew.md#v1-11) | The stable undocumented 6502 opcodes, validated against Harte |
| 2026-07-18 | [1.10](docs/WhatsNew.md#v1-10) | The //c's 80/40 and keyboard switches |
| 2026-07-16 | [1.9](docs/WhatsNew.md#v1-9) | Write-protect indicator |
| 2026-07-15 | [1.8](docs/WhatsNew.md#v1-8) | The Apple //c and //e Enhanced, on a new 65C02 core |
| 2026-07-12 | [1.7](docs/WhatsNew.md#v1-7) | Mockingboard sound card |
| 2026-07-08 | [1.6.2](docs/WhatsNew.md#v1-6-2) | Reliable disk writes |
| 2026-07-07 | [1.6](docs/WhatsNew.md#v1-6) | Disk picker search, and the Dxui UI library |
| 2026-06-03 | [1.5.1523](docs/WhatsNew.md#v1-5-1523) | Play action games from the keyboard, with hardware-faithful auto-repeat |
| 2026-05-30 | [1.5.1395](docs/WhatsNew.md#v1-5-1395) | Themed first-run downloads |
| 2026-05-30 | [1.5.1289](docs/WhatsNew.md#v1-5-1289) | Copy-protected Broderbund games boot from unmodified images |
| 2026-05-26 | [1.4.1171](docs/WhatsNew.md#v1-4-1171) | Themed chrome, CRT effects, and skeuomorphic drives |
| 2026-05-15 | [1.3.670](docs/WhatsNew.md#v1-3-670) | Disk II mechanical audio |
| 2026-05-09 | [1.3.509](docs/WhatsNew.md#v1-3-509) | Apple //e fidelity: aux RAM, the Language Card, and a cycle-accurate Disk II |
| 2026-05-03 | [1.0.244](docs/WhatsNew.md#v1-0-244) | The first GUI emulator, for the Apple ][, ][+ and //e |
| 2026-04-28 | [0.9.32](docs/WhatsNew.md#v0-9-32) | An AS65-compatible assembler, and a Harte-validated 6502 |
| 2024-11-24 | [My6502](docs/WhatsNew.md#origin) | Where it started: a 6502 emulator |

## Features

### Debugger

**Debug > Debugger...** (F7) opens a full debugger beside the emulator, on every
machine.

- **History.** Step, run, and seek backward as well as forward. The Wayback
  Machine's timeline shows pictures of the screen, and a click on one goes back
  to that moment. History is on by default, and **Tools > Options...** sets how
  much memory it uses.
- **Breakpoints** on addresses, source lines, memory, opcodes, interrupts, the
  video beam, and disk activity, with conditions and messages.
- **Source debugging** for as65, Merlin, ca65, Applesoft BASIC, and C from
  llvm-mos. C programs from cc65 have source lines, breakpoints, and stepping.
- **Heat map and profiler**, with routines, a call tree, and a flame graph.
- **Device panels and logs** for the disks, video, sound, serial ports, network,
  interrupts, and more.
- **Command modes** for AppleWin, the Apple II Monitor, GSSquared, and WinDbg.
- **Automation** through `CassoCli debug` scripts, a
  [debug channel](docs/DebugChannel.md) that other tools can connect to, and an
  [MCP server](docs/DebuggerForAgents.md) for AI assistants.

Start with the [tutorials](docs/Debugger-Tutorial.md). Everything is in the
[reference](docs/Debugger-Reference.md), and every command is in the
[command list](docs/Debugger-Commands.md).

### Machines

Apple ][, ][+, //e, //e Enhanced, //c and //c Plus, from data-driven machine configs in
`Machines/<Name>/<Name>.json`. The //e brings 80-column text, auxiliary RAM, and
an audit-correct Language Card state machine; the //e Enhanced and the //c run a
65C02. The //c models its slotless phantom-slot firmware map, the built-in IWM
drive plus a connectable external one, dual 6551 serial ports, and the //c mouse
driven by the machine's own mouse firmware. Its two latching case switches are
modeled on a control strip: **80/40** drives `$C060`, and the **keyboard** switch
flips the typed stream to Dvorak. The ][, ][+, //e and Enhanced //e support
Apple's Super Serial Card in slot 2.

The Apple /// and Apple /// Plus boot SOS disks, run Business BASIC, and run
Apple II software in Apple II emulation. They have up to 256 KB of memory, four
Disk /// drives, and a ProFile hard disk of 5 MB or 10 MB.
[docs/Apple3.md](docs/Apple3.md) covers their settings, drives, and keys.

On first launch Casso fetches the ROMs and Disk II audio samples it needs, with
your consent, and its boot disk picker offers the DOS 3.3 System Master and
ProDOS Users Disk, downloaded from the Asimov archive when picked, so a fresh
`Casso.exe` boots to a usable BASIC prompt with nothing installed by hand.
`Machines/` and `Devices/` are fully runtime-managed — delete either and the
next launch rebuilds it.

### Machine states

**File → Save state** writes the whole machine to a `.cassostate` file: memory,
the CPU, every device, and the disks in its drives, including writes not yet
saved to their image files. **File → Load state** returns the machine to that
moment, in the same session or a later one. The disks come from the state file
itself, so one file is a complete session you can send to someone else. A state
loads on the same kind of machine with the same ROM images.

Casso also saves each machine's state when you exit or switch to another
machine, and resumes it the next time you start that machine, so you pick up
where you left off. A launch with disks or a tape on the command line starts
fresh instead, and at exit Casso prompts before replacing the saved state,
with its date, time and screen. Turn this off with **Automatically save
the machine state at exit and resume at startup** on **Settings → General**.
States are saved in `%LOCALAPPDATA%\Casso\SavedState\`. When a saved state can't
be loaded, Casso adds its date and time to the file's name so the next exit
doesn't replace it, and offers to delete it if it's damaged.

### CPU

All 56 standard 6502 mnemonics plus the 65C02 set, and every undocumented NMOS
opcode, including the unstable ones and the JAMs that halt the CPU.
Cycle-accurate IRQ/NMI infrastructure. Validated against
[Klaus Dormann's functional test suite](https://github.com/Klaus2m5/6502_65C02_functional_tests)
(full pass) and [Tom Harte's SingleStepTests](https://github.com/SingleStepTests/ProcessorTests),
which check both what every instruction computes and what it costs in cycles.
The vectors are authored elsewhere, which makes them an independent oracle
rather than a restatement of our own assumptions. Per-opcode mnemonics,
addressing modes, lengths and cycle counts for both cores are in
[docs/cycle-reference.md](docs/cycle-reference.md), generated from the
instruction tables so it describes this build rather than a 6502 in general.

### Display

40- and 80-column text, Lo-Res, Double Lo-Res, Hi-Res, and Double Hi-Res, rendered through D3D11. Color,
green, amber, and white monitors each decode for the monitor you picked rather
than tinting a color decode — on a monochrome monitor both graphics modes show
the full 560 half-dot stream.

Optional **CRT effects** — scanlines, phosphor bloom, color bleed, persistence
trails, contrast and gamma — each independently toggleable with its own sliders.
Per-monitor presets seed defaults, themes can override, and your tweaks persist
on top of either. Machine configuration gets out of the way as you scrub a control:
the panel fades and only the focused control stays opaque, so you can judge every
parameter change against live output.

<p align="center"><img src="Assets/feat-crt-effects.png" alt="The CRT effects tab: the picture and text color dropdowns, then brightness, contrast, gamma, scanlines, bloom, color bleed and persistence" width="540" /></p>

The **CRT monitor** that frames the display is one of the CAD models pictured
in [the 1.21 write-up](docs/WhatsNew.md#v1-21), lit and shadowed with the rest
of the desk scene. It can be turned off with **3D CRT monitor**
on **Settings → Theme**. The picture is then flat, with the drives below it.
Alt+Enter goes full screen: every chrome band hides and the glass
fills the screen edge to edge, with the drives available as an overlay strip
from the View menu.

<p align="center"><img src="Assets/feat-fullscreen.png" alt="Casso full screen: Lode Runner filling the whole display, with only the rounded corners of the glass left of the desk scene" width="100%" /></p>

**Screenshots** land as a PNG in `Pictures\Casso Screenshots` and on the
clipboard at the same time, from the toolbar camera, **Edit → Copy screenshot**
or **Ctrl+Alt+C**. Three modes pick what a shot is of: the whole scene, the
screen alone with its CRT effects, or the raw 560x384 image at native
resolution. Each file carries what it was a picture of — machine, monitor,
CRT settings and scene pose — in its own metadata, so a render bug dragged
into an issue arrives with the settings that produced it.

### Themed chrome

Casso's entire UI renders onto the same D3D11 framebuffer that draws the
emulator video, through a native Direct2D / DirectWrite pipeline — no
third-party UI engine. **Four built-in themes** (Skeuomorphic, Phosphor, Dark
Modern, Retro Terminal) hot-swap from **Settings → Theme** with no restart and no
machine reset. Each ships under `Resources/Themes/<Name>/` with a `theme.json`
describing colors, CRT defaults, drive visuals, and other UI tokens; see
[docs/themes/AUTHORING.md](docs/themes/AUTHORING.md) for the authoring surface.
The flat themes keep the chrome to a menu, a toolbar and a slim drive
bar, so the picture gets the window. Three of them are
[at the top of this page](#casso).

Retro Terminal turns the CRT effects up: scanlines at three quarters strength,
a wide bloom and color bleed, all still yours to adjust on the CRT effects tab.
Here is what that does, on one letter of the demo's title:

<table align="center"><tr>
  <td valign="top" align="center"><img src="Assets/theme-crt-off.png" alt="A letter of the Retro Terminal title with the CRT effects switched off: flat green strokes with hard edges" width="400" /><br /><sub>effects off</sub></td>
  <td valign="top" align="center"><img src="Assets/theme-crt-on.png" alt="The same letter with the effects on: scanlines cutting through every stroke, and the bloom lighting the scanline gaps next to each lit pixel" width="400" /><br /><sub>effects on</sub></td>
</tr></table>

<p align="center"><sub>The same pixels, one capture apart, doubled with nearest-neighbor so every screen pixel is a whole block. Nothing else changes: same picture, same phosphor, same brightness. Watch the scanline gaps immediately beside a lit pixel -- that is the bloom, and it is why the strokes look like they are glowing rather than merely striped.</sub></p>

**The drives are full 3D Disk II models**, the same CAD objects as the
monitor, with the DRIVE 1 and IN USE marks, the `disk ][` logotype and the
cassowary badge molded into the faceplate. An empty drive rests with its door
open, as the real one does; mounting a disk swings the door shut on its
cantilever, and ejecting swings it open again. The IN USE lamp is a real red
light in the shading pass, lit whenever the motor runs. The mounted image's
name sits under each drive, and a write-protected disk wears a padlock beside
its name, with hover text explaining why it is protected. Click a drive's door
to pick an image, or drag one onto the drive. The picker lists only the images
that drive can use, most recently used first.

<p align="center"><img src="Assets/feat-disk-picker.png" alt="The picker for drive 1: the Casso node's list of 5.25-inch images with Form factor, Formatted size, File system and Volume name columns, the Stock disks and Demo disks nodes in the tree, and Create new disk, Insert and Cancel at the bottom" width="700" /></p>

<p align="center"><img src="Assets/feat-drive-widgets.png" alt="Two Disk II drives on the desk: Drive 1 loaded with Karateka.woz, its red IN USE lamp lit and a padlock beside the name, Drive 2 empty with its door open" width="700" /></p>

**Floppies load fast.** While a 5.25-inch or 3.5-inch disk is being read or
written, the machine runs at Maximum speed, and the status bar reads Max with
a floppy icon. Turn it off on the **Storage** tab in Machine configuration, or with
`fastFloppies` in a machine's config. For a copy-protected disk that checks
drive timing, right-click its drive and pick Load at real speed. Casso stores
that choice for the disk.

**A cassette recorder sits beside the drives** on the ][, ][+ and //e: a
Panasonic RQ-309DS, the deck Apple II owners actually loaded tapes from.
Insert a WAV, AIFF, MP3 or FLAC recording, type `LOAD` and press Play; with
fast loading on, the program loads in seconds. Type `SAVE` to record onto a
blank tape. The keys, the volume wheel and the counter all work, and the tape's
name is written on the cassette's label. Detach the recorder from the
Storage menu, or by right-clicking it, if you don't use tapes.

**Machine configuration** (Ctrl+Shift+,) has the machine and its slots,
emulation speed, disk write mode, floppy sound and mechanism, write protect, the
CRT controls, controllers, and printer options. Selecting a new machine on the
Machine tab immediately shows that machine's settings on the other tabs.
**Settings** (Ctrl+,) has the options for Casso itself: updates, the theme,
screenshots, and the keyboard. Both windows are non-modal, can be open at the
same time, and have full keyboard navigation. Preferences persist to
`%LOCALAPPDATA%\Casso\UserPrefs.json` — global UI state under `global`,
per-machine deltas under `machines`.

<p align="center"><img src="Assets/feat-settings.png" alt="The Machine tab: machine and CPU speed dropdowns, the clock speed and memory, and the list of internal devices, in the Machine configuration window, beside tabs for Slots, Storage, CRT effects, Controllers, and Printing" width="540" /></p>

Change the menu commands' shortcuts on the **Keyboard** tab in Settings, which
**F1** also opens. The tab warns about a shortcut that another command or the
emulated machine uses, and has a button to go back to the defaults. The PC keys
for Open Apple, Closed Apple, and the two joystick buttons are there too.

Press **F10** to drive the painted chrome from the keyboard: a Tab focus ring
walks the menu titles, the bars and the flat drive widgets, and never leaks
keystrokes through to the emulated keyboard.

### Disks

A Disk II controller that models quarter-track head positioning and the Logic
State Sequencer faithfully enough to boot original, copy-protected Broderbund WOZ
images straight off the wire — protection schemes and all.

| Karateka | Choplifter | Lode Runner |
| :---: | :---: | :---: |
| ![Karateka on the Apple //e desk scene, the hero squaring off with the first guard](Assets/game-karateka.png) | ![Choplifter's title screen on the desk scene, the drive lamp still lit from loading](Assets/game-choplifter.png) | ![Lode Runner's demo running on the desk scene](Assets/game-loderunner.png) |

`.woz` (including WOZ 2.1 flux tracks), `.dsk`, `.do`, `.po`, `.nib`, `.nb2`,
`.2mg` and DOS 3.2 `.d13` images all mount — drag one onto a drive, pick it in the drive's picker, or name it on
the command line. Casso can **create blank disks in-app** — DOS 3.3, ProDOS, or
unformatted raw media, across WOZ (with bit or flux tracks), DSK, PO and NIB,
optionally bootable from the stock masters — and a created disk is usable
immediately, with no `INIT` step.

<p align="center"><img src="Assets/feat-create-disk-picker.png" alt="New disk image dialog opened from a drive's picker: file name, image type, format, size and volume fields, and a Bootable checkbox" width="540" /></p>

Mounted disks carry a **write-protect toggle**: WOZ and 2IMG images have the flag
inside the file so it travels with the image, sector formats use the host file's
read-only attribute, and a protected disk fails a guest `SAVE` with `WRITE
PROTECTED` just like the notch tab on real media. Dirty disks flush when the
drive motor spins down, so changes survive a crash or a force-quit.

Inserting a `.woz` checks its integrity. If the checksums are wrong or some
tracks can't be read from the file, Casso mounts it read-only to prevent further
loss and offers to **salvage** what it can into a structurally correct copy.

<p align="center"><img src="Assets/feat-salvage.png" alt="Salvage dialog listing total, verified, recoverable and lost sectors for a damaged disk" width="560" /></p>

### Sound

Speaker audio through WASAPI on a dedicated event-driven render thread that keeps
the device fed regardless of emulation cadence.

**Disk II mechanical audio** mixes in alongside it: stereo motor hum, head-step
clicks, track-0 and max-track bumps, insert and eject. Per-drive equal-power
panning places Drive 1 left and Drive 2 right in two-drive profiles. Contiguous
step bursts during DOS RWTS recalibration fuse into a continuous seek buzz
instead of N overlapping clicks. Recordings come from the
[OpenEmulator](https://github.com/openemulator/libemulation) project, downloaded
on first run with consent.

A **Mockingboard** in slot 4 of the ][+ and //e profiles, built from two
clean-room chip cores written off the datasheets: a reusable 6522 VIA and the
AY-3-8910 PSG (three tone voices, noise, envelope), with VIA Timer 1 driving the
periodic IRQs music players use for tempo. The default is the **Mockingboard C**
— the sound card plus Sweet Micro's speech option — and the **A** stays
selectable. *Ultima IV*, *Skyfox*, and *Music Construction Set* get their real
soundtracks back.

### Printer

A full **Apple ImageWriter II** on a parallel card in slot 1, default on the ][,
][+, //e and //e Enhanced, and on port 1 of the //c and //c Plus. Attach it to a
parallel card or a Super Serial Card on the Slots tab, or to either //c port on
the Ports tab. `PR#1` lists a BASIC program or `CATALOG`s a disk in
an original 95-glyph dot-matrix font, and The Print Shop prints banners, signs
and greeting cards in four-color glory, its command set locked from real byte
captures.

<p align="center"><img src="Assets/printer-preview.png" alt="Casso at The Print Shop's sign print menu on an Apple //e, beside the live 3D ImageWriter II preview with the printed sign on fanfold paper" width="100%" /></p>

Output appears in a live 3D preview — the project's own CAD model — with fanfold
paper, tractor-feed holes and perforations feeding out of the platen as you
watch. One print-head clock drives the whole illusion: the carriage sweeps
bidirectionally at true draft speed laying ink column by column, and the
[mechanical sound](https://github.com/BleuLlama/ImageWriterIISimulator) is gated
to what the head is actually doing. Any printout delivers three ways without
re-printing — **Save** as PNG, **Copy** to the clipboard, or **Print** to a real
Windows printer — and the paper stays loaded until you tear it off, so a pending
printout survives across sessions.

### Network

An **Uthernet II** Ethernet card (WIZnet W5100) for the ][, ][+, //e and //e
Enhanced. It is off by default; pick it for a slot on the **Slots** tab in
Machine configuration. Its MAC address, LAN access and port forwards are there too.
The W5100's TCP and UDP sockets open as Windows sockets on the PC's network.
Software that uses the chip's raw Ethernet mode, such as IP65 and ADTPro's
Ethernet client, gets a built-in virtual network: a DHCP server, DNS relayed to
the PC's DNS server, the PC itself at 10.0.65.1, and port forwards to servers on
the Apple II.

### Serial ports

Connect a Super Serial Card or either //c port to:

- a **Hayes-compatible modem** that dials BBSes over the internet, and answers
  calls
- a **TCP connection**, to a host or from one
- a **COM port** on the PC, for real serial hardware
- a file, for output or input, or a loopback plug
- the **ImageWriter II**

Pick the connection on the **Slots** or **Ports** tab in Machine configuration.
See [docs/Serial.md](docs/Serial.md).

<table>
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/serial-1-36-ports.png" alt="The Ports tab of Machine configuration for an Apple //c. Port 1 has an ImageWriter II, and port 2 has a modem. The modem's options are a switch for incoming calls, the IP address and port for them, and Telnet." width="100%" /><br /><sub>A //c with a printer on port 1 and a modem on port 2</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/serial-1-36-devices.png" alt="The same page with the Device list open: None, ImageWriter II, Loopback plug, Write output to file, Read input from file, COM port, TCP port 6502 on this PC, TCP connection, and Modem." width="100%" /><br /><sub>The devices you can connect to a serial port</sub></td>
</tr>
</table>

<p align="center"><img src="Assets/serial-1-36-bbs.png" alt="An 80-column terminal on an emulated Apple //e. ATDT dials a host, the modem replies CONNECT 9600, and the menu of a demo BBS follows." width="660" /><br /><sub>Dialing a demo BBS from an Apple //e</sub></p>

<p align="center"><img src="Assets/serial-1-36-log.png" alt="The debugger's serial log during an XMODEM download. The graph has a lane for each signal of the port, zoomed in to a third of a second. The list has each XMODEM block and the ACK for it, and the hex view of block 6 has labels on the header, data, and checksum." width="660" /><br /><sub>The debugger's serial log, zoomed in on an XMODEM download</sub></p>

### Memory expansion

A **memory expansion card** is a RAM disk for ProDOS, called `/RAM4` when it is
in slot 4. On the ][, ][+, //e, and //e Enhanced, pick it on the **Slots** tab
in Machine configuration, with 256 KB to 8 MB. It runs firmware written for Casso. On the //c
and //c Plus, choose 256 KB to 1 MB on the **Machine** tab, and the machine's
ROM runs it. Files on the RAM disk survive a reset, but not a power cycle.

A **RamWorks III** goes in the auxiliary slot of a //e or //e Enhanced, in place
of the extended 80-column card. Pick it in the **Auxiliary** row of the **Slots**
tab, with 256 KB to 3 MB. Programs written for a RamWorks use all of it. ProDOS
needs a RamWorks RAM disk driver, and without one has the same 64 KB `/RAM` disk
as with the extended 80-column card. The RamWorks is off by default, since a
program that writes to `$C073` for another reason would switch memory banks. A
//e can have a RamWorks and a memory expansion card.

### Z80 cards and CP/M

CP/M needs a Z80, and Casso has three ways to add one:

- The **Microsoft SoftCard** for the ][, ][+, and //e. Put it in a slot on the
  **Slots** tab in Machine configuration.
- The Microsoft **Premium SoftCard IIe** for the //e. Choose it for the
  auxiliary slot, below slot 7 on the **Slots** tab.
- An Applied Engineering **Z-RAM** board for the //c. Choose a **Z-RAM II** or
  a **Z-RAM Ultra 3** on the **Machine** tab.

Boot a CP/M disk and CP/M starts at its `A>` prompt. The Premium SoftCard IIe
needs the CP/M that Microsoft made for it. WordStar, Turbo Pascal,
and Microsoft BASIC run, and CP/M prints to the parallel printer card. The
Z-RAM boards also add 256 KB to 960 KB of memory, which CP/AM uses as a RAM
disk. The Z-RAM Ultra 2 and Ultra 3 have a clock, set from the PC's clock. A
//c has room for a Z-RAM or the memory expansion card, but not both, and a
Z-RAM doesn't fit the //c Plus.

The Z80 passes Tom Harte's SingleStepTests for the Z80 and the ZEXDOC and
ZEXALL exercisers.

The debugger works on Z80 code as well as 6502 code. See
[Z80 code](docs/Debugger-Reference.md#z80-code) in the debugger reference.

### Clocks

ProDOS dates your files from the PC's clock, through either of two devices:

- A **ThunderClock card** for the ][, ][+, //e and //e Enhanced. Put it in any
  slot on the **Slots** tab in Machine configuration. ProDOS has a driver for
  it, so any ProDOS disk works.
- A **no-slot clock** in the //e, //e Enhanced, //c and //c Plus, on by default.
  ProDOS reads it through a driver on the ProDOS disks Casso supplies and
  creates.

ProDOS works out the year for a ThunderClock from the month, day and weekday,
and each version covers only a few years. ProDOS 2.4.3 covers 2023 through
February 2028. In an older ProDOS, the month, day and time are right but the year
is wrong. With the no-slot clock's driver, the year is right in every version.

### Input

Analog game I/O via the PREAD timer, and a **Map arrows to joystick** mode that
puts the arrow keys on paddle 0/1 with **X** / **Z** on buttons 0/1 (change
them on the **Keyboard** tab in Settings), so
*Karateka*, *Choplifter* and *Lode Runner* play from the host keyboard with no
physical stick. The //e keyboard generates hardware-faithful auto-repeat — initial
delay, then steady cadence — rather than leaning on host-OS key repeat, so
timing-sensitive arrow input behaves the way it did on real hardware.

Physical game controllers (Xbox controllers, gamepads, joysticks and flight
sticks) can drive the Apple's paddles and buttons too. Controllers are assigned
to Player 1 and Player 2 automatically, and each works as a joystick, one or two
paddles, or an Atari joystick on either jack of a Sirius Joyport on the ][, ][+
or //e, with profiles for each configured on the **Controllers** tab in
Machine configuration.

### Assembler and CLI

`CassoCli` is a from-scratch reimplementation of Frank A. Vorstenbosch's **AS65**,
intended as a drop-in replacement: macros, conditional assembly, the full
expression evaluator, `equ`/`=` constants, `include`, the three-segment model,
AS65-style listings, and AS65's command line exactly — values attached to flags,
flag concatenation, `-x` for the 65C02, and exit codes 0 through 3 carrying the
meanings the AS65 manual gives them.

It also assembles **Merlin** (Glen Bredon's Merlin Pro), in the absolute subset
that needs no linker, verified byte-for-byte against six objects from the Merlin
Pro 2.23 distribution disk. A dialect is a directive table and a line model behind
one profile seam, sharing the two-pass engine, expression evaluator and opcode
tables.

**ca65** source assembles to object files in cc65's format, and `CassoCli ld65`
links them with cc65 libraries and linker configurations. `CassoCli cl65` does
both in one step, `CassoCli ar65` creates libraries, and `CassoCli od65` prints
the contents of object files. The commands and options match cc65's, and the two
sets of tools can be mixed in one build. C source needs the compiler in cc65.

Beyond assembling, a `run` subcommand loads and executes a binary or source, and a
`disk` subcommand closes the build loop: `create`, `init`, `list`, `get`, `put`,
`delete`, `mkdir`, `rmdir`, `boot`, `sectorread`, `sectorwrite`, `blockread` and
`blockwrite`, on DOS 3.3 and ProDOS volumes across `.dsk`, `.do`, `.po`, `.woz`,
`.nib` and `.nb2` alike. Every ProDOS subdirectory is reachable by full path, and
`list --recurse` covers a directory and everything under it.

Full reference: **[docs/Assembler.md](docs/Assembler.md)**.

### Testing

**More than 20,000 unit tests** covering CPU encoding and addressing, assembler features,
the audio pipeline, the 6522 VIA and AY-3-8910, //e MMU and Language Card, video
timing, the Disk II nibble engine, WOZ and nibblized formats, DOS 3.3 and ProDOS
file read/write, the printer pipeline, and reset semantics.

`HeadlessHost` drives the emulator with no Win32 window for deterministic
integration tests — cold boot, disk boot, framebuffer hashing, reset. A separate
scenario suite boots a real 6502 over images the command line just wrote and
checks what the guest makes of them, because that is the only oracle for "the disk
is right" that our own reader cannot satisfy by agreeing with itself.

Harte vectors run at 200 per opcode on every build, checking each instruction's
final state and its cycle count, undocumented opcodes included; the full 10,000
per opcode are an opt-in download and are what you run when touching the CPU
core. See [docs/testing.md](docs/testing.md).

## Install

From the [latest release](https://github.com/relmer/Casso/releases/latest):

- `Casso-<version>.msixbundle`: start here. It works on Intel, AMD, and ARM
  PCs. Open it to install. Windows adds the programs to Start and to PATH.
- `Casso-<version>-x64.zip`: a portable copy for Intel and AMD PCs. Unzip it
  anywhere. The programs are in its `Casso-x64` folder.
- `Casso-<version>-ARM64.zip`: a portable copy for ARM PCs, such as Snapdragon
  laptops. The programs are in its `Casso-ARM64` folder.

Casso is also on winget: `winget install relmer.Casso`. Each version goes
through winget's review first, so winget can lag a few days behind the release.

What to run:

- **Casso**: the Apple II emulator.
- **CassoExplorer**: browse, open, and convert disk images, and move files on
  and off them.
- **CassoCLI**: assemble and disassemble 6502 code and work with disk images
  from the command line.

Casso checks for new releases and updates itself in place.

## Requirements

- Windows 10/11
- PowerShell 7 (`pwsh`) for build/test scripts
- Visual Studio 2026 (v18.x)
  - Workload: **Desktop development with C++**
  - Components: MSVC build tools, Windows SDK, C++ unit test framework
  - Optional: MSVC ARM64 build tools (for ARM64 builds)
- Optional: VS Code (repo includes `.vscode/` tasks)

## Quick Start

### Build

```powershell
# Build Debug for current architecture (Ctrl+Shift+B in VS Code)
.\scripts\Build.ps1

# Build Release
.\scripts\Build.ps1 -Configuration Release

# Build both configurations for this architecture
.\scripts\Build.ps1 -Configuration All

# Build all platforms
.\scripts\Build.ps1 -Target BuildAllRelease

# Rebuild with code analysis (warnings as errors)
.\scripts\Build.ps1 -Configuration Release -RunCodeAnalysis
```

Each checkout has separate settings, so the walkthroughs in Casso Explorer, the
debugger, and the disk inspector open again in a new one. To turn them off for
every build:

```powershell
reg add HKCU\Software\Casso /v NoWalkthroughs /t REG_DWORD /d 1 /f
```

### Test

```powershell
# Build and run tests
.\scripts\RunTests.ps1

# Or use VS Code: Run Tests (current arch)
```

### Run the emulator

Run `Casso` with no arguments for an Apple //e, or the machine you picked last
time, with the disk it had last time. ROMs are fetched on first launch, with
your consent; the boot disk picker then offers the DOS 3.3 System Master and
ProDOS Users Disk, which Casso downloads from the Asimov archive when one is
picked.

The release zip carries `Apple2\Demos` beside the executable, holding
casso-rocks, the two Mockingboard speech demos and the tone demo, so the picker
offers them and the paths below work from a downloaded build as well as a
source tree.

```powershell
# Launch the emulator (defaults to the Apple //e Enhanced)
Casso

# Pick a machine
Casso --machine Apple2e

# Boot a disk in drive 1
Casso --machine Apple2e --disk1 "Apple2\Demos\casso-rocks.dsk"

# Both drives
Casso --machine Apple2c --disk1 "side-a.woz" --disk2 "side-b.woz"

# Every option, in a dialog. Anything Casso cannot read gets the same dialog
# and no emulator.
Casso --help
```

Machine names come from `Resources/Machines/<Name>/`: `Apple2`, `Apple2Plus`,
`Apple2e`, `Apple2eEnhanced`, `Apple2c`. ROM images live under
`Machines/<Name>/` and shared device boot ROMs under `Devices/<Family>/`.

### Assemble and run

`CassoCli` takes the dialect as a subcommand, and its flags follow AS65's
command line exactly. A few common builds:

```powershell
# Assemble a source file, with a listing
CassoCli as65 input.a65 -ooutput.bin -llisting.txt

# 65C02 source
CassoCli as65 input.a65c -x -ooutput.bin

# Merlin source
CassoCli merlin SOURCE.S

# ca65 source, to a program in one step
CassoCli cl65 prog.s -o prog.bin

# ca65 source, to object files and then a program
CassoCli ca65 main.s
CassoCli ca65 print.s
CassoCli ld65 main.o print.o -C apple2-asm.cfg -o prog.bin

# Object files, to a cc65 library
CassoCli ar65 a game.lib print.o sound.o

# The exported symbols of an object file
CassoCli od65 --dump-exports print.o

# Assemble and run in one step
CassoCli run input.a65 --as65

# Disassemble a binary to source that assembles to the same bytes
CassoCli disasm prog.bin --org 6000 --out prog.a65

# Assemble straight onto a bootable disk, then BRUN PROG at the prompt
CassoCli disk create mydisk.dsk --bootable
CassoCli as65 prog.a65 --disk mydisk.dsk --as PROG
Casso --disk1 mydisk.dsk
```

Every option, output format and exit code is in
**[docs/Assembler.md](docs/Assembler.md)**, including rebuilding into a disk Casso
already has mounted.

## Project Structure

```
Casso.sln
├── CassoCore/     Static library — CPU emulator, assembler, parser, opcode table
├── CassoEmuCore/  Static library — Apple II devices, video modes, audio generator + drive-audio mixer
├── Dxui/          Static library — reusable Direct2D/DirectWrite UI framework (host window, panels, layouts, widgets, menu bar, popup host, dialogs)
├── Casso/         Win32 application — Apple II platform emulator (D3D11, WASAPI, Disk II audio)
├── CassoCli/      Console application — assembler CLI (`as65`, `merlin`, `ca65`) and linker (`ld65`, `cl65`, `ar65`, `od65`) with `run`, `disasm` and `disk` subcommands
├── UnitTest/      Test DLL — Microsoft Native CppUnitTest
├── DebuggerUnitTest/ Test DLL — the debugger tests from `UnitTest/DebuggerTests/`
├── MachineTests/  Test DLL — the tests under `UnitTest/` that run an emulated machine
└── ScenarioTests/ Test DLL — system tests needing the DOS 3.3 System Master and a booted guest (`RunTests.ps1 -Scenario`)
```

## Why "Casso"?

While [emu](https://en.wikipedia.org/wiki/Emu) is the more obvious name and mascot for an emulator, I wanted Casso to stand out; to be just a little weird; to _think different_. I picked its larger, flightless, considerably more dangerous cousin: the [cassowary](https://en.wikipedia.org/wiki/Cassowary), Casso to his friends.

I thus present to you our regal namesake, revel in his splendor!

<p align="center">
  <img src="Assets/3a%20Mrs%20Cassowary%20closeup%208167.jpg" alt="Southern Cassowary" width="240" />
</p>

*Cassowary photo by [Mr. Smiley / BunyipCo](https://bunyipco.blogspot.com/2015/04/cassowary-update.html), licensed under [CC BY-NC-SA 3.0](https://creativecommons.org/licenses/by-nc-sa/3.0/).*

## Acknowledgments and Attributions

Casso's correctness is validated against two exceptional open-source test suites:

- **[Klaus Dormann's 6502 Functional Test Suite](https://github.com/Klaus2m5/6502_65C02_functional_tests)**: [@Klaus2m5](https://github.com/Klaus2m5)'s exhaustive functional test exercises every documented 6502 behavior: all instructions, addressing modes, flag interactions, BCD arithmetic, and edge cases. Casso passes the full suite.
- **[Tom Harte's SingleStepTests](https://github.com/SingleStepTests/ProcessorTests)**: [@TomHarte](https://github.com/TomHarte)'s per-opcode test vectors run every legal 6502 opcode from a recorded initial state and compare the registers, flags, touched memory and **cycle count** against what the instruction really did. Every conditional cycle is covered, since each vector records what its own operands actually cost: page crossings, taken branches, and the 65C02's decimal `ADC`/`SBC` penalty. Casso passes all 151 legal-opcode test sets and every byte of the Rockwell 65C02 opcode map. What this still does not cover is *which* cycle a bus access lands on; the fixtures keep the length of the upstream per-cycle trace, not its contents.

Thank you to both authors for making these invaluable resources freely available. They are the gold standard for 6502 emulator validation.

Casso also builds on several third-party components and assets:

- **CRT display shaders**: the optional CRT effect is a set of HLSL ports from the [libretro `glsl-shaders`](https://github.com/libretro/glsl-shaders) collection: **crt-pi** by Davide Berra (MIT), the **ntsc-adaptive** chroma stage by Themaister and hunterk (MIT), and the **bloom** passes by hunterk (public domain). Per-file attribution and license terms are in [`CassoEmuCore/Shaders/CRT/LICENSES.md`](CassoEmuCore/Shaders/CRT/LICENSES.md).
- **[stb_vorbis](https://github.com/nothings/stb)**: Sean Barrett's public-domain Ogg Vorbis decoder ([nothings.org/stb_vorbis](http://nothings.org/stb_vorbis/)), used to decode the Disk II and printer audio samples.
- **ImageWriter II printer sounds**: recorded from a real ImageWriter II by [Scott Lawrence](https://github.com/BleuLlama/ImageWriterIISimulator), licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
- **Disk II mechanical sounds**: recordings from the [OpenEmulator](https://github.com/openemulator/libemulation) project.

Casso's ca65 assembler and linker follow the file formats of another project:

- **[cc65](https://github.com/cc65/cc65)**: the reference for the object file, library, linker configuration and debug file formats, and for the options of `ca65`, `ld65`, `cl65`, `ar65` and `od65`. It is available under the zlib license. Casso does not include cc65's code, configurations or libraries.

Casso's design also owes a debt to other emulators:

- **[AppleEm](https://retrotech71.co.uk/applem.html)** by Mike Daley: its disk inspector inspired Casso Explorer's disk and block inspectors.
- **[Retrocore](https://github.com/JeremyKuhne/Retrocore)** by Jeremy Kuhne: its Apple Pascal notes helped with Casso's Pascal debugger.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for commit conventions, build instructions, code style guidelines, and other contributor guidelines.

## License

[MIT](LICENSE)
