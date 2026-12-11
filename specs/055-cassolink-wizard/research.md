# Research: Getting started with CassoLink

## R1. Where the page hosting splits from the property sheet

**Decision**: Add `DxuiPagedWindow : DxuiWindow` in `Dxui/Window/`, and derive
`DxuiPropertySheet` and `DxuiWizard` from it. `DxuiPagedWindow` has:

- the pages: `CreatePage<T>`, `RegisterPage`, `m_pages`, `m_active`,
  `SetActivePage`, `IndexOfPage`, `GetPageCount`, `GetPage`;
- the page area and scrolling: `LayoutPages`, `PlacePages`,
  `UpdateScrollRange`, `ConfigureScrollbar`, `OnPageContentHeightChanged`,
  `OnPageRevealRequested`, `SetDesignHeightDip`, `SetDesignWidthDip`,
  `IsPageScrollable`, `GetPageScrollPos`, `GetPageViewportPx`,
  `SetPageScrollPos`, `ClampScrollPos`, `GetScrollPosToReveal`, the scrollbar,
  and the clipped `Paint`, `OnMouse`, `GetCursorForPoint`, and
  `ShowScrollbarMenu`;
- sizing to the largest page: `GetMaxClientSizePx`, `TryGetMaxClientSizePx`,
  `TryGetMinClientSizePx`, and `TryGetMaxTrackSizePx`, through a virtual that
  returns the room the subclass's chrome takes around the page area (the tab
  strip above it for the sheet, the step list beside it for the wizard);
- the button row: `LayoutButtonRow` and a helper that lays out a list of
  buttons right-aligned along the bottom;
- Tab between a page and the buttons: `OnDialogKeyHandled`, `FindOwningPage`,
  `IsPage`, and the focus-order refresh in `SetActivePage`, with a virtual for
  the control focus falls back to (the tab strip in the sheet, Next in the
  wizard).

These stay in `DxuiPropertySheet`: the tab strip, page presence (`SetPageVisible`,
`IsPageVisible`, `FindTabOfPage`, and the tab and page index mapping), tab
measuring (`LayoutTabRects`, `MeasureTabLabelDip`, `kTabMinWidthDip`,
`kTabPadXDip`), Ctrl+Tab (`OnDialogTabSwitch`), the OK, Cancel, and Apply
buttons and their customization, dirty tracking and Apply enabling, and the
commit hooks `OnApply`, `OnOk`, and `OnCancel`. `ComputeMaxClientSizePx` stays
callable as `DxuiPropertySheet::ComputeMaxClientSizePx` with its current
parameters.

**Rationale**: Every subclass and test calls these members through
`DxuiPropertySheet`, so members that move to a public or protected base can
still be called that way. The split moves code without changing it, and
the virtuals cover the two places where the sheet and the wizard differ: the
chrome around the page area, and where focus lands after a page change.

**Alternatives considered**: A `DxuiWizard` deriving from `DxuiPropertySheet`
with the tab strip hidden. Rejected because the wizard would then have OK, Apply,
Ctrl+Tab, and presence rules to disable, and the owner asked for the
split. Composition (a `DxuiPageHost` member in both windows) was
rejected because the hosting overrides `DxuiWindow` virtuals (`Paint`,
`OnMouse`, the size limits), which a member cannot override.

## R2. Wizard pages and navigation

**Decision**: `DxuiWizardPage : DxuiPropertyPage` adds:

- `SetNextEnabled (bool)` and `IsNextEnabled ()`, which notify the wizard;
- `OnEnter ()`, called each time the page becomes the current page, after
  `OnActivated`;
- `bool OnNext ()`, called on Next or Finish; false stays on the page;
- `OnBack ()`, called on Back before the previous page opens;
- `int GetNextPage () const`, the page index Next goes to; the default, -1,
  means the page after it in registration order;
- `int GetStep () const` and `SetStep (int)`, the step list row the page
  marks.

`DxuiWizard` has a stack of visited page indexes. Next pushes and goes to
`GetNextPage`; Back pops. A page is the last page when `GetNextPage` returns
`kFinishPage` or no page follows it; there Next reads Finish and Cancel is
hidden (FR-004). Finish calls `OnNext` and closes with IDOK. Cancel calls the
wizard's `OnCancel` hook and closes with IDCANCEL. The buttons are Back, Next,
and Cancel, right-aligned in that order with Back and Next together.

**Rationale**: These are the Win32 property sheet wizard's notifications
(PSN_SETACTIVE, PSN_WIZNEXT, PSN_WIZBACK, PSN_WIZFINISH) mapped onto the
existing page hooks. Page indexes are the existing page identity, so no new
identifier is added.

## R3. The step list

**Decision**: `DxuiWizard` draws a column on the left, at a fixed width, with
one row per step label (`SetSteps (std::vector<std::wstring>)`). The row for
the current page's step is bold with an accent bar; earlier steps are in the
normal text color and later ones dimmed. The labels can be replaced while the
wizard is open, so the CassoLink wizard can relabel them for the chosen route
(FR-027).

**Rationale**: A painted column doesn't take input or focus, and is laid out
by the wizard's chrome virtual from R1.

## R4. Progress bar

**Decision**: Add `DxuiProgressBar` in `Dxui/Widgets/`: a control with a
value from 0 to 1, an indeterminate state for "waiting for the Apple," and a
failed state drawn in the theme's error color. The status line on a route
page is a `DxuiLabel` beside a `DxuiProgressBar`.

**Rationale**: Dxui has no progress bar; `DxuiShimmer` animates a loading
placeholder and the job window draws a drive, neither of which is a bar.

## R5. Links on the pages

**Decision**: Use `DxuiButton` with `Variant::Link` for Choose a different
way, the help links, and Take the CassoLink tour.

**Rationale**: It is the existing hyperlink control.

## R6. The connection the wizard uses before Finish

**Decision**: `CassoLinkConnections` gets a wizard connection:
`SetWizardLink (const CassoLinkSettings *)` adds one connection to the running
set without adding it to `CassoExplorerPrefs::links`, and null removes it. It
is started, bootstrapped, and written to like any other connection, and the
CassoLink tree doesn't list it. On Finish the wizard adds the settings to
`prefs.links` (or finds the saved one with the same `CassoLinkSettings::name`,
which `CassoLinkSettings::MakeName` makes from the settings), then clears the
wizard link. Cancel only clears it (FR-021, FR-024, SC-005).

**Rationale**: The Send, Write, and boot pages require a live connection, but a
connection is saved only on the last page. `MakeName` is the identity a saved
connection already has, so equal settings find the saved one.

**Alternatives considered**: Saving the connection when Send is chosen and
removing it on Cancel. Rejected because a crash or a closed Casso Explorer
would result in a saved connection the user didn't finish.

## R7. The ADTPro route

**Decision**: An ADTPro server session (`LinkTransport::AdtProServer`,
run by `CassoLinkConnector::ServeAdtPro`) serves only ADTPro's client, and a
Cassette session serves both (`CassoLinkSession::GetServedClients`). Every
other session sets `CassoLinkHost::Clients::Casso`, and `CassoLinkAdtProServer::ServePacket`
skips ADTPro's requests for those clients. A Serial session also switches the
line between the link speed and 9600 and sends a prompt every second, which
disturbs ADTPro's client. So the ADTPro route uses:

- over a serial cable, an ADTPro server connection on the COM port, at 19200
  or 115200. Next replaces it with the wizard's Serial connection; the ADTPro
  server's session is stopped, and its COM port closed, before the Serial
  one opens the port;
- over an audio cable, the wizard's Cassette connection. Its stream decodes
  both ADTPro's audio and Casso's, and the session sends no prompts and sets
  no speed, so it serves both clients;
- over Ethernet, an ADTPro server on Ethernet (`LinkTransport::AdtProUdp`)
  for the ADTPro step. ADTPro's Ethernet client uses UDP for an Uthernet II
  as well as an Uthernet or LANceGS, and sends its requests to the server's
  UDP port 6502. The session binds UDP port 6502 on every PC address, without
  address reuse and only once the firewall admits it, and replies to the
  last sender. For an Uthernet II the wizard switches the wizard link to an
  Uthernet connection for the boot page. Confirmed in ADTPro's source
  (`src/client/prodos/ethernet/ethproto.asm`, `src/org/adtpro/transport/UDPTransport.java`)
  and measured with ADTPro 2.1.0's client on the emulated Uthernet II
  (`UnitTest/Fixtures/CassoLink/adtpro-udp-receive.txt`):
  - each request or acknowledgement from the client is one datagram, in the
    serial form with nothing before it;
  - each reply from the server is one datagram: a packet number, then the
    reply in the serial form. The first reply's number is 2 and each next
    one is one more. The client drops a datagram whose number repeats the
    last one;
  - a whole run of image blocks is one datagram, at most 1,472 bytes;
  - the final acknowledgement, for the block after the last, has no reply
    and ends the Get.

`CassoLinkConnections::OfferDisk (name, fileName, bytes)` makes an image
visible to ADTPro on that connection: `ICassoLinkFolder` gains a decorator,
`CassoLinkOfferFolder`, that lists the offered file first and reads it from
memory, and `CassoLinkAdtProServer::ServeDirectory` lists a name the folder
reports through `ICassoLinkFolder::GetPinnedName` first, ahead of the sorted names.
`CassoLinkAdtProServer::ServeGet` reports each block sent through a new
`ICassoLinkSessionSink::OnAdtProSend (fileName, blocksSent, totalBlocks)`;
`CassoLinkConnections` stores the latest as a snapshot the wizard reads in
its tick (`GetOfferProgress`). `WithdrawDisk (name)` removes the offer. The
offered name is `CASSOLINK.PO` for an 800K disk and `CASSOLINK.DSK` for a
140K disk.

**Rationale**: The served folder is the user's, and the offer doesn't write to it.
The sink is the existing path from the session thread to the window thread,
and polling matches how the wizard watches for the link (R9).

**Alternatives considered**: Saving the image into the served folder with a
name that sorts first. Rejected because it writes into the user's folder and
depends on the user's other file names.

## R8. Bootstrap, write, and save without the modal dialogs

**Decision**: Factor non-modal entry points out of the existing commands:

- `CassoLinkManager::StartBootstrap (name, const LinkBootstrapChoices &,
  completion)`: the part of `BootstrapConnection` after its dialog, cassette
  audio included. `BootstrapConnection` calls it.
- `CassoLinkDriveManager::StartLinkDiskWrite`, made reachable with the kind,
  drive, and user's disk passed in, and an option that keeps the job window
  closed for a write the wizard started. Progress is
  `LinkOperation::progress` from `CassoLinkConnections::GetPendingJobs`.
- `ActionsLinkDisk::SaveLinkDiskImage`, `SaveLinkSosDisk`: called by the
  wizard after its own Save As prompt through the existing file dialog seam.

The wizard makes the `LinkDiskChoices::Kind::AppleIIBoot` disk for every
Apple II model and `Kind::Apple3Boot` for the Apple ///.

**Rationale**: The wizard is itself the dialog for these steps, and the
existing commands keep working through the same code.

## R9. Detecting that the Apple answered

**Decision**: The wizard polls `CassoLinkManager::IsConnectionReplying (name)`
in `OnDialogTick`, and a page enables Next when it turns true. A page that
has waited `kAnswerTimeoutSeconds` (60) without an answer shows what to check
and Try again (FR-023).

**Rationale**: `LinkState` changes already reach the window thread through
`HandleConnectionChanged`; reading the state per tick adds no callback.

## R10. Mapping the checklist onto connections and bootstrap choices

**Decision**:

| Checklist | Wizard connection | Bootstrap choices |
|---|---|---|
| Serial cable, Super Serial Card in slot N | Serial, the COM port from the connection page | `Port::SuperSerialCard`, `slot = N` |
| Serial cable, //c or //c Plus | Serial | `Port::AppleIIcSerial`, `iicPort` from the checklist |
| Serial cable, IIgs | Serial | `Port::AppleIIgsModem`: IN#2 and Ctrl+A 14B through the modem port's firmware, then a loader that reads the shim from the port's 8530, channel B, rather than a 6551 |
| Wi-Fi modem | WifiModem | as for the serial port it is plugged into; port 2 on a //c or //c Plus |
| Audio cable | Cassette, the audio devices from the connection page | `Port::Cassette` |
| Uthernet II | AdtProUdp for the ADTPro step, then Uthernet, an address or search | none (ADTPro route only) |
| Uthernet or LANceGS | AdtProUdp | none (ADTPro route only) |

The Apple /// has no bootstrap steps, so its routes are the image routes and
ADTPro.

A Wi-Fi modem connection has no PC fields: it listens on port 6400 and the
modem dials the PC. The connection page lists the PC's addresses and the
port, and the setup page adds a dial step (`ATDT <address>:6400`) ahead of
the bootstrap steps for the port the modem is plugged into.

## R11. The window and how it opens

**Decision**: `CassoLinkWizard : DxuiWizard` in `CassoEmuCore/CassoExplorer/`
opens modeless, centered on Casso Explorer, through a single-instance owner,
`CassoLinkWizardManager`, in `Window/Managers/`, following
`ExplorerHelp`/`ExplorerHelpWindow`: a second open brings the open window
forward (FR-003). It opens from the empty state's Get started button and from
"Get started with CassoLink..." on the CassoLink root's context menu, ahead
of "Add a CassoLink connection...". Take the CassoLink tour calls
`ExplorerWalkthroughs::Start (ExplorerTopic::CassoLink)`.

## R12. Where the wizard's rules live

**Decision**: The rules are data-in, data-out classes in
`CassoEmuCore/CassoExplorer/Model/` with unit tests and no window:
`LinkWizardChecklist` (the checklist and its JSON), `LinkWizardRoutes` (the
models' built-in hardware, the route order, what is missing, the disk size and
kind, the step labels, the connection settings and bootstrap choices). The
pages only display these and call the managers.

The page order for a route is `LinkWizardRoutes::GetPageSequence`. The
wizard reaches CassoLink only through `ILinkWizardHost` (start and stop the
wizard link, bootstrap, offer and withdraw the disk, write the disk, save the
image, read the link state and progress, find or add the connection, start
the tour). `CassoLinkWizardManager` implements it over the managers, and the
tests implement it with a fake.

**Rationale**: Constitution VI; the routes are the part most worth asserting,
and the interface lets the page flow run in a test without CassoLink.

## R13. Serial speeds on the Apple /// and the IIgs

**Apple ///**: the 6551 at $C0F0 has a 1.8432 MHz crystal, so control rate 0
(16x the external clock) is 115,200 baud. MAME's apple3 matches it. The SOS
.RS232 driver takes rates 1 to 15 only, and its interrupt receive drops bytes
at 115,200. SOS.INTERP therefore writes the 6551 directly for rate 0 (command
$0B, no interrupts; I/O enabled in $FFDF) and polls it, with a ring buffer
filled while sending. ADTPro's SOS client does the same. 230,400 has no rate
on the ///. The session runs at the speed the SOS disk was made at: no speed
change follows Ready. Measured in MAME apple3 at real speed: 140K disk read in
130 s at 19,200 and 71 s at 115,200; SOS.KERNEL (22,016 bytes) in 29.9 s and
16.4 s.

**IIgs**: the 8530's baud rate generator tops out at 19,200; 115,200 is the 3.6864
MHz RTxC clock divided by 32, and 230,400 would be by 16. No 38,400 or 57,600. MAME's
null modem has no 230,400 setting, so MAME can't run 230,400.

MAME 0.289's 8530 drops received bits when the receiver is clocked from
RTxC and the baud rate generator is off, which is how 115,200 is set up, so
nothing is received at that speed. MAME fixed it after 0.289 (GitHub
#16062). Measured 2026-12-10 in MAME 0.289's apple2gs at 115,200: ADTPro
sent its Size request, the PC replied in 2 ms, but the 8530 never
flagged a received byte. With the scenario test's Lua tap turning the
generator on (the receive clock stays RTxC divided by 32), ADTPro received
the 140K disk in 80 s. The wizard therefore sets ADTPro on a IIgs to 115,200
like every other Apple.

CassoLink runs a IIgs at 1 MHz, since its waits are counted in cycles. Its
shim and program read the 8530 through the firmware-style calls at first,
about 128 cycles a byte against 89 at 115,200, so the 3-byte FIFO overran
and the program load stalled. Both now poll register 0 and read the data
register directly, at absolute addresses set for the port: the shim's page
loop takes 54 cycles a byte and the program's packet loops about 67, timed
from the listing. Running the IIgs fast only while receiving was passed
over: the timeouts are counted in cycles, and an accelerator changes the
fast speed. Measured 2026-12-10 in the patched MAME at 115,200: the saved
800K disk gets to Ready, PRODOS (17,128 bytes) is read in 6 s, a file is
copied to the Apple and read back, and a 140K disk is read in 33 s, with no
NAKs.

230,400 brings a byte every 44 cycles, under both loops, so it runs at
115,200 on a IIgs as on a 6551: the shim and the universal disk set the
8530 to 115,200 for it, and the program sends a NAK for Set speed to it.
KEGS 1.38 and GSplus model the 8530's speed but queue received bytes
without overrun, so an overrun never happens there. Not measured on hardware.

## R14. ADTPro on an Apple //c's port 1

Measured 2026-12-10 on a real Apple //c (see
`specs/033-casso-explorer/real-2c-findings.md`, section "ADTPro sends nothing
on port 1, 2026-12-10"): on port 1, the printer port, the 6551's status
register reads $50 whatever the PC does. Bit 6 is set, so DSR reads not ready,
while DCD reads ready and the transmit register is empty. ADTPro's serial send
routine loops until the status ANDed with $50 equals $10, so it never sends on
that port. CassoLink's program does not test DSR.

**Decision**: on a //c with a serial cable on port 1, the wizard lists the
one-time setup ahead of ADTPro and chooses it by default. The route page notes
that ADTPro supports only the modem port, and the ADTPro page has a hint
about DSR while nothing has arrived. The //c Plus was not measured, so its
order is the usual one.

**Emulation**: Casso's 6551 reads DSR ready unless `Acia6551::SetModemInputs`
sets it otherwise. The scenario tests set port 1's DSR to not ready: ADTPro
sends nothing, and the link is Ready after the one-time setup.