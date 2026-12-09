# Implementation Plan: Walkthroughs

**Branch**: `053-walkthroughs` | **Date**: 2026-12-05 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/053-walkthroughs/spec.md`

## Summary

Move the Disk Inspector's walkthrough (`InspectorWalkthrough` and
`WalkthroughPart`) into a Dxui widget, `DxuiWalkthrough`, that takes its steps
and a function returning each step's area rectangle from the host window. The
Disk Inspector then uses the widget and looks the same. Casso Explorer gets a
manager, `ExplorerWalkthroughs`, with a table of topics (the general
walkthrough first), the rules for when a topic opens by itself, a queue for
topics that cannot open yet, and seen state saved in `CassoExplorerPrefs`.
Help > Walkthroughs lists the topics, and the Options dialog adds the
automatic setting and the reset command.

## Technical Context

**Language/Version**: C++23, MSVC toolset v145 (VS 2026)

**Primary Dependencies**: Dxui (the project's Direct2D UI library), CassoEmuCore

**Storage**: `CassoExplorerPrefs` JSON, beside the emulator's `UserPrefs.json`;
`DiskInspectorPrefs::isWalkthroughSeen` for the inspector

**Testing**: Microsoft Native CppUnitTest in `UnitTest`, with fakes for the
text renderer, the theme and the host

**Target Platform**: Windows 10 and 11, x64 and ARM64

**Project Type**: Desktop application (Win32 + Direct2D)

**Performance Goals**: The walkthrough draws in the same frame as the window;
no extra frames while it is idle.

**Constraints**: Pixel-identical Disk Inspector walkthrough (SC-001). No code
in an executable project.

**Scale/Scope**: One Dxui widget, one Casso Explorer manager, a topic table of
seven walkthroughs, prefs and menu changes.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| Principle | Status | In this plan |
|---|---|---|
| I. Code Quality | Pass | EHM where a call can fail, declarations at the top, no anonymous namespaces, one class per `.h`/`.cpp` pair. New classes are listed under Project Structure. |
| II. Testing Discipline | Pass | The widget's step logic, placement, input and paint calls are tested with a fake text renderer. The manager's open rules and queue are tested with a fake host. Prefs round-trip in memory. Each new test is checked against a stubbed implementation. |
| III. User Experience Consistency | Pass | One walkthrough look in both windows. Labels are sentence case. Every theme draws through `IDxuiTheme`. |
| IV. Performance Requirements | Pass | Painting is a handful of rectangles and three strings, only while a walkthrough is open. |
| V. Simplicity & Maintainability | Pass | One widget replaces the inspector's two classes; only the step text and area mapping are left in the inspector. |
| VI. Thin Executable, Testable Core | Pass | The widget is in Dxui and the manager in CassoEmuCore. Nothing is added to `Casso/` or `CassoExplorer/`. |

No violations, so Complexity Tracking is empty.

**Post-design re-check**: passes. `CassoExplorerWindow.cpp` and
`ExplorerMenus.cpp` are large, so the topic logic goes in the new manager and
the topic text in a separate table, not in either file.

## Project Structure

### Documentation (this feature)

```text
specs/053-walkthroughs/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/
│   └── dxui-walkthrough.md
└── tasks.md             # /speckit-tasks
```

### Source Code (repository root)

```text
Dxui/Widgets/
├── DxuiWalkthrough.h / .cpp            # new: card, dimming, outline, buttons, keys, placement

CassoEmuCore/Ui/DiskInspector/
├── InspectorWalkthrough.h / .cpp       # reduced to the inspector's steps and area enum
├── Components/WalkthroughPart.h / .cpp # removed; DiskInspectorWindow uses DxuiWalkthrough

CassoEmuCore/CassoExplorer/
├── Model/ExplorerWalkthroughTopics.h / .cpp   # new: topic ids, titles, steps, areas
├── Model/CassoExplorerPrefs.h / .cpp          # seen topics, automatic setting
├── Window/Managers/ExplorerWalkthroughs.h / .cpp  # new: opening rules, queue, area rects
├── Window/ExplorerWindowParts.h / .cpp        # owns ExplorerWalkthroughs
├── CassoExplorerWindow.cpp                    # paint over the window, input first to the walkthrough
├── CassoExplorerCommands.h / .cpp             # Help > Walkthroughs submenu
├── CassoExplorerOptionsDialog.h / .cpp        # setting and reset command
└── trigger sites (see research.md R-006)

UnitTest/Dxui/DxuiWalkthroughTests.cpp          # new; replaces most of InspectorWalkthroughTests
UnitTest/EmuTests/InspectorWalkthroughTests.cpp # the inspector's steps and areas only
UnitTest/CassoExplorer/ExplorerWalkthroughsTests.cpp      # new
UnitTest/CassoExplorer/ExplorerWalkthroughTopicsTests.cpp # new
UnitTest/CassoExplorer/CassoExplorerPrefsTests.cpp        # new cases
```

**Structure Decision**: The widget is in Dxui because it uses only Dxui types.
Casso Explorer's topics are split into a data table (Model) and a manager
(Window/Managers), the same split the window uses for its other parts.

## Complexity Tracking

None.
