# Data Model: C Source-Level Debugging

All types are in core (`CassoCore/Debugger/CDebug/`), built from bytes, and
reachable from `UnitTest`.

## ElfImage

Parsed from a byte buffer. ELF32, little-endian, `e_machine` 6502 (EM_MOS).

| Field | Meaning |
|-------|---------|
| `entry` | `e_entry` |
| `segments` | `PT_LOAD` entries: physical address, file bytes, memory size |
| `sections` | name to byte span, for the DWARF reader |
| `symbols` | `.symtab` entries: name, value, size, section, function or object |

Validation: wrong magic, class, or machine is an error with a reason. A section
past the end of the buffer is an error.

## CDebugInfo

The C view of one program, built from DWARF. Ids are indexes into its vectors.

- **CompilationUnit**: source file id, directory, producer, address ranges,
  functions, globals, types.
- **CType**: kind (Base, Typedef, Const, Volatile, Pointer, Function, Array,
  Enum, Struct, Union, Unsupported), name, byte size, encoding (signed,
  unsigned, char, bool) for a Base, target type for the wrapper kinds, element
  count per dimension for an Array, enumerators (name, value) for an Enum,
  members (name, type, offset, and bit offset and bit size for a bit field)
  for a Struct or Union. Unsupported has its DWARF tag for the
  "raw bytes" display.
- **CFunction**: name, ranges, frame base expression, parameters, top-level
  block.
- **CBlock**: ranges, variables, child blocks, inlined calls.
- **CInlinedCall**: abstract function, ranges, call file and line, parameters,
  child block. A block, so inlined calls nest.
- **CVariable**: name, type, declaring file and line, location (single
  expression or location list), scope (parameter, local, global, file static).
- **CLocationList**: entries of address range plus expression.
- **CLocationExpression**: the DWARF ops reduced to pieces, each with a size
  and one of: register (A, X, Y, RCn, RSn, or a 1-bit register), absolute
  address, register-relative or frame-base offset, constant, computed value
  (the ops stored for evaluation at the stop, `DW_OP_convert` included), or
  empty. An empty piece, or no entry at the PC, reads "optimized out". An
  unmapped register reads "not available". Only register and memory pieces
  can be written.

## Additions to 035's types

- `DebugLine::isStatement` (bool, default true for cc65 and assembler files).
- `SourcePosition::isStatement` and `SourcePosition::inlineDepth`.
- `DebugFile::hasCSymbols` and `DebugFile::cDebugInfo`
  (`std::shared_ptr<const CDebugInfo>`, null for cc65 and assembler files).
- `CallStackFrame::softStackPointer` (`std::optional<Word>`): RS0 at the JSR,
  set only on recorded frames while llvm-mos debug info is loaded.
- `WatchItem::Kind::C`: a watch read as a C expression.

## CFrame

One call stack entry for C: PC (the call site for an outer frame), function or
inlined call, soft stack pointer when recorded, the history point of its call
for register reads, source file and line, and whether it is inlined. Built by `CFrameUnwinder` from
the recorded call stack and `CDebugInfo`.

## CValue

Result of evaluating a C expression: type, bytes, and where it came from (a
location, for writes, or none for a computed value). Formatting is by type:
signed and unsigned integers, `char` as a character with its code, pointers as
`$hhhh` plus the symbol at that address.

## User prefs

- `Debugger.Cc65NoticeShownPaths`: full paths, set.
- `Debugger.Cc65NoticeHidden`: bool, set by "Don't show again".

## State transitions

Debug info: none, cc65 (with or without C symbols), or llvm-mos. Loading
llvm-mos info turns on the RC and RS register rows and the Soft stack section;
unloading or replacing it turns them off.
