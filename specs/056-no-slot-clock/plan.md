# Implementation Plan: No-Slot Clock

**Branch**: `056-no-slot-clock` | **Date**: 2026-12-09 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/056-no-slot-clock/spec.md`

## Summary

Add a DS1216 no-slot clock to the //e, enhanced //e, //c, and //c Plus. The clock is a pure state machine in `CassoEmuCore`, attached to the internal ROM router as a second window handler for accesses to $C3xx and $C8xx while internal ROM is mapped. It reads host local time through an injected time source. A `noSlotClock` machine setting, on by default, controls it, and a Hardware page checkbox changes it with a restart. A new 6502 program, `CASSONSC.SYSTEM`, is assembled at runtime from source embedded in the library and installed on the stock ProDOS 2.4.3 disk ahead of `BASIC.SYSTEM`.

## Technical Context

**Language/Version**: C++ (stdcpplatest, MSVC v145); 6502 assembly in the AS65 dialect of `CassoCore`'s assembler

**Primary Dependencies**: Windows SDK and STL only

**Storage**: `UserPrefs.json` machine settings (`noSlotClock`); the stock disk file `ProDOS 2.4.3.po` in the disk folder

**Testing**: CppUnitTestFramework in `UnitTest` for the clock, router, settings, and installer; `ScenarioTests` for booting the stock disk on each machine

**Target Platform**: Windows 10/11, x64 and ARM64

**Project Type**: Desktop emulator; all new logic in `CassoEmuCore`

**Performance Goals**: The //c fast internal ROM path stays in use on every page but $C3 and $C8. A //e already arbitrates every internal ROM read through the router, so the clock adds one pointer test per access there.

**Constraints**: The resident ProDOS clock routine fits in 125 bytes. The driver prints nothing and never waits for a key. No code is copied from AppleWin, MAME, or `prodos-drivers`.

**Scale/Scope**: One device, one router change, one setting, one 6502 program, and one post-download install step

## Constitution Check

| Principle | Status |
|---|---|
| I. Code quality | EHM, alignment, and banners per `.github/copilot-instructions.md`; checked with `scripts/CheckStyle.ps1 -Mode Staged` before each commit |
| II. Testing | The clock takes an injected time source, so every behavior is unit tested without host state. The installer works on an in-memory volume. Booting real ProDOS is a scenario test. |
| III. UX consistency | One sentence-case checkbox label, approved by the owner before push |
| IV. Performance | //c fast path off only for $C3 and $C8 |
| V. Simplicity | No save-state machinery is added; the offset is session state |
| VI. Thin exe | Nothing goes in `Casso.exe` |

No violations.

## Project Structure

### Documentation (this feature)

```text
specs/056-no-slot-clock/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── contracts/cassonsc-driver.md
└── tasks.md
```

### Source Code

```text
CassoEmuCore/
├── Machines/Apple2/Common/
│   ├── NoSlotClock.h / .cpp          # DS1216 state machine, IRomWindowHandler
│   ├── HostClock.h / .cpp            # local time source, std::function seam
│   ├── CxxxRomRouter.h / .cpp        # second handler slot for the clock
│   └── CassoNsc.s                    # CASSONSC.SYSTEM 6502 source
├── Common/CassoNscInstaller.h / .cpp # assemble driver, install on a ProDOS image
├── CassoLink/Apple/AppleSources.targets  # embed CassoNsc.s
├── Core/MachineConfig.h / .cpp       # noSlotClock key
├── Shell/MachineBuilder.cpp          # create and attach the clock
├── AssetBootstrap.cpp                # post-download install
└── Ui/Settings/                      # SettingsJson, SettingsPanelState, HardwarePage

UnitTest/EmuTests/NoSlotClockTests.cpp, CxxxRomRouterClockTests.cpp, CassoNscInstallerTests.cpp
UnitTest/UiTests/SettingsPanelStateTests.cpp (additions)
ScenarioTests/NoSlotClockBootTests.cpp
```

**Structure Decision**: Follow the existing `MigChip` and `StockDisk800K` patterns. Details are in [research.md](research.md).

## Complexity Tracking

None.
