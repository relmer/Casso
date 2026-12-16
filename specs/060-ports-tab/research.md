# Research: Ports Tab and Printer Attachment on Its Connector

## R1. How is the one-printer limit enforced today?

**Finding**: In three places. `SettingsConnectors::SetPrinterConnection` empties every other connector. `MachineBuilder::WireParallelPrinter` skips a parallel card when an earlier connector has the printer. `MachineHost::ConnectParallelPrinter` and `AttachSerialPrinter` return `ERROR_BUSY`.

**Decision**: Remove all three limits. Every connector writes to the host's one `PrinterByteRing`.

**Rationale**: The ring has one producer thread and one consumer. Every connector's bytes come from the CPU thread, so the ring has one producer with any number of connectors. `AciaPrinterEndpoint` drops its ready line when 1,024 bytes are free, enough room for a byte from each connector before its line drops.

**Alternatives considered**: A separate ring, drain, and preview for each connector. The owner chose one shared printout, and separate printouts are out of scope.

## R2. Does attaching a second printer disturb a page being printed?

**Finding**: `SettingsApplyAdapter` calls `StartDrain` each time a printer is attached. A restarted drain resets the printer's line feed and font.

**Decision**: No change. `MachineBuilder::StartPrinterDrain` starts the drain only when it isn't running, so a page in progress is not disturbed.

## R3. When does a connector change take effect?

**Finding**: Serial port, Super Serial Card, and printer changes apply to the running machine (`ApplyConnectors`). Putting a card in a slot and changing the disk chain rebuild the machine.

**Decision**: No change to that. The first version of the spec stated that serial changes rebuild the machine, and FR-009 is corrected.

## R4. What happens to the device a Super Serial Card had before the printer?

**Finding**: It is saved in `portBeforePrinter` and `portPathBeforePrinter` (JSON keys `beforePrinter` and `pathBeforePrinter`) and restored when the printer moves away from the Printing tab.

**Decision**: Delete both fields and their keys. The printer is disconnected from a card only when the user changes that card's device or mode, so there is nothing to restore. An earlier version reads a missing key as empty.

**Mode**: `switchesSw1BeforePrinter` stays. A modem or terminal requires communications mode, so the earlier mode is restored when a COM port replaces the printer.

## R5. What does the new //c default affect?

**Finding**: The stock files list `serial1` with an empty device. `UserConfigStore` saves the `ports` array as a whole when any port differs from the stock file.

**Decision**: Set `serial1` to `imagewriter` in both stock files. A configuration with any saved port change loads as saved. One with none gets the printer, which the owner confirmed on 2026-12-16.

**Tests affected**: Those that read the stock //c files and use a loopback on port 1, such as `Apple2cBootTests::SerialPortsLoopBackViaBuiltInAcia`. They set the port's device explicitly.

**Existing data folders**: `MachineConfigUpgrade::Plan` replaces an unmodified copy of the old stock file silently only when the old file's hash is in the prior-hash list. Both old files' hashes are added to it, or each //c user would get a backup file.

## R6. Can a machine have two Super Serial Cards?

**Finding**: Yes. Nothing limits the card to one slot. The settings page, the switch command, and the attachment report all use the first card found, so a second card can't be edited.

**Decision**: Address the card by slot in the staged edits and in the switch command (FR-022). The infobar has room for one report, so it reports the first enabled card that has a problem. Today it checks only the first card.

## R7. How does this fit spec 047?

**Finding**: 047 is built on 035 and has a `SerialAttachmentView` used by both the Super Serial Card and a "Serial ports" tab. It makes the same stock //c default change.

**Decision**: Use the same class name and path, and a subset of its public methods: `AdoptInto`, `SetPopupHost`, `SetTextRenderer`, `SetOnChange`, `SetChoice`, `GetChoice`, `Layout`, `GetNote`, `GetLargestHeightPx`, `GetAttachDropdown`, and `GetPortInput`.

**Alternatives considered**: Copying 047's file here. It depends on devices that exist only on that branch.

## R8. Row controls on the Ports tab

**Finding**: A Slots row's value is a dropdown that reads as plain text until the row is selected, and selecting happens when it gets the focus. The owner chose text rows with the dropdown on the right for the Ports tab.

**Decision**: A `SettingsTextRow` control that draws the summary text, takes the focus, and selects its row when it does. Up and Down move between rows. The shared component accepts any `IDxuiControl` as a row's value.

## R9. The Disk port label

**Finding**: The chain editor labels the Disk IIc "5.25-inch drive". The first version of the spec used "Disk IIc".

**Decision**: The row uses the editor's labels, through the same function, so the two always match.

## R10. Two connectors on one TCP port number

**Finding**: Each connector opens a listener on its number. The second fails to open, and on a //c nothing reports the failure.

**Decision**: Compare the staged numbers and display a note beside the number (FR-023). OK isn't blocked.
