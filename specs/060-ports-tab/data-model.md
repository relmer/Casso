# Data Model: Ports Tab and Printer Attachment on Its Connector

No saved field is added. Two are removed.

## Connector devices

| Connector | Stored in | Values |
|---|---|---|
| //c Port 1, Port 2 | `ports[]` entry `serial1` or `serial2`, key `device` | empty, `tcp:<port>`, `com:<name>`, `imagewriter` |
| Super Serial Card | the slot's `ports[0]`, with `path` for a file | the values above, plus `serial-loopback`, `serial-file-out`, `serial-file-in` |
| Parallel card | the slot's `ports[0]` | `imagewriter`, empty |
| //c disk port | `ports[]` entry `disk` | the drive chain, as today |

A parallel card with no `ports` list has the printer. A card with `ports` set to one empty string has nothing attached.

## Removed keys

| Key | Location | Read by an earlier version as |
|---|---|---|
| `beforePrinter` | a Super Serial Card's first port | nothing to restore |
| `pathBeforePrinter` | same | nothing to restore |

`sw1BeforePrinter` stays in the card's `switches`.

## Printer connections

`PrinterConnection { kind, number }` identifies a connector: a parallel card's slot, a Super Serial Card's slot, or a serial port's number.

`GetPrinterConnections` returns a list in this order: slots from lowest to highest, then Port 1 and Port 2. A card that is turned off isn't in the list.

## Rules

1. Setting one connector's device doesn't change any other connector.
2. Setting a Super Serial Card to `imagewriter` sets printer mode. If the mode was different, it is saved in `sw1BeforePrinter`.
3. Setting that card to another device restores the saved mode when the card is in printer mode, and clears the saved mode.
4. Setting that card's mode to anything but printer mode while the printer is attached sets its device to empty and clears the saved mode.
5. Restore defaults on the Super Serial Card page follows rules 2 to 4.
6. A parallel card put in a slot has no `ports` list, so it has the printer.
7. Turning a card off or on doesn't change its device.

## Running machine

| State in `MachineHost` | Replaces |
|---|---|
| a printer endpoint for each serial port, or none | `m_printerPort`, `m_printerEndpoint` |
| an attached flag for each parallel card | `m_printerSlot` |
| Super Serial Cards by slot | the single `refs.superSerialCard` for switches and attachment |

`refs.printerRing` is set while at least one connector has the printer and cleared when the last one is disconnected. Bytes already in the ring are printed.
