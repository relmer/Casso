# Data Model: cc65 Assembler, Linker, and One-Step Build

## Cc65Object (one module)

| Field | Content |
|---|---|
| title | The object's file title, or the module title inside a library |
| hasDebugInfo | Header flag |
| options | Type and value pairs: author, comment, compiler, time |
| files | Source file title, time, size |
| segments | See Segment |
| imports | Symbol title, address size, line infos |
| exports | Symbol title, flags, address size, constant or expression, size, condes priorities, line infos |
| debugSymbols | As exports, with owner scope and import or export index |
| lineInfos | File index, line, column, type, spans |
| assertions | Expression, action, message, line infos |
| scopes | Parent, lexical level, flags, type, title, size, label, spans |
| spans | Segment index, offset, size |
| strings | The string pool |

## Segment

| Field | Content |
|---|---|
| title | `CODE`, `RODATA`, or any user title |
| flags | Bank and other flags |
| size | Bytes in this module |
| alignment | The largest alignment requested |
| addressSize | Zero page, absolute, far |
| fragments | Literal bytes, an expression of 1 to 4 bytes (signed or unsigned), or a fill count; each with line infos |

## Expression

A tree. Leaf nodes: literal, symbol (import index), section (segment index).
Linker-only leaf nodes: segment, memory area. Unary and binary operators are
those of cc65's encoding.

## Library

Header, modules, and an index of module title, flags, time, offset, size and
exported symbols.

## Linker configuration

- **MemoryArea**: title, start, size, type (`ro`, `rw`), file, define, fill,
  fill value, bank.
- **SegmentPlacement**: title, load area, run area, type (`ro`, `rw`, `bss`,
  `zp`, `overwrite`), align, align_load, start, offset, define, optional,
  fill value.
- **OutputFile**: title, format (`bin`).
- **Features**: condes tables (segment, type, label, count label, order),
  start address.
- **Symbols**: title, type (export, import, weak), value, address size.

## Link result

Placed segments with load and run addresses, the resolved export table,
output files with their bytes, and the data for the map, label and debug
files.

## Validation

- A format version other than the supported one is an error.
- Every index and offset read from a file is checked before use.
- An import with no export, an export defined twice, a segment with no
  placement, and a memory area overflow are errors that list the modules.
