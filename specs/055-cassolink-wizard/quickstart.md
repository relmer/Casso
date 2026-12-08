# Quickstart: validating the CassoLink wizard

Build with `scripts/Build.ps1` (Debug, x64). In a fresh worktree, run
`scripts/FetchRoms.ps1` first. Set `CASSO_PROFILE_DIR` to a scratch folder on
every Casso Explorer launch so the test copy doesn't pass its command line to an open one.
Launch on the portrait monitor and close each copy by its process ID with
`CloseMainWindow`.

## 1. The property sheet split matches (FR-030, SC-006)

Before the split commit, at 125% and then 150%:

1. Open Casso's Settings, Casso Explorer's Options, and a WOZ image's
   Properties. Capture each tab with PrintWindow.
2. Tab through each page and record the order of the focused controls.

After the split, repeat. Every capture matches pixel for pixel, and every Tab
order matches.

## 2. Unit tests

```powershell
scripts/Build.ps1 -Project UnitTest
vstest.console.exe x64\Debug\UnitTest.dll /Tests:DxuiPropertySheetTests,DxuiWizardTests,DxuiProgressBarTests,LinkWizardChecklistTests,LinkWizardRoutesTests,CassoLinkHostTests,CassoLinkConnectionsTests,CassoExplorerPrefsTests
```

All pass, the existing property sheet and Options tests included.

## 3. The serial route end to end (User Story 1)

1. Start Casso with an emulated //e, a Super Serial Card in slot 2, and its
   serial port on TCP. Boot a blank 5.25" disk in drive 2 and DOS 3.3 in
   drive 1.
2. In Casso Explorer with no connections, open CassoLink, choose Get started.
3. Check Apple //e, a Super Serial Card in slot 2, a null-modem cable, and
   blank 5.25" floppies. The route is the one-time setup.
4. On the connection page choose the emulated serial port. Type the command
   shown into the emulator, choose Send; the bar runs and Next enables.
5. Write the CassoLink disk to drive 2; boot it. The last page lists the
   drives; Finish saves one connection.

## 4. The other routes

- Floppy emulator checked: the image saves; the size is 800K for a //c Plus
  with only 3.5" disks checked.
- ADTPro disk and a serial cable: an emulated Apple running ADTPro's client
  lists `CASSOLINK.DSK` first; Receive fills the bar to Done.
- Only an Uthernet II checked: the route page lists what is missing and Next
  is disabled.
- Cancel on any page: `CassoExplorerPrefs.json` has no new connection.
