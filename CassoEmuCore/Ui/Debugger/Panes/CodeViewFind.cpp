#include "Pch.h"

#include "Ui/Debugger/Panes/CodeViewFind.h"

#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::CodeViewFind
//
////////////////////////////////////////////////////////////////////////////////

CodeViewFind::CodeViewFind (DxuiListView & list, const DisassemblyOptions & options, LinesFn lines, WhereFn where, SelectFn select, SourceFn source, RequestFn request) :
    m_list    (list),
    m_options (options),
    m_lines   (std::move (lines)),
    m_where   (std::move (where)),
    m_select  (std::move (select)),
    m_source  (std::move (source)),
    m_request (std::move (request))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::GetLines
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const CodeViewFind::Lines> CodeViewFind::GetLines() const
{
    std::shared_ptr<const Lines>  lines = m_lines();



    if (lines == nullptr && m_request)
    {
        m_request();
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::PrepareFind
//
////////////////////////////////////////////////////////////////////////////////

void CodeViewFind::PrepareFind()
{
    (void) GetLines();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::ApplyLines
//
//  The search that waited runs over every line, and its count goes to the
//  find box.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViewFind::ApplyLines()
{
    std::shared_ptr<const Lines>  lines;
    PendingSearch                 search;
    DxuiFindResult                result = DxuiFindResult::NotFound;
    int                           index  = 0;
    int                           count  = 0;



    if (!m_pending.has_value())
    {
        return;
    }

    lines = m_lines();

    if (lines == nullptr)
    {
        return;
    }

    search = std::move (*m_pending);
    m_pending.reset();

    result = search.isInView ? RunSelectMatchInView (*lines, search, index, count) : RunSelectMatch (*lines, search, index, count);

    if (m_sink)
    {
        m_sink ((result == DxuiFindResult::NotFound || count == 0) ? std::wstring (L"No results") : std::format (L"{} of {}", index, count));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::TryGetFindStatus
//
////////////////////////////////////////////////////////////////////////////////

bool CodeViewFind::TryGetFindStatus (std::wstring & outStatus) const
{
    if (!m_pending.has_value())
    {
        return false;
    }

    outStatus = L"Searching...";
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::TryCancelFind
//
////////////////////////////////////////////////////////////////////////////////

bool CodeViewFind::TryCancelFind()
{
    if (!m_pending.has_value())
    {
        return false;
    }

    m_pending.reset();

    if (m_sink)
    {
        m_sink (L"Search canceled");
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::FindLines
//
//  Each line's searched columns as the view writes them, with the address's
//  colon and the instruction's symbols as the options choose; a line matches
//  when one of them does.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Word> CodeViewFind::FindLines (const Lines & lines, const DisassemblyOptions & options, const Visible & visible, const SourceFn & source,
                                           const std::wstring & needle, bool matchCase, bool wholeWord, bool isRegex)
{
    bool                 symbols    = options.IsOn (DisassemblyOptions::Option::Symbols);
    bool                 colon      = options.IsOn (DisassemblyOptions::Option::AddressColon);
    bool                 isSource   = options.IsOn (DisassemblyOptions::Option::Source) && source != nullptr;
    std::pair<int, int>  lastSource = { -1, 0 };
    std::vector<Word>    found;
    std::wregex          pattern;



    if (needle.empty())
    {
        return found;
    }

    //  Compiled once for every column of every line. An expression that is
    //  not valid, as one is while it is typed, matches nothing.
    if (isRegex)
    {
        try
        {
            pattern.assign (needle, matchCase ? std::regex::ECMAScript : (std::regex::ECMAScript | std::regex::icase));
        }
        catch (const std::regex_error &)
        {
            return found;
        }
    }

    for (const DebuggerViewSnapshot::CodeLine & line : lines)
    {
        bool  isMatch = false;
        auto  matches = [&] (size_t column, const std::wstring & text)
        {
            return visible[column] && !(isRegex ? DxuiTextFind::FindAll (text, pattern, wholeWord)
                                                : DxuiTextFind::FindAll (text, needle, matchCase, wholeWord, false)).empty();
        };

        isMatch = matches (DisassemblyCells::kAddressColumn,     std::format (L"{:04X}{}", line.address, colon ? L":" : L"")) ||
                  matches (DisassemblyCells::kBytesColumn,       TextEncoding::NarrowToWide (line.bytes))                  ||
                  matches (DisassemblyCells::kLabelColumn,       TextEncoding::NarrowToWide (line.label))                  ||
                  matches (DisassemblyCells::kInstructionColumn, TextEncoding::NarrowToWide (DisassemblyOptions::GetInstructionText (line, symbols)));

        //  A source line is above the first instruction it produced alone,
        //  as the view writes it.
        if (isSource && line.sourceFileId >= 0 && std::make_pair (line.sourceFileId, line.sourceLine) != lastSource)
        {
            std::wstring  text;

            lastSource = { line.sourceFileId, line.sourceLine };
            isMatch    = isMatch || (source (line.sourceFileId, line.sourceLine, text) &&
                                     !(isRegex ? DxuiTextFind::FindAll (text, pattern, wholeWord)
                                               : DxuiTextFind::FindAll (text, needle, matchCase, wholeWord, false)).empty());
        }

        if (isMatch)
        {
            found.push_back (line.address);
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::GetVisible
//
////////////////////////////////////////////////////////////////////////////////

CodeViewFind::Visible CodeViewFind::GetVisible() const
{
    Visible  visible = {};



    for (size_t column = 0; column < visible.size(); column++)
    {
        visible[column] = m_list.IsColumnVisible (column);
    }

    return visible;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::Search
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Word> CodeViewFind::Search (const Lines & lines, const std::wstring & needle, bool matchCase, bool wholeWord, bool isRegex)
{
    return FindLines (lines, m_options, GetVisible(), m_source, needle, matchCase, wholeWord, isRegex);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::GetFindControl
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * CodeViewFind::GetFindControl()
{
    return m_list.GetFindControl();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::GetFindBounds
//
////////////////////////////////////////////////////////////////////////////////

RECT CodeViewFind::GetFindBounds() const
{
    return m_list.GetFindBounds();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::IsFindVisible
//
////////////////////////////////////////////////////////////////////////////////

bool CodeViewFind::IsFindVisible() const
{
    return m_list.IsFindVisible();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::GetSelectionText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CodeViewFind::GetSelectionText() const
{
    return m_list.GetSelectionText();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::SelectMatch
//
//  The match after the selected line, or the one before it, wrapping at the
//  ends of memory.
//
////////////////////////////////////////////////////////////////////////////////

DxuiFindResult CodeViewFind::SelectMatch (const std::wstring & needle, bool matchCase, bool wholeWord, bool isRegex, bool forward, int & outIndex, int & outCount)
{
    std::shared_ptr<const Lines>  lines  = GetLines();
    PendingSearch                 search = { needle, matchCase, wholeWord, isRegex, forward, false };



    m_pending.reset();
    outIndex = 0;
    outCount = 0;

    if (lines == nullptr)
    {
        m_pending = std::move (search);
        return DxuiFindResult::Found;
    }

    return RunSelectMatch (*lines, search, outIndex, outCount);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::RunSelectMatch
//
////////////////////////////////////////////////////////////////////////////////

DxuiFindResult CodeViewFind::RunSelectMatch (const Lines & lines, const PendingSearch & search, int & outIndex, int & outCount)
{
    const std::wstring  & needle    = search.needle;
    bool                  matchCase = search.matchCase;
    bool                  wholeWord = search.wholeWord;
    bool                  isRegex   = search.isRegex;
    bool                  forward   = search.forward;
    std::vector<Word>     found;
    std::optional<Word>   from;
    int                   chosen    = -1;
    DxuiFindResult        result    = DxuiFindResult::NotFound;



    found    = Search (lines, needle, matchCase, wholeWord, isRegex);
    from     = m_where (false);
    m_list.HighlightFindMatches (needle, matchCase, wholeWord, isRegex);
    outIndex = 0;
    outCount = (int) found.size();

    if (found.empty())
    {
        SetMarks (found, -1);
        return result;
    }

    for (int hit = 0; hit < outCount && forward && chosen < 0 && from.has_value(); hit++)
    {
        chosen = (found[(size_t) hit] > *from) ? hit : -1;
    }

    for (int hit = outCount - 1; hit >= 0 && !forward && chosen < 0 && from.has_value(); hit--)
    {
        chosen = (found[(size_t) hit] < *from) ? hit : -1;
    }

    result   = (chosen < 0 && from.has_value()) ? DxuiFindResult::Wrapped : DxuiFindResult::Found;
    chosen   = (chosen >= 0) ? chosen : (forward ? 0 : outCount - 1);
    outIndex = chosen + 1;
    m_select (found[(size_t) chosen]);
    SetMarks (found, chosen);
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::SelectMatchInView
//
//  As the needle is typed: the first match at or after the view's top
//  line, or the first in memory past the last.
//
////////////////////////////////////////////////////////////////////////////////

DxuiFindResult CodeViewFind::SelectMatchInView (const std::wstring & needle, bool matchCase, bool wholeWord, bool isRegex, int & outIndex, int & outCount)
{
    std::shared_ptr<const Lines>  lines  = GetLines();
    PendingSearch                 search = { needle, matchCase, wholeWord, isRegex, true, true };



    m_pending.reset();
    outIndex = 0;
    outCount = 0;

    if (lines == nullptr)
    {
        m_pending = std::move (search);
        return DxuiFindResult::Found;
    }

    return RunSelectMatchInView (*lines, search, outIndex, outCount);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::RunSelectMatchInView
//
////////////////////////////////////////////////////////////////////////////////

DxuiFindResult CodeViewFind::RunSelectMatchInView (const Lines & lines, const PendingSearch & search, int & outIndex, int & outCount)
{
    const std::wstring  & needle    = search.needle;
    bool                  matchCase = search.matchCase;
    bool                  wholeWord = search.wholeWord;
    bool                  isRegex   = search.isRegex;
    std::vector<Word>     found;
    Word                  top       = 0;
    int                   chosen    = 0;



    found    = Search (lines, needle, matchCase, wholeWord, isRegex);
    top      = m_where (true).value_or (0);
    m_list.HighlightFindMatches (needle, matchCase, wholeWord, isRegex);
    outIndex = 0;
    outCount = (int) found.size();

    if (found.empty())
    {
        SetMarks (found, -1);
        return DxuiFindResult::NotFound;
    }

    while (chosen < outCount && found[(size_t) chosen] < top)
    {
        chosen++;
    }

    chosen   = (chosen < outCount) ? chosen : 0;
    outIndex = chosen + 1;
    m_select (found[(size_t) chosen]);
    SetMarks (found, chosen);
    return DxuiFindResult::Found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::SetMarks
//
//  The view scrolls through the address space, so each match is marked down
//  the scrollbar where its address is in it.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViewFind::SetMarks (const std::vector<Word> & found, int chosen)
{
    constexpr float                   kAddresses = 65536.0f;
    std::vector<DxuiScrollbar::Mark>  marks;



    for (size_t hit = 0; hit < found.size(); hit++)
    {
        marks.push_back ({ ((float) found[hit] + 0.5f) / kAddresses, (int) hit == chosen });
    }

    m_list.SetScrollMarks (std::move (marks));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::SetFindScopeToSelection
//
////////////////////////////////////////////////////////////////////////////////

void CodeViewFind::SetFindScopeToSelection()
{
    m_list.SetFindScopeToSelection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::ClearFindScope
//
////////////////////////////////////////////////////////////////////////////////

void CodeViewFind::ClearFindScope()
{
    m_list.ClearFindScope();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::ClearFindHighlights
//
////////////////////////////////////////////////////////////////////////////////

void CodeViewFind::ClearFindHighlights()
{
    m_list.ClearFindHighlights();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViewFind::SetFindColors
//
////////////////////////////////////////////////////////////////////////////////

void CodeViewFind::SetFindColors (uint32_t matchArgb, uint32_t currentArgb)
{
    m_list.SetFindColors (matchArgb, currentArgb);
}
