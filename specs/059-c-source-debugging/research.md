# Research: C Source-Level Debugging

## R-001: Which DWARF sections the reader has to handle

- **Decision**: Read `.debug_info`, `.debug_abbrev`, `.debug_str`,
  `.debug_str_offsets`, `.debug_line`, `.debug_line_str`, `.debug_addr`,
  `.debug_loclists`, and `.debug_rnglists`, all DWARF 5, 32-bit format,
  address size 4 in both fixtures (read from each header). Skip `.llvm_sympart` and `.comment`.
- **Rationale**: That is the full list in `bounce.sys.elf` (measured
  2026-12-12 with a throwaway section dump). `.debug_aranges`, `.debug_frame`,
  and `.debug_loc` (DWARF 4) are absent.
- **Alternatives considered**: Supporting DWARF 4 forms and sections as well.
  Rejected: llvm-mos writes DWARF 5 by default, and under the spec anything
  older loads its symbols only.

## R-002: Unwinding without `.debug_frame`

- **Decision**: Unwind the hardware stack with 035's recorded call stack, and
  add the value of RS0 at each JSR to `CallStackFrame`. A caller frame's soft
  stack pointer is the RS0 recorded at the JSR that left it. The innermost
  frame uses the live RS0. Inlined frames come from the DIE tree at each
  frame's call site and share their outer function's RS0. A caller's variable
  in A, X, Y, or an RC register is read from history at the JSR, where every
  location valid across the call has its value; without history at that
  point it reads "not available". Frames from 035's stack walk have no
  recorded RS0, so their soft stack locals read "not available". A tail call
  made with JMP does not add a frame.
- **Fixture**: the demo has no JSR to a C function (its symbol table has
  `main`, `__udivmodhi4`, and `__memset` only), so `calls` tests this.
- **Rationale**: The ELF has no call frame information, so a static unwinder
  would have to simulate each prologue. 035 already records every call from
  history (R-035), which makes the recorded RS0 exact at past points too.
- **Alternatives considered**: Prologue analysis of llvm-mos's code. Rejected:
  it changes with optimization level and SDK version, and breaks on
  `alloca`-style adjustments. Building with `-fasynchronous-unwind-tables`:
  not available for MOS in v23.4.0, and the fixture must build with the brief's
  command.

## R-003: Register numbers in location expressions

- **Decision**: Map DWARF register numbers to A, X, Y, RC0-RC31, RS0-RS15, and
  the 1-bit registers from the table in llvm-mos's `MOSRegisterInfo.td`,
  checked against every register operand in both fixtures. An unmapped number
  makes its piece "not available". Locate RC0 by the `__rc0` symbol in
  `.symtab`, not by assuming $00.
- **Measured in `bounce.sys.elf`** (2026-12-12): `DW_OP_reg0` and `DW_OP_reg1`;
  `DW_OP_regx` with $20000+n, n up to 30, which fits RCn; `DW_OP_regx` and
  `DW_OP_bregx` with $30000 and $30001, which fits RS0 and RS1;
  `DW_OP_bregx` with 257 and 517 followed by `DW_OP_convert` to a 1-bit and
  then a 16-bit unsigned type and `DW_OP_stack_value`, for `hitX` and `hitY`.
  Also `DW_OP_lit` with `DW_OP_stack_value` for constant members, and empty
  `DW_OP_piece` entries. In `main`, `b.x` is at RS0+10, `b.y` has no location,
  `b.dx` is in RC28, and `b.dy` is in RC5.
- **Rationale**: The SDK's linker script places the imaginary registers; the
  brief observed $00-$1F for apple2, and the symbol confirms it per program.
- **Alternatives considered**: Hard-coding $00. Rejected: other llvm-mos
  targets place them elsewhere, and the symbol costs nothing.

## R-004: Frame base

- **Decision**: Evaluate `DW_AT_frame_base` per subprogram, which llvm-mos
  writes as an RS register (RS0, or RS15 when the function needs a frame
  pointer). `DW_OP_fbreg` offsets are relative to it.
- **Rationale**: That is how the fixture's soft stack slots appear in location
  lists (brief: "RS0-relative stack slots").

## R-005: Typed C expressions beside 035's evaluator

- **Decision**: A new parser and evaluator for C expressions, returning typed
  values (`CValue`: type plus bytes plus location). The watch and condition code
  reads text in which a name is a C variable of the loaded program (FR-034);
  035's `DebugExpressionEvaluator` reads any other text. In a C expression a
  bare number is decimal, and `$hhhh` and the `@` registers are accepted as
  primaries (FR-035), so one expression can mix a C variable with a 035
  address. 035's width suffixes (`.b`) are not part of the C grammar.
- **Rationale**: 035's evaluator works in untyped 32-bit integers with
  AppleWin's operators (`$`, `.b`, `@A`); C needs types, promotions, member
  access, and pointer arithmetic. Extending the old one would change the
  meaning of existing expressions.
- **Alternatives considered**: One merged grammar. Rejected: `*` and `.` already
  mean different things in 035 (`*expr` byte, `.b` width).

## R-006: Statement stepping and inline frames

- **Decision**: Add `isStatement` to `DebugLine` and `SourcePosition`, and an
  inline depth to `SourcePosition` that LineTable fills from the DWARF inline
  tree, in the same way it fills macro depth today. `RunStopHook` ends a source
  step only at a position with `isStatement`, and compares inline depth for
  into, over, and out at one address.
- **Rationale**: The 035 clarification already treats a macro like an inlined
  function (step into the body). With the same depth, both use one stepping
  model.

## R-007: Loading an ELF as a program

- **Decision**: `BinaryImageReader` recognizes ELF by its magic, copies each
  `PT_LOAD` segment with a nonzero file size to its physical address, sets the
  PC to `e_entry`, and loads the debug info. Loading an ELF as a debug file
  skips the segments.
- **Rationale**: Clarification 1.

## R-008: cc65 notice

- **Decision**: `DebugFileReader` counts `csym` records (the reader skips them
  today). A count above zero sets `DebugFile::hasCSymbols`. The text is built in
  core and returned with the load reply; the infobar, its "Don't show again"
  button, and the set of paths already shown are UI and user prefs.
- **Rationale**: `bounce.dbg`'s `info` line has `csym=9`. Building the text in
  core puts it in the console and MCP replies with one function.

## R-009: Fixture rebuild script

- **Decision**: `scripts/BuildCFixtures.ps1` downloads `llvm-mos-windows.7z`
  (208 MB) from the v23.4.0 release into
  `%LOCALAPPDATA%\Programs\llvm-mos-sdk-23.4.0`, the folder the other scripts use for
  their tools, checks it against SHA-256
  `1ccfee003fd0cbbe9311b285ebb8c46548f036d3a32ac9cf2881fe46e9cb0a52` (GitHub's
  digest for the asset), extracts it, and builds each program in a temporary
  folder before copying the binary and ELF into
  `UnitTest/Fixtures/Debugger/LlvmMos`. The build adds
  `-ffile-prefix-map=<build folder>=.` and `-ffile-prefix-map=<SDK folder>=llvm-mos-sdk`
  to the brief's command, so the ELF has no machine paths. Extraction uses
  Windows `tar`; the task that writes the script checks that it reads this
  archive, and otherwise the script requires 7-Zip and reports where to get it.
- **Measured**: the ELF from `handoff/` has the build machine's temp folder,
  the 035 worktree, and a scratch SDK path in `.debug_str` and
  `.debug_line_str`, so it cannot be reproduced elsewhere and is not checked
  in. The script's output replaces it.
- **Project rule**: `.github/copilot-instructions.md` allows only
  `FetchRoms.ps1` to fetch a binary. The owner asked for this script, so the
  rule gets an exception for it.
- **Rationale**: Matches the owner's instruction that the SDK is not checked
  in, and a hash mismatch changes no fixture.

## R-010: Where fixtures live

- **Decision**: `UnitTest/Fixtures/Debugger/LlvmMos/` and
  `UnitTest/Fixtures/Debugger/Cc65C/`, beside 035's fixtures. Only scenario
  tests read them. Unit tests build ELF and DWARF bytes in memory with
  `DwarfImageBuilder`, a test-only builder of sections, DIEs, line programs,
  and location lists.
- **Rationale**: `.github/copilot-instructions.md` counts a fixture file as
  file I/O, which a unit test may not do. The source is repo-original and the outputs are built
  from it, so no LICENSE sidecar is needed; the SDK's runtime code linked into
  `bounce.sys` is Apache 2.0 with the LLVM exception, which is noted in a short
  `LICENSE` file anyway.

## R-011: The second fixture program

- **Decision**: `calls.c` and `area.c`, built into `calls.sys`. `calls.c` has
  `main`; a `noinline` function with a struct pointer parameter and locals; a
  `noinline` recursive function with an array local, so each call has soft
  stack slots; an enum, a union, a struct with bit fields, and a function
  pointer, each in a global and a local; a two-dimensional array; and a
  file-scope static `count`. `area.c` has a `noinline` function and a
  file-scope static also called `count`.
- **Rationale**: Covers what the demo cannot: real frames, recursion, a second
  compilation unit, and the remaining C types (FR-060a).
