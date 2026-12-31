#pragma once

#include "Debugger/DebugFile.h"

class CDebugInfo;
class ElfImage;





////////////////////////////////////////////////////////////////////////////////
//
//  ElfDebugFileBuilder
//
//  An llvm-mos ELF as a DebugFile: its .symtab symbols as labels and equates,
//  its DWARF line rows as source lines, and its DWARF as the CDebugInfo. An
//  image without DWARF 5 loads its symbols alone. The notes are the console
//  lines for the load: one for missing DWARF 5, and one that lists the items
//  the DWARF reader skipped.
//
//  Every span is in one segment that starts at $0000, so a span's start is
//  its address. A source file's path is the DWARF line table's, with '/'
//  separators; a relative path is relative to the ELF's folder.
//
////////////////////////////////////////////////////////////////////////////////

class ElfDebugFileBuilder
{
public:
    static HRESULT  Build (std::span<const Byte>       bytes,
                           const std::string         & fileName,
                           DebugFile                 & out,
                           std::vector<std::string>  & notes,
                           std::string               & error);
    static void     Build (const ElfImage            & elf,
                           const std::string         & fileName,
                           DebugFile                 & out,
                           std::vector<std::string>  & notes);

private:
    static constexpr uint32_t  kAddressSpace      = 0x10000;
    static constexpr uint16_t  kSectionUndefined  = 0;
    static constexpr uint16_t  kSectionAbsolute   = 0xfff1;

    static void  AddSymbols (const ElfImage & elf, DebugFile & out);
    static void  AddFiles   (const CDebugInfo & info, DebugFile & out);
    static void  AddLines   (const CDebugInfo & info, DebugFile & out);
};
