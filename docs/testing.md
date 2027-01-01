# Testing

How the Casso test suite is put together, what each part is for, and the one
place where the default is deliberately weaker than what is available.

## Quick reference

Everything below runs from the repository root in PowerShell 7.

### The test binaries

| Binary | Source | Contents | How to run |
|---|---|---|---|
| `UnitTest.dll` | `UnitTest/`, except `UnitTest/DebuggerTests/` and the machine tests | The unit suite. CI runs it. | `.\scripts\RunTests.ps1 -Build` |
| `DebuggerUnitTest.dll` | `UnitTest/DebuggerTests/`, built by `DebuggerUnitTest/DebuggerUnitTest.vcxproj` | The debugger tests, the other part of the unit suite. CI runs it. | The same command runs all three DLLs |
| `MachineTests.dll` | `UnitTest/`, built by `MachineTests/MachineTests.vcxproj` | The tests that run an emulated machine. CI runs it. | The same command |
| `ScenarioTests.dll` | `ScenarioTests/` | System tests that boot real guests from fetched disks. Not run by CI. | `.\scripts\RunTests.ps1 -Build -Scenario` |

The unit suite is two DLLs, and the machine tests are a third. A DLL has at most 65,535 exports, and one over that
limit fails to link with LNK1189. Each test takes two exports, from the
`TEST_METHOD` in `UnitTest/Pch.h`. `RunTests.ps1` runs the three DLLs, applies
`-Filter` to each, and prints one `Total:` line for them. The results CSV has
the tests of all three.

A new test source under `UnitTest/DebuggerTests/` goes in
`DebuggerUnitTest.vcxproj`, one that runs an emulated machine in
`MachineTests.vcxproj`, and any other in `UnitTest.vcxproj`. A source with
tests is in one project only. A helper source with no tests, such as
`EmuTests/TestMachine.cpp`, is in each project that uses it.

### `RunTests.ps1` switches

| Switch | Effect |
|---|---|
| `-Build` | Build first. Without it, a test assembly older than its sources is an error. |
| `-Configuration Debug\|Release` | Which build to run. Default: Debug. |
| `-Platform x64\|ARM64\|Auto` | Default: Auto, the host's architecture. |
| `-Filter <text>` | Run matching tests only. See below. |
| `-Scenario` | Run `ScenarioTests.dll` in place of the unit and machine test DLLs. Fetches the stock disks first. |
| `-Sanitize` | Run the AddressSanitizer build. x64 only. Combine with `-Build`. |
| `-AllowStale` | Run a test assembly that is older than its sources. |
| `-NormalPriority` | Run at normal process priority. The default is below normal. |
| `-LowPriority` | Run at idle priority. |

### Filters

A bare word matches any part of the fully qualified name. Text with a filter
operator (`~ = ! & | ( )`) is passed to vstest as written.

```powershell
.\scripts\RunTests.ps1 -Filter Merlin                              # every test with Merlin in its name
.\scripts\RunTests.ps1 -Filter "FullyQualifiedName~HeatHistoryTests"  # one class
.\scripts\RunTests.ps1 -Filter "Name=OnePictureCostIsMeasured"       # one method, exact
.\scripts\RunTests.ps1 -Filter "FullyQualifiedName~Reverse&Name!~Disk"
.\scripts\RunTests.ps1 -Filter "Name~CostIsLogged|Name~CostIsMeasured"
```

The console lists each test by its method name alone, with its time. A method
name used in more than one class is listed once per class, so two lines with
one name and different times are two tests. Use
`FullyQualifiedName~Class::Method` to run one of them.

A filtered run prints `FILTERED RUN -- this is NOT the full suite.` Run the
full suite before a merge.

### Where the unit tests are

| Folder | Area |
|---|---|
| `UnitTest/` (top level) | CPU, assembler, command line, Applesoft tokenizer, text codecs |
| `UnitTest/EmuTests/` | The emulated machine: devices, disk, video, history, reverse execution |
| `UnitTest/DebuggerTests/` | The debugger. Builds into `DebuggerUnitTest.dll`. |
| `UnitTest/Dxui/` | The Dxui controls, with mock painter, text renderer and theme |
| `UnitTest/UiTests/` | The shell and its windows |
| `UnitTest/CassoExplorer/` | Casso Explorer |
| `UnitTest/CassoLink/` | CassoLink |
| `UnitTest/ControllerTests/` | Game controllers and input mapping |
| `UnitTest/NetworkTests/` | The Uthernet II and the network layer |
| `UnitTest/PrinterTests/` | Printers |
| `UnitTest/Audio/`, `UnitTest/Devices/` | Sound and device cards |
| `UnitTest/CaptureTests/` | Screen and video capture |
| `UnitTest/UpdateTests/` | The updater |

Fixtures are in `UnitTest/Fixtures/`, `UnitTest/HarteVectors/` and
`UnitTest/MerlinCorpus/`. The ROMs are fetched by `scripts/FetchRoms.ps1`,
which `RunTests.ps1` runs when one is missing.

### Benchmarks

Some unit tests time an operation at full scale and write the cost to the test
output. A few also fail above a ceiling. They run in the default suite. Their
times are fixed from run to run, and they take about 21 seconds of a Debug run.

| Test | Cost measured | Build |
|---|---|---|
| `HeatHistoryTests.RebuildCostIsLogged` | Rebuilding the heat map from history | Both |
| `HeatHistoryTests.TheNewChannelsCostIsLogged` | The heat map's added channels | Both |
| `HistorySeekCostTests.EverySeekByCycleIsMeasured` | A history seek by cycle | Both |
| `HistoryThumbnailCostTests.EveryThumbnailStageIsMeasured` | Each stage of a history thumbnail | Both |
| `HistoryScratchPictureTests.OnePictureCostIsMeasured` | One history picture | Both |
| `VideoFrameComposerTests.ComposeCostIsMeasured` | One video frame, in one mode and in eight, and one display switch access | Both |
| `ReverseReplayTests.RecordingCostIsLogged` | History recording | Both |
| `SliceInputSampleTests.SampleCostIsLogged` | An input sample | Both |
| `CallRecorderCostTests.TheRecorderCostIsMeasuredOnEachWorkload` | The call recorder, per workload | Both |
| `TapeTurboGovernorTests.SixteenKilobyteFastLoadTakesUnderTenSecondsOfHostTime` | A 16 KB tape fast load | Both |
| `CallStackRebuildCostTests.RebuildCostIsLogged` | Rebuilding the call stack from history | Release |
| `ShadowCpuCostTests.AScratchCpuIsCheapEnoughToBuildPerPrediction` | A scratch CPU for one prediction | Release |
| `PerformanceTests.CycleEmulation_MeetsBudget` | Emulated cycles per second | Release |
| `PerformanceTests.EachMachineThroughput_CostIsLogged` | Emulated cycles per second for each Apple II machine | Release |
| `PerformanceTests.Apple3Throughput_KeepsUpWithTheRealMachine` | The Apple ///'s speed against the real machine's | Release |
| `Apple3PanelTests.BuildingEveryPanel_CostIsLogged` | Every Apple /// debugger panel | Both |

The Release tests are inside `#ifdef NDEBUG`. To read the costs, run the
benchmarks alone. Each cost is printed above its test's result line:

```powershell
.\scripts\RunTests.ps1 -Build -Configuration Release -Filter "Name~CostIsLogged|Name~CostIsMeasured|Name~EverySeekByCycleIsMeasured|Name~EveryThumbnailStageIsMeasured|FullyQualifiedName~PerformanceTests|FullyQualifiedName~ShadowCpuCostTests|Name~SixteenKilobyteFastLoad"
```

```
history picture: first 7.57 ms (builds the scratch machine), then 0.328 ms each; a strip of 20 at 8 a second refreshes in 2.5 s
  Passed OnePictureCostIsMeasured [52 ms]
```

### Other test scripts

| Script | Purpose |
|---|---|
| `scripts/RunHarteTests.ps1` | Download and generate the full Harte vector set, build, and run the Harte tests. `-Opcode A9` for one opcode, `-MaxVectors <n>` for a short run, `-Cpu`, `-SkipGenerate`. See "Getting the full set". |
| `scripts/RunDormannTest.ps1` | Download Klaus Dormann's 6502 functional test and assemble it with `CassoCli.exe` in AS65 mode. |
| `scripts/RunMerlinOracles.ps1` | Assemble each shipped Merlin Pro object from its vendor source through `CassoCli.exe` and compare. |
| `scripts/RunCa65Oracles.ps1` | Assemble ca65 sources with cc65's tools and with `CassoCli.exe` and compare the programs. It needs an installed cc65. |
| `scripts/RunCc65Oracles.ps1` | Build ca65 programs of one or more files with each mix of cc65's `ca65` and `ld65` and `CassoCli.exe`'s, and compare. It needs an installed cc65. |
| `scripts/BuildCc65TestLibrary.ps1` | Build `apple2.lib` and `apple2enh.lib` from a cc65 source tree, for the `-Library` parameter of `RunCc65Oracles.ps1`. |
| `scripts/BuildCa65Samples.ps1` | Build bootable disks from public ca65 projects. `-Clone` gets the projects, and `-Cc65Root` compares each program with the one cc65 builds. See [ca65-samples.md](ca65-samples.md). |
| `scripts/RunMutation.ps1` | One mutation test: replace `-Anchor` with `-Mutation` in `-File`, run the suite, and restore the file. The run passes when a test fails. |
| `scripts/RunBuildLoopGate.ps1` | Run the assemble, place, list, boot and launch loop and check it against its time budget. `-SkipLaunch` on a machine with no desktop. |
| `scripts/CheckDemoDisks.ps1` | Rebuild each demo disk from its sources and compare with the committed disk. |
| `scripts/UpdateCycleReference.ps1` | Regenerate `docs/cycle-reference.md`. `-Check` reports staleness only. |
| `scripts/CheckStyle.ps1 -Mode Tree` | The style gate over the whole tree. CI runs it on every push. |

### What CI runs

`.github/workflows/ci.yml` runs the style gate over the tree, builds, fetches
the fixture ROMs, runs `UnitTest.dll`, `DebuggerUnitTest.dll` and `MachineTests.dll` through
`vstest.console.exe`, checks that the demo disks match their sources, and
checks that the test run left the working tree as it was. The scenario suite, the AddressSanitizer builds and the
full Harte depth are local runs.

### From VS Code

The `Run Tests` tasks do not build. The `Build + Test Debug (current arch)` and
`Build + Test Release (current arch)` tasks build first.

## Running it

```powershell
.\scripts\RunTests.ps1 -Build            # build, then run the unit and machine suites
.\scripts\RunTests.ps1 -Build -Filter Merlin
.\scripts\RunTests.ps1 -Build -Scenario  # the scenario suite -- see below
```

`RunTests.ps1` does not build unless you pass `-Build`, and it refuses to run
when a test assembly is older than the newest source that compiles into it.
That guard exists because a bare run against a stale test DLL reports a
confident green, which has bitten this project before.

Debug and Release do **not** run the same tests, and Release is not a
substitute for Debug. `ExpectedEhmAssert` has its `RequireCount()` and its
destructor's did-an-assert-fire check compiled out in Release, so those tests
still execute the code under test but verify nothing about the assert; they
would pass with the guard deleted. Run Debug before merging.

## Running it on another machine

`scripts/RunJob.ps1` runs a job on this machine or on a separate Windows build
machine, whichever suits it, and returns the job's exit code:

```powershell
.\scripts\RunJob.ps1 debug      # build x64 Debug
.\scripts\RunJob.ps1 release    # build x64 Release
.\scripts\RunJob.ps1 analysis   # rebuild x64 Debug with code analysis
.\scripts\RunJob.ps1 unit       # build, then the unit and machine suites
.\scripts\RunJob.ps1 asan       # the same two suites with AddressSanitizer
.\scripts\RunJob.ps1 scenario   # build, then the scenario suite
.\scripts\RunJob.ps1 gate       # RunMergeGate.ps1
```

`-Configuration` and `-Filter` work as they do for `RunTests.ps1`. Set the
build machine once per clone with `git config casso.buildHost <ssh host>`.

| Job | Where it runs |
|---|---|
| `debug`, or any filtered test run | here, or on the build machine when this one is busy or short of memory |
| `release`, `analysis`, `unit`, `asan` | the build machine, or here when it is in line there and this machine is idle |
| `scenario`, `gate` | the build machine |
| any job that ran out of memory here | again on the build machine |
| any job, when the build machine is unavailable | here |

A job that has been in line on the build machine for a minute moves here as soon
as this machine is idle. Idle means the CPU is at 50% or less, with 24 GB of memory
and 75 GB of commit memory free. One moved job runs here at a time. It runs on the
snapshot that was sent, in `Casso-worktrees\run-job`, so later edits in the worktree
and programs that run from it don't matter. Every worktree shares that folder. Its
build output stays for the next job, and the folder can be deleted when no job is
using it.

Only an out-of-memory error from the compiler or linker causes a second run. Any
other failure is the job's result. `-Where Here` or `-Where Remote` overrides the
table.

**A program built on the build machine is not copied back.** For one to run on this
machine, use `Build.ps1`.

### On the build machine

`scripts/RunRemote.ps1` sends the job over SSH.

The job runs on the working tree as it is, uncommitted and new files included.
Nothing in the checkout changes, and there is no need to commit first. Of the
ignored files, only test fixtures and disks are sent.

**Exit code 125 means there is no result.** The machine was off, the connection
dropped, or the job was canceled. It is not a test failure, and never a pass:
exit code 0 requires a result file for the exact snapshot that was sent, and at
least one test for a test job.

The machine has two slots, and the next job in line gets the first one that is
free. A job stays in its slot from its build to the end of its tests. The merge
gate uses a slot for one step at a time, so other jobs can run between its steps.
Two jobs from one worktree never overlap.

One full build can commit almost 60 GB, so a machine with less than 64 GB of RAM, or
a commit limit under 150 GB, has one slot. A job also waits while another one is
running and less than 75 GB of commit memory is free. Jobs sent by scripts from before the slots use the
same two places, one for their builds and one for their tests.

Each worktree has a work folder on the machine, so its next build is
incremental. It also has a separate temp folder, because many tests write to fixed
paths there. An analysis job builds into `x64\DebugAnalysis` there, so it does not
cause a full Debug build in the next job. Ctrl+C cancels a job. `scripts/ShowJobQueue.ps1` lists the active
and recent jobs.

**Check the SKIPPED count.** Without CiderPress II, MAME or a test disk, some
tests check nothing and are reported as passed. The script copies those from
this machine, along with `Documents\Casso Disks` and the disks in Downloads that
tests read. It prints how many tests logged SKIPPED or are ignored with
`TEST_IGNORE`, and lists them in `skipped.txt` beside the logs.

The machine needs an SSH server with PowerShell 7 as its default shell, Git, and
Visual Studio 2026 with the C++ desktop workload, the ARM64 tools and
AddressSanitizer. CiderPress II needs the .NET 8 runtime there, and the search
tests fail when File Explorer hides file extensions. Everything is stored in
`D:\casso`.

## Where a build keeps its data

A build that is not an official release stores every file it reads and writes in
a separate data folder, so a test launch doesn't touch the settings of an
installed copy.

| Build | Data folder |
|---|---|
| Any build, with `CASSO_PROFILE_DIR` set | that folder |
| A signed release, or an MSIX | `%LOCALAPPDATA%\Casso` |
| Any other build, inside a checkout | `CassoData\` at the repo root |
| Any other build, with no repo above it | `CassoData\` beside the binary |

The repo root is the nearest folder above the binary that has a `.git` entry,
which is a file in a worktree. Debug and Release builds of one checkout share
its `CassoData\`, and `.gitignore` lists it.

A launch of a developer build doesn't change `%LOCALAPPDATA%\Casso`, so a test
session has no backup and restore of `UserPrefs.json` to do. A new checkout or
worktree starts from defaults. `scripts/FetchRoms.ps1` puts the ROMs in its
`CassoData\`, and `scripts/FetchStockDisks.ps1` reads the disk cache from
there. The unit and scenario suites run inside the test host, so they resolve
the folder from the test assembly in the checkout's output folder, the same
`CassoData\` the build under test uses. The Harte vectors stay in
`%LOCALAPPDATA%\Casso\HarteTests`, since no build reads them at run time and
every checkout shares them.

A new worktree has no preferences yet, so the walkthroughs in Casso Explorer,
the debugger, and the disk inspector open again. To turn those off for every
build, set a registry value:

```powershell
reg add HKCU\Software\Casso /v NoWalkthroughs /t REG_DWORD /d 1 /f
```

The Walkthroughs menus open them as usual. Delete the value, or set it to `0`,
to turn them back on.

## Testing an MSIX update

Windows only upgrades a signed MSIX, so an update to an MSIX install otherwise
gets its first run on a live release. `scripts/TestMsixUpdate.ps1` runs one in
Windows Sandbox instead:

```powershell
scripts\TestMsixUpdate.ps1
```

It builds Release x64, signs the binaries with a test certificate, and packs
two bundles from them: the version in `CassoCore/Version.h` and the next patch
version. The sandbox trusts the certificate, installs the older bundle, sets
`CASSO_UPDATE_FEED` to a feed that offers the newer one, and starts Casso. Check
for updates and choose **Update now**.

The certificate has the real publisher's subject, because Casso and Windows
both compare it. Only the sandbox trusts it. The script deletes it from this
machine's certificate store after exporting it.

The offered bundle is built with `VERSION_PATCH` bumped in `Version.h`, which
the script restores afterward, so the relaunched copy reports the new
version. The feed's CHANGELOG is the tree's, with `[Unreleased]` renamed to
the offered version so that release notes appear in the dialog. The
sandbox discards everything when it closes, so each run starts from a clean
install. Pass `-SkipBuild` to pack the last Release build into both bundles
(the relaunched copy then offers the update again), or `-NoLaunch` to
prepare `artifacts\MsixUpdateTest` without starting the sandbox.

## What the suite is made of

| Layer | What it proves |
|---|---|
| Unit tests | Encoding, addressing modes, arithmetic, flags, assembler, audio, video, disk formats, UI models |
| Machine tests (`MachineTests.dll`) | Cold boot, disk boot, framebuffer hashing, reset semantics, the emulator with no Win32 window |
| Scenario suite (`ScenarioTests.dll`) | What a real guest makes of what we wrote, against material we do not own |
| Dormann functional suite | That whole *programs* behave correctly on the CPU |
| Harte SingleStepTests | That each *instruction* is correct in isolation: what it computes and what it costs |

Dormann and Harte cover what neither does alone. Dormann runs real 6502 code
and catches errors that compound into wrong behavior. Harte catches a single
flag being wrong in a case no sensible program creates, which is exactly
where copy protection lives.

## What a unit test may do

Every test is a unit test unless it runs an emulated machine or truly can't be
one. A unit test may run several real components together, such as a real session,
when it runs in memory on virtual time. It may build a machine and inspect it, or
run 6502 code on a bare CPU.

- No real clock, sleeps, sockets, registry or processes.
- No file I/O, with one exception. A unit test may read, and never write, a disk
  image or ROM that is committed to the repo, or a ROM that
  `scripts/FetchRoms.ps1 -Fixtures` fetches, such as `SSC.rom`.
- 1 second or less in a Debug build.

## Machine tests

A test that runs an emulated machine is a machine test, in `MachineTests.dll`.
The other rules for a unit test apply to it: no window, no real clock, no socket,
and only the fixtures above. Its limit is 10 seconds.

The sources are under `UnitTest/`, beside the unit tests, and
`MachineTests/MachineTests.vcxproj` compiles them from there. Add a new source
with tests to one test project only. `CheckStyle.ps1 -Mode Tree` reports one
that is in none or in two (CS0027). A helper source with no tests can be in
several.

`RunTests.ps1` runs the unit test DLLs and this one and prints one total for
them, and CI does the same. A debugger test under `UnitTest/DebuggerTests/` is in
`DebuggerUnitTest.dll` and has the unit test limit, though it may run a machine.

## The time limits

The limit is 1 second for a unit test and 10 seconds for a machine test, in a
Debug build, measured without load. After a Debug run, `RunTests.ps1` reads each
test's time from the results. Tests that took longer in the shards are run again
alone, in one process. The run fails if a test is over the limit there too, and
both times are printed. A `-Serial` run has no second measurement. If the list is
longer than 100, the run fails without one.

Another job on the machine can also slow the second run. If a test fails the
limit during a merge gate or beside a build, run it again with `-Serial -Filter`.

A filtered run checks only the tests it ran. Release,
AddressSanitizer and scenario runs have no limit, and neither does CI, which
runs `RunTestShards.ps1` directly.

```powershell
.\scripts\RunTests.ps1 -Build -MaxTestSeconds 2   # a different unit test limit
.\scripts\RunTests.ps1 -Build -MaxMachineTestSeconds 20
.\scripts\RunTests.ps1 -Build -NoTimeLimit        # no limit for this run
```

`scripts/SlowUnitTests.txt` lists the tests that are exempt. They are existing
debt: a run prints how many of them took over the limit and doesn't fail. When a
test on the list is shortened, delete its line. Don't add lines. The list came
from a sharded run on 2026-12-22 and includes every test that took half a second
or more in it. The two Dormann runs and one `ModuleFitTests` test were added
because they take over 1 second alone. A line for a test that no longer exists
has no effect.

`RunHarteTests.ps1` turns the limit off, because the full vector set takes
longer.

## The scenario suite

`ScenarioTests.dll` is for what **truly can't be a unit or machine test**:
third-party software as the oracle on fetched disks, real-world images, external
emulators, real hardware, and Win32 file, socket, or firewall code as the subject.
Many of its cases need external inputs -- the stock DOS 3.3 System Master and ProDOS Users
Disk, fetched by the emulator rather than committed -- and they boot real guests to
ask what DOS 3.3, ProDOS, and Applesoft themselves make of the disks and
programs this tool produced. A tokenizer checked against its own detokenizer,
or a disk read back through the writer's own understanding, agrees with
itself perfectly while being wrong; the guest is the oracle that cannot.

They live in a **separate binary** rather than behind a category or filter,
so they structurally cannot run in the other suites by accident: CI runs the
unit test DLLs and `MachineTests.dll` only, and `RunTests.ps1 -Scenario` is the
one deliberate way to run them. A case that cannot reach the master FAILS rather than skipping,
because a guest-visible gate that never started a guest has checked nothing.

**Run them before landing a change to what a guest reads**: anything under
`CassoEmuCore/Devices/Disk/`, the Disk II controller, or the Applesoft
tokenizer. Nothing triggers this suite for you -- not CI, not a task, not the
pre-push hook -- so the rule in
[.github/copilot-instructions.md](../.github/copilot-instructions.md) is the
only thing standing between a disk-layer change and a guest nobody asked.
The disks are fetched on demand by `scripts/FetchStockDisks.ps1`, which
`-Scenario` runs first, so the whole cost is one command and about nine
seconds in Release.

The Pascal cases (`Pascal*Tests.cpp`) boot Apple Pascal 1.0, 1.1, 1.2, and 1.3,
and Apple /// Pascal 1.0, 1.1, and 1.2, and run the programs in
`UnitTest/Fixtures/Debugger/Pascal/`. Each program there is checked in as its
source, and as the listing, the code file, and the expected decompiled text for
each version, so no test runs a compiler. `FetchStockDisks.ps1` downloads the
system disks, and the Wizardry disks that the decompiler is checked with. After
a change to a program's source, rebuild the fixtures with
`scripts/BuildPascalFixtures.ps1`, which compiles them with each version in a
headless Casso. After a change to the decompiler's text, run it with
`-RoundTrip`. It compiles the decompiled text with the version that compiled the
original, compares the p-code, and writes the text that passes to
`<program>.expected.pas`.

The Uthernet II cases (`UthernetSoftwareTests.cpp`) boot third-party network
software, IP65's disk and Contiki's third disk, which
`scripts/FetchNetworkDisks.ps1` fetches from the projects' GitHub releases into
`Disks/Network/` on the same terms. A fake host network in the test is the
other end of each connection, so the cases use no socket and no internet access
once the disks are present, and their waits are on the machine's clock.

Six of these cases spent a long time in the unit suite instead, logging
SKIPPED and returning when the master was absent -- which the runner reports
as a pass. On any machine without the disks they announced success while
checking nothing. That is the shape the separate binary exists to prevent,
and it is why absence here is a failure.

One scenario case doubles as a fixture generator: the Applesoft construct
corpus (`UnitTest/Fixtures/Basic/`) is regenerated only by typing the
committed listing into a booted master, never from the tokenizer's own
output. The circularity guard is spelled out in the inventory beside the
fixture.

## The AddressSanitizer builds

`scripts/RunTests.ps1 -Build -Sanitize` builds x64 with AddressSanitizer
(`/fsanitize=address`) and runs the unit suite against it; add `-Scenario` for
the scenario suite and `-Configuration Release` for the optimized flavor. The
flavor is a build property, `CassoSanitize=Address` in `Directory.Build.props`,
not a solution configuration, and it builds into `x64\DebugAsan\` or
`x64\ReleaseAsan\` so its objects never mix with the plain build's. It builds
the whole solution, because the suite runs `Casso.exe` and `CassoCli.exe`
beside the test DLLs. MeshCreator is left uninstrumented: it runs during the
build, and instrumented it locks the sanitizer runtime while the test projects copy
it into the same folder.

**What it catches.** A read or write of freed memory (use-after-free), and a
read or write past the end of a heap or stack object, as a process abort with
the allocation and free stacks. A disk image freed by `DiskImageStore::Eject`
and then read through a controller attached to it reports
`heap-use-after-free` with the eject on the free stack; without the sanitizer
the same read can pass, because the freed memory has the old image's contents.

**What it misses.** It is not a race detector: two threads updating a plain
`int` can drop an update with no report. It also misses an overflow that
stays within its allocation, such as one past a page-aligned 143,360-byte volume
image, which has no red zone after it.

**Continue-on-error hides a report.** With `ASAN_OPTIONS=continue_on_error=2`
a report prints, vstest reports success and exits 0. The runner removes
`ASAN_OPTIONS` for the test run, restores it afterward, and fails the run on
any `ERROR: AddressSanitizer` line in the output even when vstest exits 0.

**What changes in these builds.** `/RTC` is off in Debug, because it is
incompatible with AddressSanitizer.

**Fixtures.** `RunTests.ps1` runs `scripts/EnsureTestFixtures.ps1` first, which downloads any ROM, disk image or test file the run needs and the checkout lacks. A scenario run needs more than a unit run, and a filtered one fetches the CiderPress, Asimov and network files only when the filter matches a class listed for them in `scripts/TestFixtures.json`. The merge gate runs it once before its test steps. For a scenario run, it also extracts the CiderPress test files with `cp2.exe`, and copies the Sider drive images from `Downloads\Casso\TestDisks\Sider`. Without `cp2.exe`, the tests that read the extracted files fail. Without those images, the Sider install tests fail. The three tests that run the Sider installer take minutes each, so each has `OnDemand_` in its title and runs only when the filter contains `OnDemand`.

**Shard balance.** `RunTestShards.ps1` deals classes to shards longest first by the per-test seconds of the last passing run, saved in `%TEMP%\CassoTestTimes\<Dll>-<Config>.csv`. Without a record it balances by test count. A filtered run does not replace the record.

**Cost and when to run it.** Measured 2026-11-30 on one machine, the unit
suite in 12 shards:

| Step                     | Debug ASan | Release ASan |
|--------------------------|------------|--------------|
| Clean build              | 1:36       | 3:12         |
| Unit suite               | 2:43       | 1:54         |
| Scenario suite (partial) |            | 10+ min      |

The unit suite under Debug ASan is the merge-to-master gate (see
`.github/copilot-instructions.md`). It exercises far more code than the
scenario suite, and at `/Od` every load and store in the source is executed and
checked, where the optimizer can drop a read whose value goes unused. The
scenario suite under ASan spends most of its time in long CassoLink and
Uthernet transfers, which ASan slows to several minutes each.

A test with a time budget gets a larger one under `__SANITIZE_ADDRESS__`,
since a sanitized build runs several times slower.

## The generated cycle reference

`docs/cycle-reference.md` is not written, it is generated: `CycleReference` in
`CassoCore` renders both instruction tables, and `CycleReferenceTests`
regenerates the document in memory and compares it against the committed copy.
Change a cycle count, an addressing mode or a mnemonic and that test goes red,
naming the first differing line and the command that fixes it.

```powershell
.\scripts\UpdateCycleReference.ps1          # regenerate and rewrite docs/
.\scripts\UpdateCycleReference.ps1 -Check   # report staleness, change nothing
```

The test writes its freshly generated copy to `%TEMP%\Casso\cycle-reference.md`
on every run, and the script copies that into `docs/`. Deliberately outside the
repository: a test that wrote the document it then compares against would be
checking its own output against itself, and `RunTests.ps1` fails any run that
touches a tracked file.

What this guard proves is only that the document and the tables agree. Whether
the tables are *right* is the Harte vectors' job, below: they carry the recorded
cycle count, so the numbers the document publishes are the numbers real hardware
produced.

## The Harte vectors

Upstream ([SingleStepTests/65x02](https://github.com/SingleStepTests/65x02))
publishes, per opcode, a set of randomly generated test vectors. Each is one
instruction executed from a completely randomized machine state:

```
name=a9 cc 21   pc=B36A a=43 x=91 y=96 s=AC p=ED   ram=B36A:A9 B36B:CC B36C:21
cycles=2
```

Set the CPU to that exact state, execute one instruction, compare every field
of the result (registers, flags, and touched memory) against the recorded
final state, and compare what the instruction cost against the recorded cycle
count.

The randomness is in the *input*, and the expected output comes from
somewhere other than this codebase. That is what makes these an independent
oracle rather than a restatement of this implementation's assumptions: a
hand-written CPU test encodes its author's belief about the chip and can only
catch disagreements with that belief, so a misreading of the datasheet gets
enshrined rather than caught.

Upstream states its provenance carefully, and so should we: the sets are
produced by "an implementation ... that conforms to all available
documentation, official and third-party; passes all other published test
sets; and has been verified by usage in an emulated machine." That is a very
good oracle for documented behavior and a merely *pretty good* one for
undefined opcodes, where the documentation it conformed to is the same
documentation everyone else is arguing about. See the disputed slots below.

Across a full 10,000-vector file the initial state covers all 256 values of
A, X, Y and S, all 64 reachable status-flag combinations, and ~9,280 distinct
PC values.

### Cycle counts

Upstream ships a per-cycle bus trace with every vector. Casso's packed
fixtures keep its **length** -- the instruction's total cycle cost -- and
discard the individual accesses. That is what makes the suite a timing oracle
as well as a behavioral one, and it is cheap: one byte per vector, 2.0% of the
checked-in set. Keeping the trace itself would cost about 30% more, since an
instruction averages 3.9 cycles and each needs an address, a value and a
direction.

The recorded length is what the instruction actually took *for that vector's
operands*, so every conditional cycle is already in it and none of it is
reconstructed on load: an indexed read that crossed a page, a branch that was
taken, a branch that was taken across a page, the 65C02's extra cycle for
decimal `ADC`/`SBC`. Casso's own count comes from `Cpu::StepOne`, the number
the emulator really bills, rather than from anything the harness computes.

**What they still do not cover.** Only the total is kept, so the suite says
nothing about *which* cycle a given bus access lands on. Sub-instruction
timing -- the ground where a disk read sees rotational position -- belongs to
the Dormann and disk-timing tests.

**Fixture format version.** The header carries one, and the loader refuses
anything else. Version 2 added the cycle byte, so a version 1 file read as
version 2 would put every field after each vector's name one byte out of
place -- which surfaces as several hundred nonsense CPU errors rather than as
the one real complaint. A stale set is now named, with its version, and
pointed at the generator.

### Disputed slots

Three undefined 65C02 opcodes where the upstream corpus and the published
per-opcode tables disagree. Casso follows the tables and the tests carry the
exemption explicitly, in `HarteTestRunner.cpp`:

| Opcode | Casso | Upstream | Why |
|---|---|---|---|
| `$DB` | 1-byte NOP | 2-byte NOP | Klaus Dormann's functional test asserts 1 byte; the whole opcode is skipped |
| `$5C` | 3 bytes, 8 cycles | 3 bytes, 4 cycles | Bruce Clark's "65C02 Opcodes" and the oxyron.de 65C02 matrix both say 8; only the cycle comparison is skipped |
| `$CB` | 1 byte, 1 cycle | 1 byte, 2 cycles | Both references put every one-byte NOP at 1 cycle; $CB is only special on WDC parts, where it is `WAI`; only the cycle comparison is skipped |

Everything else about `$5C` and `$CB` -- registers, flags, memory, and how
many bytes the opcode swallows -- is still compared.

### The undocumented tier

The `6502` set covers every opcode but the twelve JAMs: the legal ones plus
the undocumented ones `Cpu::InitializeUndocumented` installs. Each is checked
against the corpus for final state and cycle count, at the same depth as the
documented set.

It used to hold 153: the legal opcodes plus `$04` and `$CF`. The other 77
`TEST_METHOD`s found no file, skipped, and passed. That is the correct
per-opcode behavior -- upstream publishes all 256 bytes and Casso models a
subset -- but its effect was that the one tier verified only by tests written
against the implementation's own understanding was also the one tier no
external oracle had ever seen. It came out clean: 2,300,000 vectors at full
depth, no disagreement in state or timing.

Which opcodes to fetch is **read out of `CassoCore/Cpu.cpp`** by
`GenerateHarteTests.py`, which parses the `s_kUndocumentedOpcodes` table
rather than keeping a copy of it. A list written down twice is a second list
to get wrong; the two were previously kept in step by a comment
asking the next person to update both. Anything that stops the table being
found is an error, not a warning, because a short list would silently generate
fewer opcodes than Casso implements and the missing ones would go back to
passing on an absent file.

### The unstable opcodes

The result of six undocumented instructions varies among real 6502 chips.
Casso implements one model of each, the one the Harte vectors use:

- **`ANE` (`$8B`) and `LXA` (`$AB`)** OR a constant into A before the AND. On
  real hardware the constant depends on the individual chip, and to some degree
  on its temperature. Casso uses `$EE`, the value in the Harte vectors. The
  result is the same on every chip when the operand is 0 or A is `$FF`;
  with any other operand it depends on the chip. There is no setting for the
  constant.
- **`SHA` (`$93`, `$9F`), `SHX` (`$9E`), `SHY` (`$9C`) and `TAS` (`$9B`)** store
  a register ANDed with the high byte of the unindexed address plus one. When
  indexing crosses a page, the stored byte also replaces the high byte of the
  address written to.

**RDY is not modeled.** On real hardware the four stores vary only when the RDY
line halts the CPU in the middle of the instruction, which removes the AND.
Nothing in an Apple II does that in normal operation. A Commodore 64 does, so a
C64 machine would need it.

## Vector depth: a subset in every unit test run, the full set on request

**A unit test run checks 10 vectors per opcode**, compiled into the test DLL
under `UnitTest/HarteVectorSubset/`. A unit test run doesn't read vector files,
and what it checks doesn't depend on what a machine has cached. The subset is
a smoke test: it catches a broken opcode, a wrong addressing mode or a
dispatch mistake in seconds, on every run.

**The full set is 10,000 vectors per opcode**, about 244 MB for the 6502 and
the 65C02 together. It isn't checked in, and it runs only through
`scripts/RunHarteTests.ps1`.

**The checked-in reduced set, 200 vectors per opcode**, under
`UnitTest/HarteVectors/`, is the source of the subset. Regenerating it doesn't use the
network.

### When to run the full set

Run the full set after any change that could reasonably break it:

- **The CPU cores**: `CassoCore/Cpu.cpp`, `CpuOperations`, `Microcode.h`, the
  opcode tables, `CassoEmuCore/Core/Cpu65C02.cpp`, or anything that changes
  instruction dispatch, flag computation, addressing, decimal mode, cycle
  counts or interrupt timing.
- **The MMU or the memory bus**: anything that changes how a read or a write
  gets to memory, since every vector checks the RAM it touches.
- **Undocumented-opcode behavior**, new or changed.
- **A copy-protection or "this game misbehaves" bug** that might be one flag
  wrong in one corner, which is the case a sample is most likely to miss.
- **Before a release**, as a backstop.

Disk, video, audio, UI and assembler work doesn't touch the CPU, so the subset
is enough.

`ADC` alone spans A (256) × operand (256) × carry (2) × decimal (2) =
**262,144** meaningful combinations, so even 10,000 samples under 4% of it.
Decimal-mode `ADC`/`SBC` flag behavior is the classic hiding place.

### Running the full set

```powershell
.\scripts\RunHarteTests.ps1                  # download, generate, build, run
.\scripts\RunHarteTests.ps1 -SkipGenerate    # run the set already generated
```

The full set is generated into `%LOCALAPPDATA%\Casso\HarteTests\<cpu>\`, which
every checkout on the machine shares, so the 1.7 GB download is once per
machine. The script sets `CASSO_HARTE_DIR` to that folder and runs only the
Harte tests. Without `CASSO_HARTE_DIR`, the opcode tests run the embedded
subset, whatever is cached.

`-Opcode` and `-MaxVectors` write into the same folder. A folder that exists wins over the checked-in set, so after an `-Opcode` run the cache has one opcode and the rest of the suite fails. Delete the folder, or run the full command, before the next full run.

A cached set generated before the cycle counts landed is format version 1 and
is refused: `HarteVectorDepth` names the first stale file and the version it
found. Regenerate it; there is no upgrade path, because the cycle counts were
never in those files to begin with.

### Regenerating the reduced set and the subset

From a full set, with no network:

```powershell
python scripts\ReduceHarteVectors.py `
    --src $env:LOCALAPPDATA\Casso\HarteTests\6502 `
    --out UnitTest\HarteVectors\6502 --cpu 6502 --vectors 200
python scripts\EmbedHarteVectors.py
```

`EmbedHarteVectors.py` writes `UnitTest/HarteVectorSubset/` from the reduced
set. Rerun it rather than editing those files.

### What each run reports

**`HarteVectorDepth` reports which vectors ran, on every run:**

```
Harte 6502: 230 opcodes, 10 vectors each (2300 total, final state and cycle count) -- REDUCED set.
Harte 6502: 230 opcodes, 10000 vectors each (2300000 total, final state and cycle count) -- FULL depth.
```

The numbers are read from the vectors' headers, never hardcoded, so the
message can't drift out of step with the data. The same test **fails** when no
vectors are found, which guards against the old failure mode: for the life of
the suite, CI passed 409 opcode tests without loading a single vector.

### Pinning

`GenerateHarteTests.py` currently fetches from the upstream `main` branch
rather than a pinned commit, so a regeneration could silently pick up changed
data. Checking in the reduced set mitigates this, the bytes are now in git
history and upstream drift shows up as a reviewable diff, but pinning
`BASE_URL` to a commit SHA is still worth doing.

## The Z80 tests

The Z80 has the same two kinds of test as the 6502.

**Vectors.** `HarteZ80Vectors` runs the
[SingleStepTests/z80](https://github.com/SingleStepTests/z80) set. Each vector
is one instruction with every register (including WZ and Q), the memory, the
port values, and the T-states. Every opcode of every prefix group is in the
set, with 10 vectors each in `UnitTest/HarteVectors/z80/z80.bin`, which is
embedded in `UnitTest.dll`. After a change under `CassoCore/Z80`, run the full
set, 1,000 vectors each:

```powershell
.\scripts\RunHarteTests.ps1 -Cpu z80
```

The set is one file rather than one per opcode, since a prefixed opcode has no
single-byte name. `scripts/GenerateZ80Vectors.py` writes both files, and
`--reduced-out` regenerates the embedded one.

**Exercisers.** ZEXDOC and ZEXALL run long series of instructions and compare a
CRC of the results with one from a real Z80, so they catch errors in how
instructions affect each other. ZEXDOC masks the two undocumented flag bits,
and ZEXALL checks them.

```powershell
.\scripts\RunZ80Exercisers.ps1
```

The script downloads the two CP/M programs, runs `Z80ExerciserTests` in
Release, and deletes them. They are GPL, so they are never committed. In any
other scenario run the two tests log that they didn't run, and pass.

## Suite performance

Debug is roughly 5× slower than Release, and the ratio is uniform across every
compute-bound class (5.6×–8.8×) rather than concentrated anywhere. That is the
signature of compiler flags, not a hotspot. Measured contributions:

| cause | share of the gap |
|---|---|
| `/Od` (no inlining) | ~49%, not recoverable; it is what makes Debug steppable |
| `_ITERATOR_DEBUG_LEVEL=2` | 34% |
| `/RTC1` | 22%: **deliberately kept.** It catches local-buffer overruns and uninitialized reads, and the emulator writes through raw memory buffers |

Two fixes already landed: `/JMC` is off in `Directory.Build.props`
(`__CheckForDebuggerJustMyCode` was 24.5% of all Debug samples, the largest
single leaf in the process), and the DOS/ProDOS integration tests now run
until the machine is idle rather than spending a fixed cycle budget that was
16–50× larger than the work required.

When measuring, note that **a worktree and the primary repo do not run the
same amount of work** unless both have the same vector depth available, the
resolver prefers a full set in the cache. Always state which you measured.
