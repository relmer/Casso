# Implementation Plan: Getting started with CassoLink

**Branch**: `055-cassolink-wizard` | **Date**: 2026-12-08 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/055-cassolink-wizard/spec.md`

## Summary

Factor the page hosting out of `DxuiPropertySheet` into `DxuiPagedWindow`, in
a separate commit, and derive a new `DxuiWizard` from it with
`DxuiWizardPage` pages, a step list, and Back, Next, and Cancel. Add
`DxuiProgressBar`. In Casso Explorer, add `CassoLinkWizard` with its pages,
the checklist and route rules as tested model classes, a single-instance
manager, Get started in the CassoLink empty state, and "Get started with
CassoLink..." on the CassoLink menu. The routes drive the existing CassoLink
code through non-modal entry points factored out of the existing commands, a
wizard connection that is saved only on Finish, and an offer that lists the
CassoLink disk first to ADTPro's client and reports its progress.

## Technical Context

**Language/Version**: C++23, MSVC toolset v145 (VS 2026)

**Primary Dependencies**: Dxui (the project's Direct2D UI library), CassoEmuCore

**Storage**: `CassoExplorerPrefs` JSON: `linkWizard` (the checklist) and
`links` (the connection saved on Finish)

**Testing**: Microsoft Native CppUnitTest in `UnitTest`, with the existing
CassoLink fakes (`IByteStreamFactory`, `InMemoryCassoLinkFolder`,
`QuietSink`) and Dxui layout tests that call `Layout` without a window

**Target Platform**: Windows 10 and 11, x64 and ARM64

**Project Type**: Desktop application (Win32 + Direct2D)

**Performance Goals**: The wizard draws only on change and while a progress
bar runs; polling the link is one state read per tick.

**Constraints**: Settings, Options, and WOZ Properties look and tab the same
after the split (FR-030, SC-006). No code in an executable project. The
user's served folder is left alone.

**Scale/Scope**: Dxui classes for the split, the wizard, and the progress
bar; a Casso Explorer window and its pages; the model classes; a manager;
and changes to the CassoLink
connections, ADTPro server, link, drive, and bootstrap managers.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| Principle | Status | In this plan |
|---|---|---|
| I. Code Quality | Pass | EHM where a call can fail, declarations at the top, one class per `.h`/`.cpp` pair, banners and alignment per `.github/copilot-instructions.md`. |
| II. Testing Discipline | Pass | The existing sheet tests pass after the split without edits. New tests: wizard navigation and layout, progress bar states, checklist JSON, every route rule and size, the ADTPro offer's listing order and progress, the wizard connection's save and cancel. No file I/O in unit tests. |
| III. User Experience Consistency | Pass | The wizard uses the Options dialog's frame, theme, and buttons; sentence case; links are `DxuiButton::Variant::Link`. |
| IV. Performance Requirements | Pass | No work while idle beyond a state read per tick. |
| V. Simplicity & Maintainability | Pass | The rules are in two model classes; the pages call existing code through factored-out entry points, not copies. |
| VI. Thin Executable, Testable Core | Pass | Everything is in Dxui and CassoEmuCore. |

No violations, so Complexity Tracking is empty.

**Post-design re-check**: passes. The wizard connection and the ADTPro offer
are additions to `CassoLinkConnections` and the ADTPro server behind the
existing seams, so they are tested with the existing fakes.

## Project Structure

### Documentation (this feature)

```text
specs/055-cassolink-wizard/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/dxui-wizard.md
└── tasks.md
```

### Source Code (repository root)

```text
Dxui/Window/
├── DxuiPagedWindow.h/.cpp        # new: page hosting moved out of the sheet
├── DxuiPropertySheet.h/.cpp      # derives from DxuiPagedWindow
├── DxuiWizard.h/.cpp             # new
└── DxuiWizardPage.h/.cpp         # new
Dxui/Widgets/
└── DxuiProgressBar.h/.cpp        # new

CassoEmuCore/CassoLink/
├── CassoLinkHost.h               # ICassoLinkFolder::GetPinnedName
├── CassoLinkOfferFolder.h/.cpp   # new: lists an offered image first
├── Host/CassoLinkAdtProServer.cpp # pinned name first; per-block progress
└── Session/CassoLinkSessionTypes.h # ICassoLinkSessionSink::OnAdtProSend

CassoEmuCore/CassoExplorer/
├── CassoLinkWizard.h/.cpp        # new: the window, its state, its pages
├── CassoLinkWizardPages.h/.cpp   # new: the page classes
├── Model/LinkWizardChecklist.h/.cpp  # new
├── Model/LinkWizardRoutes.h/.cpp     # new: routes and page order
├── ILinkWizardHost.h             # new: the wizard's calls into CassoLink
├── Model/CassoExplorerPrefs.h/.cpp   # linkWizard
├── Model/CassoLinkConnections.h/.cpp # wizard link, offer, progress
├── Window/Managers/CassoLinkWizardManager.h/.cpp  # new: single instance
├── Window/Managers/CassoLinkManager.cpp           # StartBootstrap, menu item
├── Window/Managers/CassoLinkDriveManager.cpp      # write without the dialogs
└── Window/Panes/CassoLinkEmptyState.h/.cpp        # FR-001 text, Get started

UnitTest/Dxui/
├── DxuiWizardTests.cpp           # new
└── DxuiProgressBarTests.cpp      # new
UnitTest/CassoExplorer/
├── LinkWizardChecklistTests.cpp  # new
└── LinkWizardRoutesTests.cpp     # new
UnitTest/CassoLink/CassoLinkHostTests.cpp          # offer listing and progress
UnitTest/CassoExplorer/CassoLinkConnectionsTests.cpp # wizard link
```

Each new `.cpp` is added to its `.vcxproj` and `.vcxproj.filters`.

**Structure Decision**: Dxui classes in the Dxui library, Casso Explorer
window and pages beside the other Casso Explorer dialogs, rules in `Model/`,
the single-instance owner in `Window/Managers/`.

## Delivery order

1. Merge `053-help-pages` (done: `6c1a8453e`).
2. The split, as a separate commit, with before and after captures (FR-030).
3. `DxuiWizard`, `DxuiWizardPage`, `DxuiProgressBar`, with tests.
4. Model: checklist, routes, prefs, with tests.
5. CassoLink: wizard link, offer and progress, non-modal entry points, with
   tests.
6. The window: User Story 1 pages, the manager, the empty state, the menu.
7. User Stories 2 to 5.
8. Walkthrough step text, help text, CHANGELOG, the owner's review of the
   text (FR-025).

## Complexity Tracking

None.
