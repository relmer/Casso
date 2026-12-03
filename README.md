# Casso

[![CI](https://github.com/relmer/Casso/actions/workflows/ci.yml/badge.svg?branch=master&event=push)](https://github.com/relmer/Casso/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/github/license/relmer/Casso?cacheSeconds=300)](LICENSE)
<!--
[![Downloads](https://img.shields.io/github/downloads/relmer/Casso/total)](https://github.com/relmer/Casso/releases)
-->

Casso is your Apple II Swiss Army knife: emulator, 6502/65C02 assembler, and
disk manager, all in one Windows app, written in C++ with hardware-accelerated
DirectX rendering and a multithreaded core.

Today it emulates the Apple II family:

- Apple ][
- Apple ][+
- Apple //e
- Apple //e Enhanced
- Apple //c

On the horizon:

- Apple IIgs
- Atari 400/800
- Commodore VIC-20, 64

The [casso-rocks demo disk](Apple2/Demos) asks which monitor you have and draws
the cassowary for it: a color screen groups the same double hi-res framebuffer
into 16-color cells, a monochrome one shows all 560 dots, and an image authored
for either reads as noise on the other. Here it is in all three built-in themes:

<table align="center" width="100%">
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/theme-skeuomorphic.png" alt="The Skeuomorphic theme on an Apple //e: the casso-rocks demo on a modeled desk with Monitor II switched to color, the cassowary in 16-color double hi-res" width="100%" /><br /><sub>Skeuomorphic on the //e</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/theme-skeuomorphic-2c.png" alt="The Skeuomorphic theme on an Apple //c: a Monitor //c over two Disk IIc drives, the cassowary dithered to one bit in green phosphor" width="100%" /><br /><sub>Skeuomorphic on the //c</sub></td>
</tr>
<tr>
  <td valign="top" width="50%" align="center"><img src="Assets/theme-retro-terminal.png" alt="The Retro Terminal theme: the same demo in green phosphor with heavy scanlines and bloom, under green-tinted chrome" width="100%" /><br /><sub>Retro Terminal on green</sub></td>
  <td valign="top" width="50%" align="center"><img src="Assets/theme-dark-modern.png" alt="The Dark Modern theme: the same demo on an amber monitor under flat dark chrome, the cassowary dithered to one bit across all 560 dots" width="100%" /><br /><sub>Dark Modern on amber</sub></td>
</tr>
</table>

<p align="center"><sub>Switching machines swaps the whole modeled stack. Themes hot-swap from <b>Settings &#8594; Theme</b> with no restart and no machine reset, and full screen is the picture alone. See <a href="#themed-chrome">Themed chrome</a>.</sub></p>

`CassoCli` accelerates the retro development loop, with no need for third-party tools:

- **Assembler** — from-scratch, AS65-compatible, and assembles Merlin; ca65 next
- **Disk management** — create, initialize, catalog, read and write files,
  logical or physical sectors, and ProDOS blocks, across `.woz`, `.dsk`, `.do`,
  `.po`, `.nib` and `.nb2`
- **Headless execution** — assemble and run 6502 code with no GUI
- **Launches the emulator** — with a machine and disks already selected

## Contents

- [What's New](#whats-new)
- [Features](#features)
- [Install](#install)
- [Requirements](#requirements)
- [Quick Start](#quick-start)
- [Project Structure](#project-structure)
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
used, modeled in CAD and sitting on the desk beside the drives. All of it works:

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

<a id="v1-23"></a>
### [2026-09-06 · 1.23] It finds its voice

The Mockingboard's SSI 263A is synthesized from the chip's registers rather
than played back from recordings, and this release is where that synthesis
stopped approximating and started matching. Measured against a recording of
real silicon, mean error across six bands falls from 9.9 dB to 4.9 dB. What
changed:

- **Speech ran 75% too slow.** Every line now plays at the tempo the chip
  actually produces, so speech in any title that uses the board is faster and
  higher than it was.
- **The voice had no fundamental**, which left it thin and tilted bright
  across the whole vowel range. It now falls away from the fundamental the way
  the real chip does.
- **Voiced fricatives came out as sonorants**, so Z sounded like L. The two
  are properly distinct now.
- **Fricatives were harsh and the voice too bright throughout.** Both are
  matched to the real chip's balance.
- **Speech interrupts reached the wrong support chip**, where an
  interrupt-driven speech driver would never find them.
- **Powering the chip down clicked**, so every spoken line ended on a pop.

**A speech demo disk ships with it.** Boot
`Apple2/Demos/mockingboard-speech-demo-dhgr.dsk` for three film lines and
Daisy Bell, spoken and sung under a HAL 9000 panel whose eye pulses on each
syllable and holds through a sung note. Each character gets its own
articulation. There is a hi-res version of the same demo beside it, and
`mockingboard-speech-test.dsk` is the smaller smoke test.

<p align="center"><img src="Assets/demo-speech-hal.png" alt="The speech demo on the Apple //e desk scene: a HAL 9000 panel in double hi-res, its eye lit orange to a white center, with the caption DAISY DAISY and the legend MOCKINGBOARD SPEECH CHIP" width="700" /></p>

Singing is the part that cannot be faked. An emulator that plays recorded
phonemes can say the words, but only one that synthesizes from the registers
can put them on a melody, because pitch is the 12-bit inflection value and not
a property of a recording.

**Source to a running machine, without leaving the command line.** The
assembler can now emit an assembled binary directly into a disk image, make
that image bootable, and insert it into the emulator. Casso detects and
responds to external modifications of a mounted image automatically, so a
build reaches the running guest with no eject and re-insert. Where both sides
have changed the same disk it has a good deal of machinery to make sure
nothing is lost. For details, see
[One source, one image](docs/Assembler.md#one-source-one-image) and
[Building into a disk Casso already has open](docs/Assembler.md#building-into-a-disk-casso-already-has-open).

**Screenshots now save to a PNG as well as going to the clipboard**, in
`Pictures\Casso Screenshots`. You choose whether a shot is of the whole desk
scene, the screen with its CRT effects applied, or the raw picture at its
native resolution.

**The command bar offers quick access to the things you change most**: full
screen, theme, and monitor color. In full screen the menu bar, command bar and
drive widgets all hide and slide back into view when you reach for them. The
menu bar is new to that reveal, having previously stayed out of reach behind
the toolbar, and the whole behavior now works in every theme rather than only
on the desk scene.

**The flat themes get a richer drive widget.** Its activity LED shows where the
head is sitting on the disk rather than only that the drive is busy, and the
disk name is itself the control: click it to eject and pick another, which used
to mean a trip to the Disk menu.

**Startup dropped from about twenty seconds to under one,** and the executable
is about 80% smaller, by prebuilding the object meshes, optimizing tessellation
and precompiling the shaders.

### Earlier releases

Each links to its full write-up in [docs/WhatsNew.md](docs/WhatsNew.md).

| Date | Release | Highlights |
|---|---|---|
| 2026-09-25 | [1.28](docs/WhatsNew.md#v1-28) | Sirius Joyport |
| 2026-09-24 | [1.27](docs/WhatsNew.md#v1-27) | Separate controller profiles for each player |
| 2026-09-16 | [1.25](docs/WhatsNew.md#v1-25) | Game controllers and joysticks |
| 2026-09-10 | [1.24](docs/WhatsNew.md#v1-24) | The //e's own character ROM, Applesoft round-trip fixes, and a faster //c startup |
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

### Machines

Apple ][, ][+, //e, //e Enhanced, and //c, from data-driven machine configs in
`Machines/<Name>/<Name>.json`. The //e brings 80-column text, auxiliary RAM, and
an audit-correct Language Card state machine; the //e Enhanced and the //c run a
65C02. The //c models its slotless phantom-slot firmware map, the built-in IWM
drive plus a connectable external one, dual 6551 serial ports, and the //c mouse
driven by the machine's own mouse firmware. Its two latching case switches are
modeled on a control strip: **80/40** drives `$C060`, and the **keyboard** switch
flips the typed stream to Dvorak. The ][, ][+, //e and Enhanced //e support
Apple's Super Serial Card in slot 2. You can also send its output to a file,
feed it input from a file, or loop its output back to its input.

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
States are saved in `%LOCALAPPDATA%\Casso\SavedState\`.

### CPU

All 56 standard 6502 mnemonics plus the 65C02 set, and the stable undocumented
NMOS opcodes (SAX, LAX, DCP, ISC, SLO, RLA, SRE, RRA and the NOP family).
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

40- and 80-column text, Hi-Res and Double Hi-Res, rendered through D3D11. Color,
green, amber, and white monitors each decode for the monitor you picked rather
than tinting a color decode — on a monochrome monitor both graphics modes show
the full 560 half-dot stream.

Optional **CRT effects** — scanlines, phosphor bloom, color bleed, persistence
trails, contrast and gamma — each independently toggleable with its own sliders.
Per-monitor presets seed defaults, themes can override, and your tweaks persist
on top of either. The Settings popup gets out of the way as you scrub a control:
the panel fades and only the focused control stays opaque, so you can judge every
parameter change against live output.

<p align="center"><img src="Assets/feat-crt-effects.png" alt="Display tab CRT controls: monitor preset, brightness, contrast, gamma, scanlines, bloom, color bleed, persistence" width="540" /></p>

The **CRT monitor** that frames the display is one of the CAD models pictured
in [the 1.21 write-up](docs/WhatsNew.md#v1-21), lit and shadowed with the rest
of the desk scene. It can be turned off with **3D CRT monitor**
on **Settings → Theme**, which leaves the drives standing on the desk under a
flat picture. Alt+Enter goes full screen: every chrome band hides and the glass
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
third-party UI engine. **Three built-in themes** (Skeuomorphic, Dark Modern,
Retro Terminal) hot-swap from **Settings → Theme** with no restart and no
machine reset. Each ships under `Resources/Themes/<Name>/` with a `theme.json`
describing colors, CRT defaults, drive visuals, and other UI tokens; see
[docs/themes/AUTHORING.md](docs/themes/AUTHORING.md) for the authoring surface.
The two flat themes keep the chrome to a menu, a toolbar and a slim drive
bar, so the picture gets the window; all three are
[at the top of this page](#casso).

Retro Terminal turns the CRT effects up: scanlines at three quarters strength,
a wide bloom and color bleed, all still yours to adjust on the Display tab.
Here is what that does, on one letter of the demo's title:

<table align="center"><tr>
  <td valign="top" align="center"><img src="Assets/theme-crt-off.png" alt="A letter of the Retro Terminal title with the CRT effects switched off: flat green strokes with hard edges" width="400" /><br /><sub>effects off</sub></td>
  <td valign="top" align="center"><img src="Assets/theme-crt-on.png" alt="The same letter with the effects on: scanlines cutting through every stroke, and the bloom lighting the scanline gaps next to each lit pixel" width="400" /><br /><sub>effects on</sub></td>
</tr></table>

<p align="center"><sub>The same pixels, one capture apart, doubled with nearest-neighbor so every screen pixel is a whole block. Nothing else changes: same picture, same phosphor, same brightness. Watch the scanline gaps immediately beside a lit pixel -- that is the bloom, and it is why the strokes look like they are glowing rather than merely striped.</sub></p>

**The drives are Disk II models on the desk**, the same CAD objects as the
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

**A cassette recorder sits beside the drives** on the ][, ][+ and //e: a
Panasonic RQ-309DS, the deck Apple II owners actually loaded tapes from.
Insert a WAV, AIFF, MP3 or FLAC recording, type `LOAD` and press Play; with
fast loading on, the program loads in seconds. Type `SAVE` to record onto a
blank tape. The keys, the volume wheel and the counter all work, and the tape's
name is written on the cassette's label. Detach the recorder from the
Storage menu, or by right-clicking it, if you don't use tapes.

A consolidated **Settings** sheet holds machine selection and its slots,
emulation speed, disk write mode, floppy sound and mechanism, write protect, the
theme picker, the CRT controls and printer options, in one non-modal window with
full keyboard navigation. Preferences persist to
`%LOCALAPPDATA%\Casso\UserPrefs.json` — global UI state under `global`,
per-machine deltas under `machines`.

<p align="center"><img src="Assets/feat-settings.png" alt="Settings, Machine tab: machine and CPU speed dropdowns, the //e memory map, and the device tree with the slot 1 printer, slot 4 Mockingboard and slot 6 Disk ][ controller" width="540" /></p>

Press **F10** to drive the painted chrome from the keyboard: a Tab focus ring
walks the menu titles and the drive widgets, and never leaks keystrokes through
to the emulated keyboard.

### Disks

A Disk II controller that models quarter-track head positioning and the Logic
State Sequencer faithfully enough to boot original, copy-protected Broderbund WOZ
images straight off the wire — protection schemes and all.

| Karateka | Choplifter | Lode Runner |
| :---: | :---: | :---: |
| ![Karateka on the Apple //e desk scene, the hero squaring off with the first guard](Assets/game-karateka.png) | ![Choplifter's title screen on the desk scene, the drive lamp still lit from loading](Assets/game-choplifter.png) | ![Lode Runner's demo running on the desk scene](Assets/game-loderunner.png) |

`.woz` (including WOZ 2.1 flux tracks), `.dsk`, `.do`, `.po`, `.nib` and `.nb2`
images all mount — drag one onto a drive, pick it in the drive's picker, or name it on
the command line. Casso can **create blank disks in-app** — DOS 3.3, ProDOS, or
unformatted raw media, across WOZ (with bit or flux tracks), DSK, PO and NIB,
optionally bootable from the stock masters — and a created disk is usable
immediately, with no `INIT` step.

<p align="center"><img src="Assets/feat-create-disk-picker.png" alt="New disk image dialog opened from a drive's picker: file name, image type, format, size and volume fields, and a Bootable checkbox" width="540" /></p>

Mounted disks carry a **write-protect toggle**: WOZ images hold the flag inside
the file so it travels with the image, sector formats use the host file's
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
][+, //e and //e Enhanced. `PR#1` lists a BASIC program or `CATALOG`s a disk in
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
Enhanced. It is off by default; turn it on in the **Machine** tab in Settings.
Its MAC address, LAN access and port forwards are on the new **Network** tab.
The W5100's TCP and UDP sockets open as Windows sockets on the PC's network.
Software that uses the chip's raw Ethernet mode, such as IP65 and ADTPro's
Ethernet client, gets a built-in virtual network: a DHCP server, DNS relayed to
the PC's DNS server, the PC itself at 10.0.65.1, and port forwards to servers on
the Apple II.

### Input

Analog game I/O via the PREAD timer, and a **Map arrows to joystick** mode that
puts the arrow keys on paddle 0/1 with **X** / **Z** on buttons 0/1, so
*Karateka*, *Choplifter* and *Lode Runner* play from the host keyboard with no
physical stick. The //e keyboard generates hardware-faithful auto-repeat — initial
delay, then steady cadence — rather than leaning on host-OS key repeat, so
timing-sensitive arrow input behaves the way it did on real hardware.

Physical game controllers (Xbox controllers, gamepads, joysticks and flight
sticks) can drive the Apple's paddles and buttons too. Controllers are assigned
to Player 1 and Player 2 automatically, and each works as a joystick, one or two
paddles, or an Atari joystick on either jack of a Sirius Joyport on the ][, ][+
or //e, with profiles for each configured on the **Controllers** page in
Settings.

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
tables — so the next dialect is a profile, not a second assembler.

Beyond assembling, a `run` subcommand loads and executes a binary or source, and a
`disk` subcommand closes the build loop: `create`, `init`, `list`, `get`, `put`,
`delete`, `mkdir`, `rmdir`, `boot`, `sectorread`, `sectorwrite`, `blockread` and
`blockwrite`, on DOS 3.3 and ProDOS volumes across `.dsk`, `.do`, `.po`, `.woz`,
`.nib` and `.nb2` alike. Every ProDOS subdirectory is reachable by full path, and
`list --recurse` covers a directory and everything under it.

Full reference: **[docs/Assembler.md](docs/Assembler.md)**.

### Testing

**6600+ unit tests** covering CPU encoding and addressing, assembler features,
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

- `Casso-<version>.msixbundle` — open it to install. Adds Casso to Start and
  puts `casso` and `cassocli` on PATH.
- `Casso-<version>-x64.zip` or `Casso-<version>-ARM64.zip` — unpack and run
  `Casso.exe`.

Either way, Casso checks for new releases and updates itself in place.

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
# Launch the emulator (defaults to the Apple //e)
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

# Assemble and run in one step
CassoCli run input.a65 --as65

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
├── CassoCli/      Console application — assembler CLI (`as65`, `merlin`) with `run` and `disk` subcommands
├── UnitTest/      Test DLL — Microsoft Native CppUnitTest (6600+ tests)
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

Casso's design also owes a debt to other emulators:

- **[AppleEm](https://retrotech71.co.uk/applem.html)** by Mike Daley: its disk inspector inspired Casso Explorer's disk and block inspectors.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for commit conventions, build instructions, code style guidelines, and other contributor guidelines.

## License

[MIT](LICENSE)
