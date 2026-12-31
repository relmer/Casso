# Contract: opening an image in a saved or temporary machine (Story 44)

## Command line

```text
Casso.exe --open <image> [--machine <id>] [--title <text>]
Casso.exe --prompt-for-machine <image> [--title <text>]
Casso.exe --launch <image> [--disk2 <image>] [--machine <id>] [--title <text>]
```

- `<id>`: Apple2, Apple2Plus, Apple2e, Apple2eEnhanced, Apple2c,
  Apple2cPlus. Matched without case. Without it, the last selected machine
  is used, else the Apple //e.
- `--open` boots the saved machine with the image on a drive it has. When
  the machine can't take the image as it is, the machine picker opens.
- `--prompt-for-machine` opens the machine picker.
- `--launch` boots a temporary copy of the saved machine, with the cards and
  drives the image requires added. The saved machine's hard disks, SmartPort
  disks and 3.5-inch disks aren't attached. The copy saves nothing, and the
  title has "(temporary)".
- Casso accepts one of `--open`, `--prompt-for-machine` and `--launch`, and none of them
  with `--disk1`, `--disk2`, `--hd` or `--smartport`: the placement chooses
  the drive. The exception is `--launch` with `--disk2`, for a 5.25-inch image
  in drive 2 when the first image is one too. A machine without a drive 2 gets
  one, except the //c Plus, which takes only one 5.25-inch drive.
- A relaunch after a self-update drops all three and `--machine`.
- Exit status: 0 after the window closes, or when the picker is closed; the
  bad-command-line status for an unknown id or a missing image. A machine
  that can't take the image: Casso displays the reason and exits without
  building a machine.

Help lines (FR-317):

```text
--launch <image>   Boot this image in a temporary copy of the saved machine, with
                   the cards and drives the image requires added. You can give
                   an image for drive 2 as well.
--open <image>     Boot this image in the saved machine. When the machine can't
                   take the image as it is, choose a machine instead.
--prompt-for-machine <image>   Prompts for the machine to boot this image in.
--machine <name>   Which machine to boot, such as Apple2e.
```

## Machine picker

The picker lists the six saved machines and checks each against the image
(`LaunchPlacement::Check`).

- A machine that takes the image as it is opens as it is, or as a temporary
  copy when the checkbox is checked.
- A machine that can't take the image as it is has an amber warning icon and
  a line beside it, such as "Your Apple ][+ doesn't have a 3.5-inch drive".
  Open is disabled until the checkbox is checked.
- A machine no setup of which boots the image has the reason beside it, and
  Open is disabled.
- The warnings and reasons are in a second column that starts past the widest
  machine name, and wrap within it.
- The checkbox, always at the bottom: "Use a temporary copy of your
  <machine>", followed by "with <additions> added" and "and <removals>
  removed" when there are any.
- Opening a saved machine makes it the last selected machine.

## Casso Explorer

- "Open in Casso (<machine>)", <machine> being the last selected machine,
  starts `--open "<image>"`.
- "Open in Casso..." starts `--prompt-for-machine "<image>"`.

## Registry, unpackaged builds

```text
HKCU\Software\Classes\Casso.DiskImage.<ext>\shell\open\command
    = "<Casso.exe>" --open "%1"
HKCU\Software\Classes\Casso.DiskImage.<ext>\shell\ChooseMachine
    MUIVerb = Open in Casso...
    Icon    = "<Casso.exe>",0
    command = "<Casso.exe>" --prompt-for-machine "%1"
```

`<ext>`: .dsk .do .po .woz .nib .nb2 .d13 .2mg .2img .hdv .dc .dc42 .image.
Registering removes the Open in Casso on submenu an earlier build wrote:
`Casso.DiskImage.<ext>\shell\OpenOn` and `Casso.OpenOn`.

## Notices, for the owner's approval (FR-317)

- A machine that can't take the image as it is: "Your Apple //c doesn't have
  a 3.5-inch drive", "... a 5.25-inch drive", "... a hard disk controller",
  "... a hard disk", or "Your Apple ][ has less than 64K of memory".
- A machine that can't boot the image: "The Apple //c can't open <name>:
  <reason>."
- An unknown model: "Unknown machine 'Foo'. Expected Apple2,
  Apple2Plus, Apple2e, Apple2eEnhanced, Apple2c or Apple2cPlus."
- A drive switch with one of them: "--open chooses the drive, so it can't be
  combined with --disk1, --disk2, --hd or --smartport." For `--launch`:
  "--launch chooses the drive, so it can't be combined with --disk1, --hd or
  --smartport."
- An image given with `--disk2` that drive 2 can't take: "<name> can't go in
  drive 2.", then "It isn't a 5.25-inch disk image.", "The first image isn't a
  5.25-inch disk image." or "The Apple //c Plus takes only one 5.25-inch
  drive."
- Two of them: "Error: conflicting options / Use one of --launch, --open,
  and --prompt-for-machine."

## Package

Each `uap3:FileTypeAssociation` uses `--open "%1"` for its default and Open
verbs. A `windows.fileExplorerContextMenus` extension attaches
`ChooseMachineCommand` (CLSID `146E9396-94F5-4962-A61F-DC6AE6CC30A4`, in
CassoShellExtension.dll) to each type: "Open in Casso...", starting
`--prompt-for-machine "<image>"`. The block types are added as separate associations.
