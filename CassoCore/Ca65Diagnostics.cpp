#include "Pch.h"

#include "Ca65Diagnostics.h"
#include "Ca65SubsetBoundary.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::Ca65Diagnostics
//
////////////////////////////////////////////////////////////////////////////////

Ca65Diagnostics::Ca65Diagnostics (const Ca65SourceLines & lines, WarningMode warningMode) :
    m_lines       (lines),
    m_warningMode (warningMode)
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
//  With fatal warnings on, a warning is an error.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Diagnostics::AddWarning (const Ca65Position & position, const std::string & message)
{
    if (m_warningMode == WarningMode::FatalWarnings)
    {
        AddError (position, message);
    }
    else if (m_warningMode == WarningMode::Warn && m_isProcessorKnown)
    {
        Append (m_warnings, { position, message, DiagnosticKind::SourceError });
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
//  enough.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Diagnostics::Append (std::vector<Entry> & entries, const Entry & entry)
{
    bool  isRepeat = false;



    for (const Entry & existing : entries)
    {
        if (existing.position.line == entry.position.line && existing.message == entry.message)
        {
            isRepeat = true;
            break;
        }
    }

    if (!isRepeat)
    {
        entries.push_back (entry);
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

        converted.push_back (error);
    }

    return converted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics::CopyTo
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Diagnostics::CopyTo (AssemblyResult & result) const
{
    result.errors   = Convert (m_errors);
    result.warnings = Convert (m_warnings);
    result.success  = m_errors.empty();
}
