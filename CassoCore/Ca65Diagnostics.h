#pragma once

#include "AssemblerTypes.h"
#include "Ca65SourceLines.h"





struct Ca65BoundaryRow;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Diagnostics
//
//  Collects the errors and warnings of one assembly and copies them to the
//  result in source order.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Diagnostics
{
public:
    Ca65Diagnostics (const Ca65SourceLines & lines, WarningMode warningMode);

    void  AddError   (const Ca65Position & position, const std::string & message);
    void  AddWarning (const Ca65Position & position, const std::string & message);

    //  Reports a construct Casso does not support. `subject` is the text the
    //  source used, such as a segment or symbol name. After an unsupported
    //  processor, only constructs like it are reported, because its
    //  instructions are unknown.
    void  AddRefusal (const Ca65Position & position, const Ca65BoundaryRow & row, const std::string & subject);

    bool  HasErrors   () const { return !m_errors.empty(); }
    bool  HasWarnings () const { return !m_warnings.empty(); }
    void  CopyTo      (AssemblyResult & result) const;

private:
    struct Entry
    {
        Ca65Position    position;
        std::string     message;
        DiagnosticKind  kind = DiagnosticKind::SourceError;
    };

    static void  Append    (std::vector<Entry> & entries, const Entry & entry);
    static bool  IsEarlier (const Entry & left, const Entry & right);

    std::vector<AssemblyError>  Convert (std::vector<Entry> entries) const;

    const Ca65SourceLines  & m_lines;
    WarningMode              m_warningMode;
    bool                     m_isProcessorKnown = true;
    std::vector<Entry>       m_errors;
    std::vector<Entry>       m_warnings;
};
