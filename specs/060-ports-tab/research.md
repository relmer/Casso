# Research: Ports Tab and Printer Attachment on Its Connector

## R1. How is the one-printer limit enforced today?

**Finding**: In three places. `SettingsConnectors::SetPrinterConnection` empties every other connector. `MachineBuilder::WireParallelPrinter` skips a parallel card when an earlier connector has the printer. `MachineConnectors::ConnectParallelPrinter` and `AttachSerialPrinter` return `ERROR_BUSY`.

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

**Finding**: 047 already sets `serial1` to `imagewriter` in both stock files and corrects the tests. `UserConfigStore` saves the `ports` array as a whole when any port differs from the stock file, so a configuration with any saved port change loads as saved.

**Gap**: `MachineConfigUpgrade::Plan` replaces an unmodified copy of an old stock file silently only when the old file's hash is in `s_kPriorDefaultHashes`. 047's commit did not add one, so each //c user could get a backup file. This feature adds the hashes of the two files that master shipped, if they are missing.

## R6. Can a machine have two Super Serial Cards?

**Finding**: Yes. Nothing limits the card to one slot. The settings page, the switch command, and the attachment report all use the first card found, so a second card can't be edited.

**Decision**: Address the card by slot in the staged edits and in the switch command (FR-022). The infobar has room for one report, so it reports the first enabled card that has a problem. Today it checks only the first card.

## R7. What does 047 already have?

**Finding**: 060 is built on 047, which has `SerialAttachmentView` (the controls for one serial connector, used by the Super Serial Card and the Serial ports tab), `SerialPortsPage`, live changes for every device, and an infobar for a connection that fails.

**Decision**: Rework `SerialPortsPage` into `PortsPage`. Use `SerialAttachmentView` as it is, with the ImageWriter II added to its list. Today the list has the printer only when it was attached on the Printing tab.

**Effect on the first plan**: The new serial controls, the port number field, the conflict note, and the stock default are no longer needed here.

## R8. Row controls on the Ports tab

**Finding**: A Slots row's value is a dropdown that reads as plain text until the row is selected, and selecting happens when it gets the focus. The owner chose text rows with the dropdown on the right for the Ports tab.

**Decision**: A `SettingsTextRow` control that draws the summary text, takes the focus, and selects its row when it does. Up and Down move between rows. The shared component accepts any `IDxuiControl` as a row's value.

## R9. The Disk port label

**Finding**: The chain editor labels the Disk IIc "5.25-inch drive". The first version of the spec used "Disk IIc".

**Decision**: The row uses the editor's labels, through the same function, so the two always match.
