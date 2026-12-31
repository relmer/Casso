#include "Pch.h"

#include "Cc65/Ld65MapFile.h"
#include "Cc65/Cc65LibraryReader.h"
#include "Cc65/Ld65Evaluator.h"
#include "Cc65/Ld65Program.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::Ld65MapFile
//
////////////////////////////////////////////////////////////////////////////////

Ld65MapFile::Ld65MapFile (Ld65Program & program, Ld65Evaluator & evaluator, const std::string & configPath, bool isVerbose) :
    m_program    (program),
    m_evaluator  (evaluator),
    m_configPath (configPath),
    m_isVerbose  (isVerbose)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::Write
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65MapFile::Write()
{
    std::vector<const Ld65Symbol *>  symbols = m_program.symbols.GetSorted();
    std::vector<Export>              exports;
    std::vector<const Export *>      rows;



    WriteShort();

    for (const Ld65Symbol * symbol : symbols)
    {
        if (symbol->IsDefined())
        {
            exports.push_back ({ symbol, m_evaluator.EvaluateDefinition (symbol->definitions.front()) });
        }
    }

    for (const Export & each : exports)
    {
        rows.push_back (&each);
    }

    WriteTitle   ("\n\nExports list by name:");
    WriteExports (rows);

    //  Not std::sort: exports with equal values are in the order that
    //  results from qsort, as in ld65's file.
    if (!rows.empty())
    {
        qsort (rows.data(), rows.size(), sizeof (rows[0]), CompareValues);
    }

    WriteTitle   ("\n\nExports list by value:");
    WriteExports (rows);
    WriteTitle   ("\n\nImports list:");
    WriteImports (symbols);

    return m_text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::WriteShort
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65MapFile::WriteShort()
{
    m_text.clear();

    WriteTitle ("Modules list:");
    WriteModules();
    WriteTitle ("\n\nSegment list:");
    WriteSegments();

    return m_text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::WriteTitle
//
//  A line of the same length is under the title.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65MapFile::WriteTitle (const char * title)
{
    std::string  text  = title;
    size_t       start = text.find_first_not_of ('\n');



    m_text += text + "\n" + std::string (text.size() - start, '-') + "\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::WriteModules
//
////////////////////////////////////////////////////////////////////////////////

void Ld65MapFile::WriteModules()
{
    for (size_t index : m_program.linkOrder)
    {
        const Ld65Module & module = m_program.modules[index];

        m_text += module.library == nullptr ? module.object->title + ":\n"
                                            : std::format ("{}({}):\n", module.library->path, module.object->title);

        for (const Ld65Section & section : module.sections)
        {
            if (section.size > 0 || m_isVerbose)
            {
                m_text += std::format ("    {:<17} Offs={:06X}  Size={:06X}  Align={:05X}  Fill={:04X}\n", m_program.segments[section.segment].name,
                                       section.offset, section.size, section.source->alignment, section.fill);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::WriteSegments
//
////////////////////////////////////////////////////////////////////////////////

void Ld65MapFile::WriteSegments()
{
    std::vector<const Ld65Segment *>  segments;



    m_text += "Name                   Start     End    Size  Align\n"
              "----------------------------------------------------\n";

    for (const Ld65Segment & segment : m_program.segments)
    {
        if (segment.size > 0 || m_isVerbose)
        {
            segments.push_back (&segment);
        }
    }

    std::ranges::stable_sort (segments, [] (const Ld65Segment * left, const Ld65Segment * right)
    {
        return std::tie (left->address, left->name) < std::tie (right->address, right->name);
    });

    for (const Ld65Segment * segment : segments)
    {
        m_text += std::format ("{:<20}  {:06X}  {:06X}  {:06X}  {:05X}\n", segment->name, segment->address,
                               segment->address + segment->size - (segment->size > 0 ? 1 : 0), segment->size, segment->alignment);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::WriteExports
//
////////////////////////////////////////////////////////////////////////////////

void Ld65MapFile::WriteExports (const std::vector<const Export *> & exports)
{
    constexpr int  kColumns = 2;
    int            column   = 0;



    for (const Export * each : exports)
    {
        const Ld65Definition & definition = each->symbol->definitions.front();
        bool                   isUsed     = !each->symbol->references.empty();

        if (m_isVerbose || isUsed || definition.hasCondes)
        {
            m_text += std::format ("{:<25} {:06X} {}{}{}{}   ", each->symbol->name, (uint32_t) each->value, isUsed ? 'R' : ' ',
                                   definition.isLabel ? 'L' : 'E', GetSizeCode (definition.addressSize), definition.hasCondes ? 'I' : ' ');
            column  = (column + 1) % kColumns;
            m_text += column == 0 ? "\n" : "";
        }
    }

    m_text += "\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::WriteImports
//
//  The last module that uses a symbol is first.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65MapFile::WriteImports (const std::vector<const Ld65Symbol *> & symbols)
{
    std::vector<Ld65Reference>::const_reverse_iterator  reference;



    for (const Ld65Symbol * symbol : symbols)
    {
        if (m_isVerbose || !symbol->references.empty())
        {
            m_text += std::format ("{} ({}):\n", symbol->name, GetTitle (symbol->IsDefined() ? symbol->definitions.front().module : Ld65Program::kLinkerModule));

            for (reference = symbol->references.rbegin(); reference != symbol->references.rend(); ++reference)
            {
                m_text += std::format ("    {:<25}{}\n", GetTitle (reference->module), GetPosition (*reference));
            }
        }
    }

    m_text += "\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::GetTitle
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65MapFile::GetTitle (size_t module) const
{
    return module == Ld65Program::kLinkerModule ? "[linker generated]" : m_program.modules[module].object->title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::GetPosition
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65MapFile::GetPosition (const Ld65Reference & reference) const
{
    std::string  position;
    bool         isFound  = false;



    if (reference.source != nullptr)
    {
        isFound = FindPosition (reference.module, reference.source->definitionLines, position) ||
                  FindPosition (reference.module, reference.source->referenceLines,  position);
    }

    if (!isFound)
    {
        FindPosition (reference.module, reference.lines, position);
    }

    return position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::FindPosition
//
//  " file:line" of the first line that is not in a macro or a C source.
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65MapFile::FindPosition (size_t module, const std::vector<uint32_t> & lines, std::string & position) const
{
    const Cc65Object & object = *m_program.modules[module].object;



    for (uint32_t index : lines)
    {
        const Cc65LineInfo & line = object.lineInfos[index];

        if (line.type == Cc65Format::kLineAssembler && position.empty())
        {
            position = module == Ld65Program::kLinkerModule && !m_configPath.empty() ? m_configPath
                                                                                     : object.GetString (object.files[line.file].name);
            position = std::format (" {}:{}", position, line.line);
        }
    }

    return !position.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::CompareValues
//
////////////////////////////////////////////////////////////////////////////////

int Ld65MapFile::CompareValues (const void * left, const void * right)
{
    int32_t  first      = (*static_cast<const Export * const *> (left))->value;
    int32_t  second     = (*static_cast<const Export * const *> (right))->value;
    int32_t  difference = (int32_t) ((uint32_t) first - (uint32_t) second);



    return difference < 0 ? -1 : (difference > 0 ? 1 : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile::GetSizeCode
//
////////////////////////////////////////////////////////////////////////////////

char Ld65MapFile::GetSizeCode (Byte addressSize)
{
    char  code = '?';



    switch (addressSize)
    {
    case Cc65Format::kAddressZeroPage:  code = 'Z';  break;
    case Cc65Format::kAddressAbsolute:  code = 'A';  break;
    case Cc65Format::kAddressFar:       code = 'F';  break;
    case Cc65Format::kAddressLong:      code = 'L';  break;
    default:                                         break;
    }

    return code;
}
