# Validation: features that depend on the machine (FR-035)

The audit for T058, 2026-12-26. Each feature was read in the code for what it
does on an Apple /// and an Apple /// Plus. "Fixed" is a defect the audit found
and fixed. "On screen" is not checked: no window was opened for this audit.

| Feature | On the /// | Result |
|---|---|---|
| Edit > Copy text, the debugger's `SCREEN`, MCP `read_screen` | Read the Apple II's text pages, so an 80-column or page 2 screen was wrong | Fixed: `ClipboardManager::BuildApple3ScreenText` |
| Edit > Copy screenshot, `SCREENSHOT`, disk thumbnails | The picture comes from the frame, or from `MachineFrameRenderer`, which draws the /// | Works |
| Edit > Paste, `PASTE`, MCP `type_text` | Types through the /// keyboard | Works |
| Screen redraw | A display switch or a write through a bank register could be drawn up to 16 frames late | Fixed: `Apple3Video::GetFrameSignature` |
| Joystick keys | X and Z typed characters while they were the buttons | Fixed |
| Alt keys | Alt was also a joystick button. The Apple keys are on the keyboard port | Fixed |
| Game controllers | Two axes and two buttons in each port. Joyport modes are hidden | Works |
| Reverse execution, input behind live | A key, an axis, or a button pressed behind live had no prompt, and Shift, Ctrl, and Alt changed the machine in the past | Fixed for keys, axes, and buttons. Open item 1 |
| F12 and Ctrl+F12 | NMI reset, and reset with Control | Works |
| `--launch`, `--open`, the machine picker, MCP `launch` with a temporary machine | The /// wasn't in the machine list | Fixed: rows in `StockMachines`, and other images are declined, since the ROM boots only the built-in 5.25-inch drive |
| "Open in Casso" in Casso Explorer | The target had no /// drives | Fixed for drives 1 and 2. Open item 2 |
| Disk menu, drag and drop, `--disk1` to `--disk4` | Four drives | Works |
| `DISK INSERT`, `DISK EJECT`, MCP `insert_disk` and `eject_disk` | Drives 1 and 2 only | Fixed: drives 1 to 4 |
| Attach and detach drive commands | Offered for an Apple II's second drive | Fixed: hidden. External drives are set on the Machine page |
| WOZ compatibility | The machine flags include the /// and the /// Plus. The RAM check read 0K | Fixed: `MachineConfig::GetTotalRamK` |
| Disk check in Casso Explorer (Does it boot?) | An SOS disk isn't tested, with "Apple /// not available" | Open item 3 |
| Disk inspector, CassoLink, file commands | Work on images, not on the machine | Works |
| Cassette | The /// has no cassette port. Its rows are hidden | Works |
| Printer | The /// has no printer card. The commands are guarded by the card | Works |
| Drive audio | Each of the four drives has a sound channel | Works |
| Update check | Doesn't depend on the machine | Works |
| Debugger registers, memory, breakpoints, trace, panels | Bank addresses and the /// registers | Works |
| Debugger heat map | Listed an Apple II's soft switches beside each range | Fixed: the /// registers |
| Debugger heat map range presets | "Hi-res page 1" and the others are the same addresses on the ///. "Language Card" is ROM and system RAM there | Works |
| Keyboard map | The /// layout. Its F12 row applies | Works |

The approved string "Not available on the Apple ///" isn't used: a feature the
machine lacks is hidden, as it is on an Apple II without the hardware.

## Open items

1. Shift, Ctrl, Alt, and Caps Lock pressed alone behind live change nothing and
   open no prompt. A program that polls the keyboard port gets the modifiers in
   the history.
2. `Win32IntentChannel` has two drives, so Casso Explorer can't send an image to
   drive 3 or 4 of a running ///. Drag the image to the drive in Casso instead.
3. The disk check could boot an SOS disk on the ///. Its verdicts come from
   the Apple II's text screen, monitor prompts, and ROM messages, so the ///
   needs rules and a set of disks to tune them on.
4. `FR-023`, the CRT effects in each mode (T054), needs a look on screen.
