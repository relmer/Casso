# SDCC's 6502 port and its debug information (T1603)

Research only, 2026-12-18. Nothing here is built.

## How widely the port is used

- SDCC's mos6502 port began as Steve Hugg's experimental fork for 8bitworkshop, adapted from the HC08 backend. His write-up: [Retargeting a C Compiler to 6502](https://8bitworkshop.com/docs/posts/2020/retargeting-a-c-compiler-to-6502.html).
- GG Labs worked with the SDCC team to merge it: [SDCC 6502 support](https://gglabs.us/node/2315). SDCC 4.2.0 listed it as a new in-development port: [SDCC 4.2.0 release coverage](https://vitno.org/?p=62621).
- The SDCC user guide lists mos6502 among the ports with restrictions, for example struct return values are unsupported: [Notes on supported processors](https://app.unpkg.com/@nataliapc/mcp-openmsx@1.2.13/files/resources/sdcc/4_Notes_on_supported_Processors.md).
- The searches found nothing about an Apple II target, runtime library or startup code for SDCC. The Apple II C toolchains that turn up are cc65 ([cc65/cc65](https://github.com/cc65/cc65)), vbcc ([vbcc with Apple I and II support](https://applefritter.com/node/34234)) and llvm-mos. An SDCC mos6502 program on the Apple II needs startup and I/O code written by the user.
- The searches found no Apple II projects built with it. A web search that finds nothing is weak evidence, so this is a finding about visibility and does not prove zero use.

## Debug formats

- SDCC's native format is CDB, written when `--debug` is given. The compiler writes an `.adb` file per source file and the linker combines them into a `.cdb` file that sdcdb reads. Format: [CDB file format](https://sourceforge.net/p/sdcc/wiki/CDB%20File%20Format). Guide: [Debugging](https://unpkg.com/@nataliapc/mcp-openmsx@1.2.13/resources/sdcc/5_Debugging.md).
- DWARF in an ELF file exists for some ports, STM8 in the guide, with `--debug --out-fmt-elf` at compile and link. A bug report found invalid DWARF from that path: [SDCC bug 3200](https://sourceforge.net/p/sdcc/bugs/3200/).
- The mos6502 and mos65c02 ports write only CDB. The SDCC 4.6.0 manual limits `--out-fmt-elf` to HC08, S08 and STM8, and nothing in the source of the 6502 port selects the DWARF writer. This is from the manual and the source; no SDCC build was run.

## What reading it would take

Casso reads ELF and DWARF through `CassoCore/Debugger/CDebug` (`DwarfInfoReader`, `DwarfLineProgram`, `DwarfLocation`, `ElfDebugFileBuilder`). That path does not apply to CDB, which is a line-oriented text format. A reader needs:

1. A parser for CDB lines: module (`M:`), function (`F:`), symbol (`S:`), type (`T:`) and linker (`L:`) lines, with the addresses the linker fills in.
2. A mapping from those lines into the structures `DebugFile` has for source lines, functions, globals and types.
3. A translation of CDB storage classes (register, stack, global) into the location forms the C debugging code evaluates, since CDB has no DWARF location expressions.

Rough size: a few hundred lines for the text parser and a few hundred for the mapping, plus tests with a checked-in sample. Locals have fixed addresses by default, since functions are non-reentrant unless the program is built with `--stack-auto`.

## Recommendation

Do not build it now. The owner closed T1603 on 2026-12-24, and SDCC is listed as unsupported. The port is in development and restricted, and has no Apple II runtime, so there is no audience to test against. llvm-mos is covered, and cc65 writes a different debug format. Revisit when either of these happens: an Apple II project publishes SDCC mos6502 builds, or a later SDCC writes DWARF for mos6502, which would reduce support to testing against the existing reader.
