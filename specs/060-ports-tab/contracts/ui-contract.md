# UI Contract: Ports, Slots, and Printing Tabs

## Ports tab (//c and //c Plus)

It replaces the Serial ports and Disk port tabs.

```text
+--------------------------------------+------------------------------------+
| Port 1 (Printer):  ImageWriter II       Device: [ImageWriter II        v] |
+--------------------------------------+                                    |
  Port 2 (Modem):    None              |  <note on the device>              |
  Disk port:         UniDisk 3.5       |                                    |
                                       +------------------------------------+
```

| Row | Text | Detail pane |
|---|---|---|
| Port 1 (Printer) | the device's label | `SerialAttachmentView`: device dropdown, note, and the device's options |
| Port 2 (Modem) | same | same |
| Disk port | drive labels in chain order, separated by commas, or "Empty" | chain editor |

Device list, in order: None, ImageWriter II, then the rest of 047's list (loopback plug, files, COM port, the CassoLink TCP port, TCP connection, modem), then a current device that isn't in the list.

A long Disk port summary ends in an ellipsis, so the list's width does not depend on the chain.

## Slots tab

| Card | Change |
|---|---|
| Super Serial Card | ImageWriter II is in the attachment list. With it chosen, the note reads "The ImageWriter II requires printer mode." |
| Parallel printer card | "Attached:" dropdown with ImageWriter II and Nothing, in place of "The ... has no options." |

## Printing tab

One line for each connector, at the top, as a link:

| Connector | Text |
|---|---|
| Serial port | ImageWriter II on Port 1 |
| Super Serial Card | ImageWriter II on the Super Serial Card in slot 2 |
| Parallel card | ImageWriter II on the parallel card in slot 1 |
| none, //c | No printer is attached. Attach one on the Ports tab. |
| none, slots | No printer is attached. Attach one on the Slots tab. |

With no printer attached, the link opens the Ports tab with Port 1 selected, or the Slots tab with a slot selected by this order: the first enabled parallel or Super Serial Card, or slot 1.

## Notes

| Situation | Text |
|---|---|
| Mode changed away from printer mode | The ImageWriter II was disconnected because it requires printer mode. |

All wording is subject to the owner's review on screen.

## Keyboard

| Key | Focus on | Result |
|---|---|---|
| Tab | a row | the first control in that row's detail pane |
| Tab | the last control in the pane | the next row, which is selected |
| Shift+Tab | any | the reverse |
| Up, Down | a Ports row | the previous or next row is selected and gets the focus |
| Enter, Space | a Printing tab line | the connector's tab opens with its row focused |
