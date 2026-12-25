#include "Pch.h"

#include "Ca65Diagnostics.h"
#include "Ca65LineInfos.h"
#include "Ca65SubsetBoundary.h"
#include "Cc65/Cc65Object.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::Ca65Diagnostics
//
////////////////////////////////////////////////////////////////////////////////

Ca65Diagnostics::Ca65Diagnostics (const Ca65SourceLines & lines, Ca65LineInfos & lineInfos, WarningMode warningMode, int warningLevel) :
    m_lines        (lines),
    m_lineInfos    (lineInfos),
    m_warningMode  (warningMode),
    m_warningLevel (warningLevel)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::AddError
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Diagnostics::AddError (const Ca65Position & position, const std::string & message)
{
    if (m_isProcessorKnown)
    {
        Append (m_errors, { position, message, DiagnosticKind::SourceError });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::AddWarning
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Diagnostics::AddWarning (const Ca65Position & position, const std::string & message, int level)
{
    int                       lineSet = position.lineSet != kNoLineSet ? position.lineSet : m_lineInfos.GetActiveSet();
    const std::vector<int>  & infos   = m_lineInfos.GetSet (lineSet);
    Entry                     entry   = { position, message, DiagnosticKind::SourceError };



    if (infos.size() > 1)
    {
        entry.position = m_lineInfos.GetPosition (infos.front());
        entry.lineSet  = lineSet;
    }

    AddEntry (entry, level);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::AddWarningWithoutNotes
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Diagnostics::AddWarningWithoutNotes (const Ca65Position & position, const std::string & message, int level)
{
    AddEntry ({ position, message, DiagnosticKind::SourceError }, level);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::AddEntry
//
//  With fatal warnings on, a warning is an error.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Diagnostics::AddEntry (const Entry & entry, int level)
{
    if (level <= m_warningLevel && m_isProcessorKnown && m_warningMode != WarningMode::NoWarn)
    {
        Append (m_warningMode == WarningMode::FatalWarnings ? m_errors : m_warnings, entry);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::AddRefusal
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Diagnostics::AddRefusal (const Ca65Position & position, const Ca65BoundaryRow & row, const std::string & subject)
{
    if (m_isProcessorKnown || row.construct != Ca65Construct::RegisterWidth)
    {
        Append (m_errors, { position, Ca65SubsetBoundary::ComposeRefusal (row, subject), DiagnosticKind::SubsetBoundary });
    }

    m_isProcessorKnown = m_isProcessorKnown && row.construct != Ca65Construct::Processor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::Append
//
//  A line inside .repeat is assembled many times, and one report of it is
//  enough. The set of lines is different for each use of a macro.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Diagnostics::Append (EntryList & list, const Entry & entry)
{
    bool  isNew = list.reported.insert ({ entry.position.line, entry.message, entry.lineSet }).second;



    if (isNew)
    {
        list.entries.push_back (entry);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::IsEarlier
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Diagnostics::IsEarlier (const Entry & left, const Entry & right)
{
    return left.position.line != right.position.line ? left.position.line   < right.position.line
                                                     : left.position.column < right.position.column;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::Convert
//
////////////////////////////////////////////////////////////////////////////////

std::vector<AssemblyError> Ca65Diagnostics::Convert (std::vector<Entry> entries) const
{
    std::vector<AssemblyError>  converted;



    std::stable_sort (entries.begin(), entries.end(), IsEarlier);

    for (const Entry & entry : entries)
    {
        const Ca65SourceLines::Line  & line  = m_lines.Get (entry.position.line);
        AssemblyError                  error = {};

        error.lineNumber = line.number;
        error.file       = line.file;
        error.column     = entry.position.column;
        error.message    = entry.message;
        error.kind       = entry.kind;

        AddNotes (error, entry.lineSet);

        converted.push_back (error);
    }

    return converted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::AddNotes
//
//  The first line of the set is the one the error has. A recursive macro can
//  have a great many lines, so there is a limit.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Diagnostics::AddNotes (AssemblyError & error, int lineSet) const
{
    constexpr size_t    kMaxNotes = 8;
    constexpr uint32_t  kTypeMask = (1u << Cc65Format::kLineDepthShift) - 1;
    size_t              index     = 0;
    size_t              count     = lineSet != kNoLineSet ? m_lineInfos.GetSet (lineSet).size() : 0;



    for (index = 1; index < count && index <= kMaxNotes; index++)
    {
        const Ca65LineInfos::Info    & info = m_lineInfos.GetInfos()[(size_t) m_lineInfos.GetSet (lineSet)[index]];
        const Ca65SourceLines::Line  & line = m_lines.Get (info.line);
        AssemblyNote                   note = { line.number, (int) info.column + 1, line.file, "This line is in the .repeat" };

        if ((info.type & kTypeMask) == Cc65Format::kLineMacro)
        {
            note.message = "This line is in the macro";
        }
        else if ((info.type & kTypeMask) == Cc65Format::kLineMacroArgument)
        {
            note.message = "The macro argument is here";
        }
        else if (info.type == Cc65Format::kLineAssembler)
        {
            note.message = "This line is in the included file";
        }

        error.notes.push_back (std::move (note));
    }

    if (count > kMaxNotes + 1)
    {
        error.notes.push_back ({ error.lineNumber, error.column, error.file, std::format ("The number of lines not printed: {}", count - kMaxNotes - 1) });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::CopyTo
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Diagnostics::CopyTo (AssemblyResult & result) const
{
    result.errors   = Convert (m_errors.entries);
    result.warnings = Convert (m_warnings.entries);
    result.success  = m_errors.entries.empty();
}
