# Apple /// and Apple /// Plus

Casso emulates the Apple /// and the Apple /// Plus. Both boot SOS disks, run
Business BASIC, and run Apple II software in Apple II emulation. Pick either
one from the machine list, or start it from the command line:

```text
Casso.exe --machine Apple3
Casso.exe --machine Apple3Plus --disk1 basic.dsk
```

The debugger's commands and panels for these machines are in
[Debugger-Reference.md](Debugger-Reference.md#the-apple-).

## Contents

- [Machine settings](#machine-settings)
- [Drives](#drives)
- [Keyboard](#keyboard)
- [Joysticks](#joysticks)
- [Speed](#speed)
- [Apple II emulation](#apple-ii-emulation)
- [Machine file keys](#machine-file-keys)

## Machine settings

| Setting | Tab | Options |
|---|---|---|
| Memory | Machine | 128K or 256K. The Apple /// Plus has 256K. |
| Text interlace | Machine | Apple /// Plus only. It doubles the scan lines, for a 560 x 384 picture. The switch on the left side of the desk's 3D model changes the same setting. |
| Joystick port A, Joystick port B | Machine | None, Player 1 or Player 2 |
| ProFile placement | Machine | Where the ProFile is on the desk: on the computer, to the side, or hidden |
| Apple II emulation | Machine | Off, Applesoft BASIC or Integer BASIC. See [Apple II emulation](#apple-ii-emulation). |
| Slots 1 to 4 | Slots | Empty, or a ProFile interface card with a 5 MB or 10 MB ProFile |
| Serial port | Ports | The attachments in [Serial.md](Serial.md) |
| Disk port | Ports | 0 to 3 external Disk /// drives |

## Drives

Drive 1 is built in. Drives 2 to 4 are external Disk /// drives on the disk
port, and `--disk3` and `--disk4` insert a disk in the last two. Every drive
reads and writes 16-sector 5.25-inch images, in the formats a Disk II does.

The machine starts up from drive 1 only. To use a ProFile, start from a floppy
whose SOS.DRIVER file has the `.PROFILE` driver. A 10 MB ProFile requires the
newer driver on the **Apple /// SOS drivers** disk, which is in the startup
disk list.

## Keyboard

| Apple /// key | PC key |
|---|---|
| Open Apple | Left Alt |
| Closed Apple | Right Alt |
| Alpha Lock | Caps Lock |
| Keypad digits, period, minus, and Enter | The same keys on the numeric keypad |
| Keypad comma | Keypad + |
| Control-Reset | Ctrl+F12 |
| Reset | F12 |

Both Apple keys are to the left of the space bar on an Apple ///. For that
arrangement, set **Settings > Keyboard > Apple keys** to **Apple ///
positions**: Open Apple is then the left Windows key, and Closed Apple is
Left Alt.

Alt+Escape goes to the Apple /// when that Alt key is an Apple key, since some
SOS programs use Open Apple-Escape. Windows doesn't switch windows on it while
Casso is in front.

Control-Reset restarts the machine from drive 1. Reset alone sends the
processor an interrupt that a program can use or turn off. Ctrl+Alt+R reboots
the machine.

Most programs use the keypad's Enter as Return. The System Utilities select a
file with it.

## Joysticks

Each joystick port has a player's controller. The Apple /// has no game port,
so the Joyport isn't offered. In joystick mode on the keyboard, X and Z are the
two buttons, and the Alt keys are the Apple keys only.

## Speed

The processor runs at 2 MHz and slows to 1 MHz while a program requests it. The
status bar then shows `2 MHz (1 MHz software requested)`, or
`2 MHz (1 MHz SW REQ)` in a narrow window. A speed setting above normal applies
to both numbers.

## Apple II emulation

An Apple /// can run as a 48K Apple ][ plus. Programs that require more memory,
a language card, or an Apple //e don't run in it.

On a real Apple ///, you start up from Apple's Apple II Emulation disk, then
replace it with an Apple II disk. Casso can start in emulation without that
step.

**To turn it on**, click **Emulation: Off** on the status bar and pick
**Applesoft BASIC** or **Integer BASIC**, the BASIC in ROM. The same setting is
**Apple II emulation** on the Machine tab of Machine configuration. A change
restarts the machine, which then boots the Apple II disk in drive 1. In a
narrow window, the status bar's cell is in its **...** menu.

The Apple II ROM is on the Apple II Emulation disk, so Casso offers to download
that disk the first time you pick a BASIC. If the disk is missing when the
machine starts, the machine starts as an Apple ///.

The status bar shows the mode the machine is in now:

| Text | Mode |
|---|---|
| `Emulation: Off` | Apple /// |
| `Emulation: Applesoft BASIC`, `Emulation: Integer BASIC` | Emulation, started by the setting |
| `Emulation: Apple II` | Emulation, started by a boot of the emulation disk with the setting off |

**To start from the emulation disk** as on a real Apple ///, set the setting to
Off, insert the disk in drive 1, and start the machine. Pick the options on its
screen and press Return. When the screen shows `INSERT APPLE II DISK`, put the
Apple II disk in drive 1.

**To turn it off**, pick **Off**. Control-Reset also ends emulation, as on the
real machine: the machine restarts as an Apple ///. With the setting on,
Ctrl+Alt+R starts emulation again.

Emulation uses the serial and communications card options saved on the
emulation disk.

## Machine file keys

The settings above are in the machine's JSON file under these keys:

| Key | Value |
|---|---|
| `memory` | `"128K"` or `"256K"` |
| `externalDrives` | 0 to 3 |
| `apple2Emulation` | `"applesoft"` or `"integer"`. Without the key, emulation is off. |
| `slots` | For a ProFile, `{ "slot": 4, "device": "apple3-profile-card", "ports": [ "profile-5mb" ] }`, or `"profile-10mb"` |
| `ports` | `serial`, `joystickA` and `joystickB`. A joystick port's device is `player1`, `player2` or `none`. With an empty device, port A is player 1's and port B is player 2's. |
