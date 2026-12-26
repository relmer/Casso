#pragma once

#include "Pch.h"

class CDebugInfo;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugFile
//
//  A program's debug information in the shape of cc65's debug-info format,
//  version 2: its source files, where their segments were placed, the byte
//  spans each source line produced, and its symbols, modules and scopes.
//
//  IDS ARE THE FILE'S OWN. Records refer to each other by id, and a reader that
//  loaded a file has checked that every id a record names is there. A span is
//  relative to its segment, so the address of its first byte is the segment's
//  start plus the span's.
//
//  A Merlin listing loads into the same shape, with the listing itself as the
//  only source file.
//
////////////////////////////////////////////////////////////////////////////////

struct DebugSourceFile
{
    int          id     = 0;
    std::string  name;              // relative to the debug file, '/' separated
    uint64_t     size   = 0;
    uint64_t     mtime  = 0;        // for cc65; never used to decide a match
    std::string  sha1;              // 40 hex digits, or empty when not recorded
    int          module = -1;
    std::string  md5;               // 32 hex digits from a DWARF line table, or empty

    //  For DebugFileWriter::FormatLinked.
    std::vector<int>  modules;      // every module that includes the file
};

struct DebugSegment
{
    int          id    = 0;
    std::string  name;
    uint32_t     start = 0;
    uint32_t     size  = 0;

    //  For DebugFileWriter::FormatLinked.
    std::string  addressSize;           // "zeropage", "absolute" and so on
    bool         isReadOnly   = false;
    std::string  outputFile;            // empty when the segment is in no file
    uint64_t     outputOffset = 0;
    int          bank         = -1;
};

struct DebugSpan
{
    int                id      = 0;
    int                segment = 0;
    uint32_t           start   = 0;
    uint32_t           size    = 0;
    std::vector<Byte>  bytes;           // what was assembled there, where the file has it: a Merlin listing does
    int                type    = -1;    // for DebugFileWriter::FormatLinked
};

enum class DebugLineType
{
    Asm            = 0,
    External       = 1,
    Macro          = 2,
    MacroParameter = 3,
};

struct DebugLine
{
    int               id          = 0;
    int               file        = 0;
    int               line        = 0;
    DebugLineType     type        = DebugLineType::Asm;
    int               depth       = 0;         // macro nesting, from the record's count
    std::vector<int>  spans;
    bool              isStatement = true;      // false for a C line's code that is not a statement's start
};

struct DebugSymbol
{
    int          id      = 0;
    std::string  name;
    uint32_t     value   = 0;
    int          segment = -1;
    int          scope   = -1;
    std::string  type;                  // "lab" for an address, "equ" for a value
    uint32_t     size    = 0;           // the bytes a label spans, where the file gives it

    //  For DebugFileWriter::FormatLinked. The type of an import is "imp".
    std::string       addressSize;
    int               parent   = -1;    // the symbol a cheap local label is under
    int               exported = -1;    // an import's symbol in the module that defines it
    std::vector<int>  definitionLines;
    std::vector<int>  referenceLines;
};

struct DebugScope
{
    int          id     = 0;
    std::string  name;
    int          module = -1;
    int          parent = -1;

    //  For DebugFileWriter::FormatLinked.
    std::string       type;             // "scope", "struct" and so on, or empty for a module
    uint32_t          size  = 0;
    int               label = -1;       // the symbol with the scope's title
    std::vector<int>  spans;
};

struct DebugModule
{
    int          id      = 0;
    std::string  name;
    int          file    = -1;
    int          library = -1;          // for DebugFileWriter::FormatLinked
};

struct DebugLibrary
{
    int          id = 0;
    std::string  name;
};

//  A C symbol, as the compiler wrote it.
struct DebugCSymbol
{
    int          id     = 0;
    std::string  name;
    int          scope  = -1;
    int          type   = -1;
    std::string  storage;               // "auto", "reg", "static" or "ext"
    int          offset = 0;
    int          symbol = -1;
};

struct DebugFile
{
    int                                major       = 0;
    int                                minor       = 0;
    std::vector<DebugSourceFile>       files;
    std::vector<DebugSegment>          segments;
    std::vector<DebugSpan>             spans;
    std::vector<DebugLine>             lines;
    std::vector<DebugSymbol>           symbols;
    std::vector<DebugScope>            scopes;
    std::vector<DebugModule>           modules;
    bool                               hasCSymbols = false;     // a cc65 file with csym records
    std::shared_ptr<const CDebugInfo>  cDebugInfo;                  // an llvm-mos ELF's DWARF, null for any other file

    //  For DebugFileWriter::FormatLinked.
    std::vector<DebugLibrary>          libraries;
    std::vector<DebugCSymbol>          cSymbols;
    std::vector<std::string>           types;                       // each C type's bytes
};
