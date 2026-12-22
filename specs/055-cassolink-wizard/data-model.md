# Data Model: Getting started with CassoLink

## LinkWizardChecklist

`CassoEmuCore/CassoExplorer/Model/LinkWizardChecklist.h`. Saved as
`CassoExplorerPrefs::linkWizard`, JSON key `"linkWizard"`.

| Field | Type | Default | Notes |
|---|---|---|---|
| `model` | `enum class AppleModel { AppleII, AppleIIe, AppleIIc, AppleIIcPlus, AppleIIgs, Apple3 }` | `AppleIIe` | JSON: `"model"`, `"apple2"`, `"apple2e"`, `"apple2c"`, `"apple2cPlus"`, `"apple2gs"`, `"apple3"` |
| `hasSuperSerialCard` | `bool` | false | hidden for //c, //c Plus, IIgs, Apple /// |
| `sscSlot` | `int` | 2 | 1 to 7 |
| `hasBuiltInSerial` | `bool` | false | checked and locked for //c, //c Plus, IIgs, Apple /// |
| `iicPort` | `int` | 2 | 1 or 2; the //c and //c Plus serial port the cable is in (1 printer, 2 modem); JSON: `"iicPort"` |
| `hasNullModemCable` | `bool` | false | |
| `hasWifiModem` | `bool` | false | |
| `hasAudioCable` | `bool` | false | hidden for the //c, //c Plus, and IIgs, which have no cassette port |
| `hasUthernet2` | `bool` | false | |
| `uthernet2Slot` | `int` | 3 | 1 to 7 |
| `hasUthernet` | `bool` | false | Uthernet or LANceGS |
| `uthernetSlot` | `int` | 3 | 1 to 7 |
| `hasAdtProDisk` | `bool` | false | |
| `hasBlank525` | `bool` | false | shown for every model, since a //c Plus or IIgs can have an external 5.25" drive |
| `hasBlank35` | `bool` | false | hidden for the Apple II, II Plus, and Apple /// |
| `hasFloppyEmulator` | `bool` | false | floppy emulator, such as Floppy Emu |
| `hasStorageCard` | `bool` | false | storage card, such as CFFA3000, BOOTI, or A2Pico; hidden for the //c, //c Plus, and Apple /// |
| `hasDiskWriter` | `bool` | false | PC drive that writes Apple disks |
| `hasSosDisk` | `bool` | false | Apple /// only |
| `sosDiskPath` | `std::wstring` | empty | the user's SOS disk image, Apple /// only |

Validation: a slot outside 1 to 7 reads as the default. An unknown model reads
as the default. A field the model hides is ignored by the routes but saved, so
switching models back restores it.

`ToJson ()` and `HRESULT FromJson (const JsonValue &)`, as `DiskInspectorPrefs`
does; `operator==` defaulted.

## LinkWizardRoute

`CassoEmuCore/CassoExplorer/Model/LinkWizardRoutes.h`.

```text
enum class LinkWizardRoute { SaveToDevice, SaveForDiskWriter, AdtPro, Bootstrap };
enum class LinkWizardMedium { None, SerialCable, WifiModem, AudioCable, Uthernet2, Uthernet };
enum class LinkWizardMissing { Connection, AdtProDisk, ImageDevice, SosDisk, DiskForModel };
```

`LinkWizardRoutes` (static):

| Function | Returns |
|---|---|
| `ApplyModel (LinkWizardChecklist &)` | checks the model's built-in hardware |
| `IsLocked (AppleModel, Item)` / `IsHidden (AppleModel, Item)` | FR-010 |
| `GetMedium (const LinkWizardChecklist &)` | the connection the link uses after boot: serial cable, then Wi-Fi modem, then Uthernet II, then Uthernet, then audio cable; `None` when nothing is checked |
| `GetRoutes (const LinkWizardChecklist &)` | every allowed route in FR-012 order |
| `GetMissing (const LinkWizardChecklist &)` | what would allow a route, for FR-014 |
| `GetDiskSize (const LinkWizardChecklist &, LinkWizardRoute)` | `LinkDiskChoices::Size` per FR-015 |
| `GetDiskKind (const LinkWizardChecklist &)` | `AppleIIBoot` or `Apple3Boot` |
| `GetSteps (LinkWizardRoute)` | the step list labels for that route |
| `GetPageSequence (const LinkWizardChecklist &, LinkWizardRoute)` | the pages after the route page, in order |
| `MakeSettings (const LinkWizardChecklist &, const ConnectionFields &)` | the `CassoLinkSettings` for the medium |
| `MakeAdtProSettings (...)` | an ADTPro server on Ethernet (`AdtProUdp`, UDP port 6502) for an Ethernet ADTPro step |
| `MakeBootstrapChoices (const LinkWizardChecklist &)` | `LinkBootstrapChoices` per research R10 |

Route rules (FR-012), each also requiring a medium (`GetMedium != None`),
since every route ends by booting CassoLink and connecting, and for the
Apple /// `hasSosDisk`:

1. `SaveToDevice`: `hasFloppyEmulator` or `hasStorageCard`.
2. `SaveForDiskWriter`: `hasDiskWriter`, and a blank disk the model reads.
3. `AdtPro`: `hasAdtProDisk` and a serial cable, audio cable, Uthernet II, or
   Uthernet (not a Wi-Fi modem alone), and a blank disk the model reads.
4. `Bootstrap`: a serial cable, Wi-Fi modem, or audio cable on a model other
   than the Apple ///, and a blank disk the model reads.

Disk size (FR-015): for routes 2 to 4, 800K when `hasBlank35` and the model
reads 3.5" disks and `hasBlank525` is not checked, else 140K. For route 1,
800K for the //c Plus and IIgs, which boot 3.5" disks, else 140K. A storage
card without a floppy emulator is always 800K, a block-device image. The
Apple /// is always 140K.

## ConnectionFields

The connection page's values, by medium: `comPortIndex`, `speedIndex` (from
`CassoExplorerLinkChoices`), `address` (Uthernet II, Uthernet), `outputId`
and `inputId` (audio). Not saved separately; they become the connection's
settings.

## Wizard state

Members of `CassoLinkWizard`, not saved: the chosen route, the image path saved,
whether Send finished, whether the disk write finished, whether the Apple
answered. The page history stack is `DxuiWizard`'s.

## State transitions on a route page

```text
Idle -> Waiting (Send / Write / Offer started) -> Percent (progress > 0)
     -> Done (Next enabled)
     -> Failed (what to check, Try again -> Waiting)
```
