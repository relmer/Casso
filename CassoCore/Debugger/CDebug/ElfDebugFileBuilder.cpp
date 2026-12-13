#include "Pch.h"

#include "Debugger/CDebug/ElfDebugFileBuilder.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/DwarfInfoReader.h"
#include "Debugger/CDebug/ElfImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ElfDebugFileBuilder::Build
//
//  The bytes of an ELF file. Only an image that is not an llvm-mos ELF fails;
//  its debug info, read or not, does not.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ElfDebugFileBuilder::Build (
    std::span<const Byte>       bytes,
    const std::string         & fileName,
    DebugFile                 & out,
    std::vector<std::string>  & notes,
    std::string               & error)
{
    HRESULT   hr = S_OK;
    ElfImage  elf;



    hr = ElfImage::Parse (bytes, elf, error);
    CHR (hr);

    Build (elf, fileName, out, notes);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ElfDebugFileBuilder::Build
//
//  The symbols always load. The DWARF loads when the image has DWARF 5 units;
//  an image with none, or whose .debug_info cannot be read, has symbols only.
//
////////////////////////////////////////////////////////////////////////////////

void ElfDebugFileBuilder::Build (
    const ElfImage            & elf,
    const std::string         & fileName,
    DebugFile                 & out,
    std::vector<std::string>  & notes)
{
    auto               info     = std::make_shared<CDebugInfo>();
    std::string        error;
    HRESULT            hr       = S_OK;
    bool               hasUnits = false;
    std::string        skipped;
    bool               hasRc0   = false;
    const ElfSymbol  * stack    = nullptr;



    out = DebugFile();
    out.segments.push_back ({ .id = 0, .name = "ELF", .start = 0, .size = kAddressSpace });
    AddSymbols (elf, out);

    hr       = DwarfInfoReader::Read (elf, *info, error);
    hasUnits = SUCCEEDED (hr) && !info->units.empty();

    if (!hasUnits)
    {
        notes.push_back (std::format ("{} has no DWARF 5 debug info, so only its symbols are loaded. Build with -g for C debugging.", fileName));
        return;
    }

    hasRc0 = info->registerMap.TrySetRc0FromElf (elf);
    IGNORE_RETURN_VALUE (hasRc0, false);

    stack = elf.FindSymbol ("__stack");

    if (stack != nullptr && stack->value < kAddressSpace)
    {
        info->softStackTop = (Word) stack->value;
    }

    AddFiles (*info, out);
    AddLines (*info, out);

    for (const std::string & item : info->skippedItems)
    {
        skipped += (skipped.empty() ? "" : " ") + item;
    }

    if (!skipped.empty())
    {
        notes.push_back (std::format ("Some debug info in {} isn't supported and was skipped: {}", fileName, skipped));
    }

    out.cDebugInfo = std::move (info);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ElfDebugFileBuilder::AddSymbols
//
//  Functions and objects become labels, and an absolute symbol becomes an
//  equate. Section, file, and undefined symbols, and any past $FFFF, are
//  left out.
//
////////////////////////////////////////////////////////////////////////////////

void ElfDebugFileBuilder::AddSymbols (const ElfImage & elf, DebugFile & out)
{
    for (const ElfSymbol & symbol : elf.GetSymbols())
    {
        DebugSymbol  added;
        bool         isAbsolute = symbol.sectionIndex == kSectionAbsolute;



        if (symbol.name.empty() || symbol.sectionIndex == kSectionUndefined || symbol.value >= kAddressSpace)
        {
            continue;
        }

        if (symbol.kind == ElfSymbolKind::Section || symbol.kind == ElfSymbolKind::File)
        {
            continue;
        }

        added.id    = (int) out.symbols.size();
        added.name  = symbol.name;
        added.value = symbol.value;
        added.type  = isAbsolute ? "equ" : "lab";
        added.size  = symbol.size;
        out.symbols.push_back (std::move (added));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ElfDebugFileBuilder::AddFiles
//
//  One source file per CDebugInfo file, with the same id.
//
////////////////////////////////////////////////////////////////////////////////

void ElfDebugFileBuilder::AddFiles (const CDebugInfo & info, DebugFile & out)
{
    for (size_t i = 0; i < info.files.size(); i++)
    {
        DebugSourceFile  file;



        file.id   = (int) i;
        file.name = info.files[i];
        file.md5  = i < info.fileMd5s.size() ? info.fileMd5s[i] : std::string();
        std::ranges::replace (file.name, '\\', '/');
        out.files.push_back (std::move (file));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ElfDebugFileBuilder::AddLines
//
//  Each row covers the addresses up to the next row of its sequence. Rows of
//  one file, line, and statement flag share a DebugLine, with a span for each
//  row. A row with line 0, which the compiler writes for code with no line of
//  its own, takes the line of the nearest row before it in its sequence, as
//  code that is not a statement start. A row with no file, or past $FFFF, adds
//  nothing.
//
////////////////////////////////////////////////////////////////////////////////

void ElfDebugFileBuilder::AddLines (const CDebugInfo & info, DebugFile & out)
{
    std::map<std::tuple<int, uint32_t, bool>, size_t>  lineOf;
    CLineRow                                           lastLine;



    for (size_t i = 0; i + 1 < info.lines.size(); i++)
    {
        CLineRow                         row  = info.lines[i];
        const CLineRow                 & next = info.lines[i + 1];
        std::tuple<int, uint32_t, bool>  key;
        DebugSpan                        span;



        if (row.isEndSequence)
        {
            lastLine = CLineRow();
            continue;
        }

        if (row.line == 0 && lastLine.line != 0)
        {
            row.file        = lastLine.file;
            row.line        = lastLine.line;
            row.isStatement = false;
        }
        else if (row.line != 0)
        {
            lastLine = row;
        }

        if (row.line == 0 || row.file < 0 || next.address <= row.address || next.address > kAddressSpace)
        {
            continue;
        }

        key = std::make_tuple (row.file, row.line, row.isStatement);

        span.id      = (int) out.spans.size();
        span.segment = 0;
        span.start   = row.address;
        span.size    = next.address - row.address;
        out.spans.push_back (span);

        if (!lineOf.contains (key))
        {
            DebugLine  line;



            line.id          = (int) out.lines.size();
            line.file        = row.file;
            line.line        = (int) row.line;
            line.type        = DebugLineType::External;
            line.isStatement = row.isStatement;
            lineOf[key]      = out.lines.size();
            out.lines.push_back (std::move (line));
        }

        out.lines[lineOf[key]].spans.push_back (span.id);
    }
}
