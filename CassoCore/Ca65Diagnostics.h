#pragma once

#include "AssemblerTypes.h"
#include "Ca65SourceLines.h"





struct Ca65BoundaryRow;
class  Ca65LineInfos;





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
    Ca65Diagnostics (const Ca65SourceLines & lines, Ca65LineInfos & lineInfos, WarningMode warningMode, int warningLevel);

    void  AddError   (const Ca65Position & position, const std::string & message);

    //  A warning is printed when its level is not above the one -W sets. The
    //  levels are ca65's. Level 0 is always printed. In a macro or a .repeat,
    //  the line of the warning is the one that uses the macro, and there is a
    //  note for each line of an expansion. The lines are those of the position,
    //  or the active ones when it has no set of lines.
    void  AddWarning (const Ca65Position & position, const std::string & message, int level);

    //  For a warning at the position alone.
    void  AddWarningWithoutNotes (const Ca65Position & position, const std::string & message, int level);

    //  Reports a construct Casso does not support. `subject` is the text the
    //  source used, such as a segment or symbol name. After an unsupported
    //  processor, only constructs like it are reported, because its
    //  instructions are unknown.
    void  AddRefusal (const Ca65Position & position, const Ca65BoundaryRow & row, const std::string & subject);

    bool  HasErrors   () const { return !m_errors.entries.empty(); }
    bool  HasWarnings () const { return !m_warnings.entries.empty(); }
    void  CopyTo      (AssemblyResult & result) const;

private:
    struct Entry
    {
        Ca65Position    position;
        std::string     message;
        DiagnosticKind  kind    = DiagnosticKind::SourceError;
        int             lineSet = kNoLineSet;                       // for the notes
    };

    //  The entries, and the line, message, and set of lines of each one.
    struct EntryList
    {
        std::vector<Entry>                           entries;
        std::set<std::tuple<int, std::string, int>>  reported;
    };

    static constexpr int  kNoLineSet = -1;

    static void  Append    (EntryList & list, const Entry & entry);
    static bool  IsEarlier (const Entry & left, const Entry & right);

    void                        AddEntry (const Entry & entry, int level);
    std::vector<AssemblyError>  Convert  (std::vector<Entry> entries) const;
    void                        AddNotes (AssemblyError & error, int lineSet) const;

    const Ca65SourceLines  & m_lines;
    Ca65LineInfos          & m_lineInfos;
    WarningMode              m_warningMode;
    int                      m_warningLevel     = 0;
    bool                     m_isProcessorKnown = true;
    EntryList                m_errors;
    EntryList                m_warnings;
};
