#pragma once

#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Ui/Debugger/DebuggerTextColors.h"
#include "Ui/Debugger/Panes/EventLogRows.h"
#include "Ui/Debugger/Panes/EventLogText.h"
#include "Ui/Debugger/Panes/GraphBuildPace.h"
#include "Ui/Debugger/Panes/ILogCycles.h"
#include "Ui/Debugger/Panes/ILogGroups.h"
#include "Ui/Debugger/Panes/ILogHexRows.h"
#include "Ui/Debugger/Panes/LogGrouper.h"
#include "Ui/Debugger/Panes/LogInstructionText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IEventLogFilter
//
//  A log's column filters, as File Explorer's: a column of a few values is
//  filtered by the values checked, and a column of numbers by a comparison.
//  A number is typed as the column shows it, the time of day included.
//
////////////////////////////////////////////////////////////////////////////////

class IEventLogFilter
{
public:
    enum class Kind { None, Values, Compare, Text };
    enum class Op   { Less, Greater, Equal, Between };

    struct Comparison
    {
        Op        op    = Op::Equal;
        uint64_t  first = 0;
        uint64_t  last  = 0;    // Between's upper bound
    };

    //  Text a cell has to contain, in either case, or with isExcluded can't.
    struct TextMatch
    {
        std::wstring  text;
        bool          isExcluded = false;
    };

    virtual ~IEventLogFilter() = default;

    virtual Kind                       GetFilterKind     (size_t column) const = 0;
    virtual std::vector<std::wstring>  GetFilterValues   (size_t column) const = 0;
    virtual bool                       IsValueChecked    (size_t column, const std::wstring & value) const = 0;
    virtual void                       ToggleValue       (size_t column, const std::wstring & value) = 0;
    virtual void                       SetComparison     (size_t column, const Comparison & comparison) = 0;
    virtual void                       SetTextMatch      (size_t column, const TextMatch & match) = 0;
    virtual void                       ClearFilter       (size_t column) = 0;
    virtual bool                       IsFiltered        (size_t column) const = 0;
    virtual std::optional<uint64_t>    ParseFilterNumber (size_t column, const std::wstring & text) const = 0;

    //  The filters as an options field, `filters=...`, and read back from an
    //  options text; a text without the field leaves no filter.
    virtual std::string                GetFilterText     () const = 0;
    virtual void                       SetFilterText     (const std::string & options) = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogPane
//
//  What the disk log and the input log share: the rows from the
//  machine's deltas, filtered, in position order or sorted by a column, in a
//  virtual list. In position order a row is above the oldest: where history
//  begins, or a note that older rows are being rebuilt, or that scrolling
//  up rebuilds them; when that row comes into view the pane requests the
//  rows before its oldest. While the machine is behind live the rows from
//  its position on are hidden. The selection, its anchor and the keyboard's
//  row, and the row at the top when older rows go in front, stay the same
//  through each change.
//
//  A pane with a grouper has one row for the entries of a group, which opens
//  to them, directly below it whatever is between them in position order. An
//  entry has a separate row when the row it is under isn't in the filters, or
//  with grouping off.
//
//  While the list is at its newest row the pane has at most kMaxRows rows:
//  past that the oldest are dropped down to kRetainedRows, and the machine's
//  thread is sent where the rows start now, so scrolling up rebuilds them from
//  history. While the list is on older rows, the rows scrolling up brought in
//  are not dropped as they arrive: nothing is dropped until the list is back
//  at its newest row or the rows pass kHardMaxRows. Nothing is dropped while a
//  request for older rows is outstanding either, since the machine's thread
//  sends the rows before where the rows started then. A delta that only adds
//  newer rows extends the view with them, so a frame's work is the size of
//  the delta, not of the log; in a sorted view each newer row is put in its
//  place by the sort column's text, which is made once for each row.
//
//  A pane for one kind of event defines its columns, its filter and its
//  event cells, and may look over every row before the filter runs. Its
//  first column is the time and its second the cycle; its label and text
//  columns have the rows that are not events.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

template <typename T>
class EventLogPane : public IEventLogFilter, public ILogHexRows, public ILogGroups, public ILogCycles
{
public:
    using Row       = DebugLogRow<T>;
    using Cells     = std::vector<DxuiListView::Cell>;
    using RequestFn = std::function<void (const DebugLogRequest & request)>;

    //  A column's heading, alignment, starting width (0 to take the room
    //  left, kFit to fit the text NoteFitTexts notes for it), whether it is
    //  visible by default, and its heading's tip.
    struct ColumnSpec
    {
        const wchar_t   * title    = L"";
        DxuiTextHAlign    align    = DxuiTextHAlign::Left;
        int               widthDip = 0;
        bool              isShown  = true;
        const wchar_t   * tip      = L"";
    };

    //  A row of the list by its index in the pane's rows, and whether it is
    //  the first entry of an open group and not the group.
    struct ListedRow
    {
        size_t  index   = 0;
        bool    isEntry = false;

        auto  operator<=> (const ListedRow &) const = default;
    };

    static constexpr int     kTopRow       = -1;
    static constexpr int     kFit          = -1;
    static constexpr size_t  kTimeColumn   = 0;
    static constexpr size_t  kCycleColumn  = 1;
    static constexpr size_t  kMaxRows      = 200000;
    static constexpr size_t  kRetainedRows = 150000;
    static constexpr size_t  kHardMaxRows  = 2 * kMaxRows;
    static constexpr size_t  kMostForLanes = kRetainedRows / 2;

    EventLogPane (DxuiListView * list, RequestFn request) :
        m_list    (list),
        m_request (std::move (request))
    {
    }

    virtual ~EventLogPane() = default;

    EventLogPane             (const EventLogPane &) = delete;
    EventLogPane & operator= (const EventLogPane &) = delete;

    DxuiListView *  GetList () const { return m_list; }

    //  The list's columns, its rows from this pane, a header press that
    //  sorts, and the text the fitted columns must have room for: the rows
    //  come from a provider, so the list never measures them.
    void  Configure()
    {
        std::vector<DxuiListView::Column>  columns;



        for (const ColumnSpec & spec : GetColumnSpecs())
        {
            columns.push_back ({ spec.title, (std::max) (spec.widthDip, 0), spec.widthDip == 0, spec.align, spec.isShown, spec.tip });
            columns.back().elide = DxuiElide::Tail;
        }

        m_list->SetColumns           (std::move (columns));
        m_list->SetRowProvider       (0, [this] (int row, Cells & out) { ProvideRow (row, out); });
        m_list->EnableStickyTail     (true);
        m_list->SetPreciseAutoFit    (true);
        m_list->SetMultiSelect       (true);
        m_list->SetKeyboardColumnNav (true);
        m_list->SetOnSortColumn      ([this] (int column) { SortBy (column); });
        m_list->SetSortIndicator     (m_sortColumn, m_isSortDescending);

        for (const wchar_t * label : { EventLogText::GetUnavailableLabel(), EventLogText::GetResetLabel(), EventLogText::GetPowerCycleLabel() })
        {
            m_list->NoteFitText (GetLabelColumn(), label);
        }

        for (const std::wstring & time : EventLogText::GetTimeFitTexts())
        {
            m_list->NoteFitText (kTimeColumn, time);
        }

        NoteFitTexts();
    }

    //  The pane made visible or hidden: the machine's thread sends its deltas
    //  only while it is visible.
    void  SetShown (bool isShown)
    {
        if (isShown == m_isShown)
        {
            return;
        }

        m_isShown          = isShown;
        m_requestedAt      = UINT64_MAX;
        m_isEarlierPending = false;

        m_request ({ isShown ? DebugLogRequest::Kind::Open : DebugLogRequest::Kind::Close });
    }

    bool  IsShown () const { return m_isShown; }

    uint64_t  GetRevision () const override { return m_revision; }

    void  Apply (const DebugLogDelta<T> & delta)
    {
        bool                   isAtTail  = m_list->IsAtBottom();
        bool                   isCut     = false;
        size_t                 prepended = 0;
        size_t                 dropped   = 0;
        size_t                 count     = 0;
        auto                   moveOn    = [&] (std::optional<size_t> & index)
        {
            index = (index.has_value() && *index + prepended >= dropped && *index + prepended - dropped < count)
                  ? std::optional<size_t> (*index + prepended - dropped) : std::nullopt;
        };
        auto                   moveRowOn = [&] (std::optional<ListedRow> & row)
        {
            std::optional<size_t>  index = row.has_value() ? std::optional<size_t> (row->index) : std::nullopt;



            moveOn (index);
            row = (row.has_value() && index.has_value()) ? std::optional<ListedRow> ({ *index, row->isEntry }) : std::nullopt;
        };



        m_revision++;

        TakeSelection();

        //  Each live keyframe sends a cut at the machine's position, where no
        //  row is yet; only a cut that drops rows changes the view's rows.
        isCut     = delta.cutFrom != DebugLogDelta<T>::kNoCut && !m_rows.GetRows().empty() && m_rows.GetRows().back().position >= delta.cutFrom;
        prepended = m_rows.Apply (delta);

        //  The machine's thread has the request for older rows once it
        //  rebuilds them, sends them, or ends the request with no row to
        //  send.
        m_isEarlierPending = m_isEarlierPending && !delta.isRebuilding && !delta.isReset && !delta.isOlderClosed && prepended == 0;

        dropped   = TrimRows (isAtTail);
        count     = m_rows.GetRows().size();

        if (delta.isReset || isCut || prepended > 0 || dropped > 0)
        {
            m_isFullBuildDue = true;
            ForgetVerdicts (0);
        }

        if (delta.isReset)
        {
            m_selected.clear();
            m_anchor.reset();
            m_keyboardRow.reset();
            m_viewTop.reset();
            m_isTopKept = false;
        }

        std::erase_if (m_selected, [&] (const ListedRow & row) { return row.index + prepended < dropped || row.index + prepended - dropped >= count; });

        for (ListedRow & row : m_selected)
        {
            row.index = row.index + prepended - dropped;
        }

        moveRowOn (m_anchor);
        moveRowOn (m_keyboardRow);

        //  The top row is moved on through every delta since the view was
        //  built, as the selection is, and Refresh scrolls back to it when any
        //  of them put rows in front or dropped rows the list was not following.
        moveOn (m_viewTop);

        m_isTopKept = m_isTopKept || prepended > 0 || (dropped > 0 && !isAtTail);
        m_keepTop   = m_isTopKept ? m_viewTop : std::nullopt;

        m_isDirty = true;
    }

    //  The machine's position while it is behind live, or UINT64_MAX. Only a
    //  row between the last position and this one changes the view, so the
    //  position is moved up to the next row's. A replay moves it forward every
    //  frame, and a long log is then built again only as often as its pace
    //  allows.
    void  SetShownBefore (uint64_t position)
    {
        const std::vector<Row>  & rows   = m_rows.GetRows();
        auto                      next   = std::ranges::lower_bound (rows, position, {}, &Row::position);
        uint64_t                  before = (next != rows.end()) ? next->position : UINT64_MAX;



        if (before == m_shownBefore || (before > m_shownBefore && !m_pace.IsDue (rows.size())))
        {
            return;
        }

        m_shownBefore    = before;
        m_isDirty        = true;
        m_isFullBuildDue = true;
        m_revision++;
    }

    //  The position of the oldest row not listed, since the machine is behind
    //  it, or UINT64_MAX.
    uint64_t  GetShownBefore () const { return m_shownBefore; }

    //  Opens or closes the row of a group, by its place in the list.
    void  OpenGroup (int viewRow, bool isOpen) override
    {
        std::optional<size_t>  index = GetIndexOf (viewRow);



        if (m_grouper == nullptr || !index.has_value())
        {
            return;
        }

        if (isOpen)
        {
            m_openGroups.insert (GetGroupKey (m_grouper->GetFirst (*index)));
        }
        else
        {
            m_openGroups.erase (GetGroupKey (m_grouper->GetFirst (*index)));
        }

        MarkDirty();
    }

    void  SetEveryRowShown (bool isShown) override
    {
        if (isShown != m_isEveryRowShown)
        {
            m_isEveryRowShown = isShown;
            m_openGroups.clear();
            MarkDirty();
        }
    }

    bool  IsEveryRowShown () const override { return m_isEveryRowShown; }
    bool  HasGroups       () const override { return m_grouper != nullptr && m_grouper->HasGroups(); }
    bool  TakeGroupChange () override       { return std::exchange (m_isGroupChanged, false); }

    void  SetMarkedCycles (std::optional<Range> cycles, uint32_t argb) override
    {
        if (cycles != m_markedCycles || argb != m_markArgb)
        {
            m_markedCycles = cycles;
            m_markArgb     = argb;
            UpdateMarkedRows();
        }
    }

    //  The colors of the PC and Instruction columns, read for each row drawn.
    using TextColorsFn = std::function<DebuggerTextColors::Set ()>;
    void  SetTextColors (TextColorsFn colors) { m_textColors = std::move (colors); }

    void  ShowCycles (Range cycles) override
    {
        std::optional<size_t>  found;
        std::optional<size_t>  after;



        for (size_t i = 0; i < m_view.size() && !found.has_value(); i++)
        {
            if (m_view[i] == kTopRow || m_rows.GetRows()[(size_t) m_view[i]].kind != DebugLogRowKind::Event)
            {
                continue;
            }

            found = IsInCycles ((size_t) m_view[i], cycles) ? std::optional<size_t> (i) : std::nullopt;
            after = (!after.has_value() && GetGraphCycle ((size_t) m_view[i]) >= cycles.second) ? std::optional<size_t> (i) : after;
        }

        found = found.has_value() ? found : after;

        if (found.has_value())
        {
            m_list->SetTopRow ((int) *found);
        }
        else if (!m_view.empty())
        {
            m_list->EnsureVisible ((int) m_view.size() - 1);
        }
    }

    //  A filter or the sort changed.
    void  MarkDirty () { m_isDirty = true; m_isFullBuildDue = true; ForgetVerdicts (0); }

    //  The time and the cycle compare; a pane's other columns as it says.
    Kind  GetFilterKind (size_t column) const override
    {
        return (column == kTimeColumn || column == kCycleColumn) ? Kind::Compare : Kind::Text;
    }

    //  The values the column's events show, sorted, with any checked that no
    //  event has now. A log has far more events than a column has values,
    //  so the cells are made once for each filter key, without the row's tips.
    std::vector<std::wstring>  GetFilterValues (size_t column) const override
    {
        std::set<std::wstring>        values;
        std::unordered_set<uint64_t>  keys;
        std::optional<uint64_t>       lastKey;
        Cells                         cells;
        auto                          filter = m_valueFilters.find (column);



        for (const Row & row : m_rows.GetRows())
        {
            std::optional<uint64_t>  key;

            if (row.kind != DebugLogRowKind::Event)
            {
                continue;
            }

            key = IsGroupRow (row) ? std::nullopt : GetFilterKey (row, column);

            if (key.has_value() && (key == lastKey || !keys.insert (*key).second))
            {
                continue;
            }

            lastKey = key;

            //  A group's first entry has a row too, once the group is open.
            for (bool isEntry : { false, true })
            {
                if (isEntry && !IsGroupRow (row))
                {
                    break;
                }

                MakeEventCells (row, cells, isEntry);

                if (column < cells.size() && !cells[column].text.empty())
                {
                    values.insert (GetFilterValue (row, column, cells));
                }
            }
        }

        if (filter != m_valueFilters.end())
        {
            values.insert (filter->second.begin(), filter->second.end());
        }

        return { values.begin(), values.end() };
    }

    bool  IsValueChecked (size_t column, const std::wstring & value) const override
    {
        auto  filter = m_valueFilters.find (column);



        return filter != m_valueFilters.end() && filter->second.contains (value);
    }

    //  Checking a value shows only the checked values' rows; unchecking the
    //  last ends the column's filter.
    void  ToggleValue (size_t column, const std::wstring & value) override
    {
        std::set<std::wstring>  & checked = m_valueFilters[column];



        if (!checked.erase (value))
        {
            checked.insert (value);
        }

        if (checked.empty())
        {
            m_valueFilters.erase (column);
        }

        MarkDirty();
    }

    void  SetComparison (size_t column, const Comparison & comparison) override
    {
        m_compareFilters[column] = comparison;
        MarkDirty();
    }

    void  SetTextMatch (size_t column, const TextMatch & match) override
    {
        m_textFilters[column] = match;
        MarkDirty();
    }

    void  ClearFilter (size_t column) override
    {
        m_textFilters.erase (column);
        m_valueFilters.erase (column);
        m_compareFilters.erase (column);
        MarkDirty();
    }

    bool  IsFiltered (size_t column) const override
    {
        return m_valueFilters.contains (column) || m_compareFilters.contains (column) || m_textFilters.contains (column);
    }

    //  The time of day in milliseconds, from the hours, minutes, seconds and
    //  milliseconds as the column shows them and an AM or PM; any other
    //  column's number, with its commas, or in hex after a $.
    std::optional<uint64_t>  ParseFilterNumber (size_t column, const std::wstring & text) const override
    {
        WCHAR  am[16] = {};
        WCHAR  pm[16] = {};

        if (column != kTimeColumn)
        {
            return ParseCount (text);
        }

        (void) GetLocaleInfoEx (LOCALE_NAME_USER_DEFAULT, LOCALE_S1159, am, (int) std::size (am));
        (void) GetLocaleInfoEx (LOCALE_NAME_USER_DEFAULT, LOCALE_S2359, pm, (int) std::size (pm));

        return ParseTimeOfDay (text, am, pm);
    }

    //  Each column's filter, comma separated: `column:v:value|value` for its
    //  values, `column:c:op:first:last` for its comparison, `column:t:0:text`
    //  or `column:t:1:text` for text it contains or doesn't. The characters
    //  the text separates on are escaped in a value as `%` and two hex digits.
    std::string  GetFilterText () const override
    {
        std::string  text;



        for (const auto & [column, checked] : m_valueFilters)
        {
            text += std::format ("{}{}:v:", text.empty() ? "" : ",", column);

            for (const std::wstring & value : checked)
            {
                text += (value == *checked.begin() ? std::string() : std::string ("|")) + EscapeFilterValue (TextEncoding::WideToUtf8 (value));
            }
        }

        for (const auto & [column, comparison] : m_compareFilters)
        {
            text += std::format ("{}{}:c:{}:{}:{}", text.empty() ? "" : ",", column, (int) comparison.op, comparison.first, comparison.last);
        }

        for (const auto & [column, match] : m_textFilters)
        {
            text += std::format ("{}{}:t:{}:{}", text.empty() ? "" : ",", column, match.isExcluded ? 1 : 0, EscapeFilterValue (TextEncoding::WideToUtf8 (match.text)));
        }

        return "filters=" + text;
    }

    void  SetFilterText (const std::string & options) override
    {
        size_t       at     = options.find ("filters=");
        std::string  text   = (at == std::string::npos) ? std::string() : options.substr (at + 8, options.find (';', at) - (at + 8));
        size_t       start  = 0;



        m_valueFilters.clear();
        m_compareFilters.clear();
        m_textFilters.clear();
        ForgetVerdicts (0);

        while (start < text.size())
        {
            size_t                    end    = std::min (text.find (',', start), text.size());
            std::vector<std::string>  fields = SplitFilterText (text.substr (start, end - start), ':');

            if (fields.size() >= 3 && fields[1] == "v")
            {
                for (const std::string & value : SplitFilterText (fields[2], '|'))
                {
                    m_valueFilters[(size_t) std::strtoull (fields[0].c_str(), nullptr, 10)].insert (TextEncoding::Utf8ToWide (UnescapeFilterValue (value)));
                }
            }
            else if (fields.size() >= 5 && fields[1] == "c")
            {
                m_compareFilters[(size_t) std::strtoull (fields[0].c_str(), nullptr, 10)] =
                    { (Op) std::atoi (fields[2].c_str()), std::strtoull (fields[3].c_str(), nullptr, 10), std::strtoull (fields[4].c_str(), nullptr, 10) };
            }
            else if (fields.size() >= 4 && fields[1] == "t")
            {
                m_textFilters[(size_t) std::strtoull (fields[0].c_str(), nullptr, 10)] = { TextEncoding::Utf8ToWide (UnescapeFilterValue (fields[3])), fields[2] == "1" };
            }

            start = end + 1;
        }

        MarkDirty();
    }

    static std::string  EscapeFilterValue (const std::string & value)
    {
        std::string  escaped;



        for (char ch : value)
        {
            escaped += (ch != '\0' && std::strchr (",|:;=%", ch) != nullptr) ? std::format ("%{:02X}", (unsigned char) ch) : std::string (1, ch);
        }

        return escaped;
    }

    static std::string  UnescapeFilterValue (const std::string & value)
    {
        std::string  text;



        for (size_t i = 0; i < value.size(); i++)
        {
            if (value[i] == '%' && i + 2 < value.size())
            {
                text += (char) std::strtoul (value.substr (i + 1, 2).c_str(), nullptr, 16);
                i    += 2;
            }
            else
            {
                text += value[i];
            }
        }

        return text;
    }

    static std::vector<std::string>  SplitFilterText (const std::string & text, char separator)
    {
        std::vector<std::string>  parts;
        size_t                    start = 0;



        while (start <= text.size())
        {
            size_t  end = std::min (text.find (separator, start), text.size());

            parts.push_back (text.substr (start, end - start));
            start = end + 1;
        }

        return parts;
    }

    //  A count as it is in a cell: with the digit grouping of any locale (a
    //  comma, a period, a space of any width or an apostrophe) and the + of
    //  a Since cell.
    static std::optional<uint64_t>  ParseCount (const std::wstring & text)
    {
        static constexpr std::wstring_view  kGrouping = L", .'+\u00A0\u202F\u2009\u2019\u066C";
        std::wstring  digits;
        bool          isHex  = false;
        uint64_t      value  = 0;



        for (wchar_t ch : text)
        {
            if (ch == L'$' && digits.empty())
            {
                isHex = true;
            }
            else if (kGrouping.find (ch) == std::wstring_view::npos)
            {
                digits += ch;
            }
        }

        if (digits.empty() || digits.find_first_not_of (isHex ? L"0123456789ABCDEFabcdef" : L"0123456789") != std::wstring::npos)
        {
            return std::nullopt;
        }

        for (wchar_t ch : digits)
        {
            value = value * (isHex ? 16 : 10) + (uint64_t) (iswdigit (ch) ? ch - L'0' : (towupper (ch) - L'A' + 10));
        }

        return value;
    }

    //  `am` and `pm` are the locale's markers, where they are not the
    //  letters AM and PM.
    static std::optional<uint64_t>  ParseTimeOfDay (const std::wstring & text, const std::wstring & am = std::wstring(), const std::wstring & pm = std::wstring())
    {
        static constexpr uint64_t  kScales[] = { 3600000, 60000, 1000, 1 };
        std::vector<uint64_t>      parts     = { 0 };
        bool                       isDigit   = false;
        bool                       isPm      = text.find (L"PM") != std::wstring::npos || text.find (L"pm") != std::wstring::npos || (!pm.empty() && text.find (pm) != std::wstring::npos);
        bool                       isAm      = text.find (L"AM") != std::wstring::npos || text.find (L"am") != std::wstring::npos || (!am.empty() && text.find (am) != std::wstring::npos);
        uint64_t                   ms        = 0;



        for (wchar_t ch : text)
        {
            if (iswdigit (ch))
            {
                parts.back() = parts.back() * 10 + (uint64_t) (ch - L'0');
                isDigit      = true;
            }
            else if (isDigit && parts.size() < std::size (kScales))
            {
                parts.push_back (0);
                isDigit = false;
            }
        }

        if (!isDigit && parts.size() > 1)
        {
            parts.pop_back();
        }

        if (parts.size() < 2 || parts[0] > 23)
        {
            return std::nullopt;
        }

        parts[0] = (isPm && parts[0] < 12) ? parts[0] + 12 : (isAm && parts[0] == 12) ? 0 : parts[0];

        for (size_t i = 0; i < parts.size(); i++)
        {
            ms += parts[i] * kScales[i];
        }

        return ms;
    }

    //  The list's rows again, when anything changed since the last call,
    //  with the selection on the same rows.
    void  Refresh() override
    {
        std::vector<int>  rows;
        int               anchor      = -1;
        int               keyboardRow = -1;
        size_t            i           = 0;
        bool              isExtended  = false;



        if (!m_isDirty)
        {
            return;
        }

        m_isDirty = false;

        //  Only newer rows came, at the end of the list in position order:
        //  the view's rows stay where they were, and so does the selection.
        m_isRowInserted = false;

        if (!m_isFullBuildDue && IsInPositionOrder() && m_shownBefore == UINT64_MAX)
        {
            isExtended = ExtendView();
        }

        if (isExtended && !m_isRowInserted)
        {
            m_list->SetVirtualRowCount ((int) m_view.size());
            ExtendMarkedRows();
            m_isSelectionTaken = false;
            return;
        }

        TakeSelection();

        if (m_isRowInserted && !m_list->IsAtBottom() && m_list->GetTopRow() > 0 && !m_keepTop.has_value())
        {
            m_keepTop = m_viewTop;
        }

        //  Only newer rows came to a sorted view: each goes in its place, and
        //  the row at the top stays at the top.
        if (!m_isFullBuildDue && !IsInPositionOrder() && m_shownBefore == UINT64_MAX && ExtendSortedView())
        {
            isExtended = true;
            m_keepTop  = m_keepTop.has_value() ? m_keepTop : m_viewTop;
        }

        if (!isExtended)
        {
            m_pace.Begin();
            BuildView();
            m_pace.End();
        }

        m_isFullBuildDue = false;
        m_list->SetVirtualRowCount ((int) m_view.size());

        for (i = 0; i < m_view.size(); i++)
        {
            std::optional<ListedRow>  listed = GetListedRow ((int) i);

            if (!listed.has_value())
            {
                continue;
            }

            if (std::ranges::binary_search (m_selected, *listed))
            {
                rows.push_back ((int) i);
            }

            anchor      = (m_anchor      == listed) ? (int) i : anchor;
            keyboardRow = (m_keyboardRow == listed) ? (int) i : keyboardRow;
        }

        m_list->RestoreSelectedRows (std::move (rows), anchor, keyboardRow);
        m_isSelectionTaken = false;

        if (m_keepTop.has_value())
        {
            ShowKeptTop();
            m_keepTop.reset();
        }

        m_isTopKept = false;
        UpdateMarkedRows();
    }

    //  In position order, the row above the oldest coming into view requests
    //  the rows before it, once for each oldest row.
    void  FollowScroll()
    {
        bool  isTopShown = IsInPositionOrder() && m_list->IsVisible() && m_list->GetTopRow() == 0;



        if (isTopShown && !m_rows.IsAtStart() && !m_rows.IsRebuilding() && m_rows.GetHeldFrom() != m_requestedAt)
        {
            m_requestedAt      = m_rows.GetHeldFrom();
            m_isEarlierPending = true;
            m_request ({ DebugLogRequest::Kind::Earlier });
        }
    }

    //  The machine's request for the rows before the oldest one, while that one is
    //  after a cycle. Another log's graph makes it, up to kMostForLanes rows.
    void  RequestFrom (uint64_t cycle) override
    {
        bool  isShort = m_rows.GetRows().size() < kMostForLanes && GetFirstCycle().value_or (0) > cycle;



        if (isShort && m_isShown && !m_rows.IsRebuilding() && m_rows.GetHeldFrom() != m_requestedAt)
        {
            m_requestedAt      = m_rows.GetHeldFrom();
            m_isEarlierPending = true;
            m_request ({ DebugLogRequest::Kind::Earlier });
        }
    }

    //  The cycle of the oldest row in a graph, 0 when no older one can be
    //  requested, or none with no rows.
    std::optional<uint64_t>  GetFirstCycle () const override
    {
        const std::vector<Row>  & rows = m_rows.GetRows();



        if (m_rows.IsAtStart())
        {
            return 0;
        }

        for (size_t i = 0; i < rows.size(); i++)
        {
            if (rows[i].kind == DebugLogRowKind::Event)
            {
                return GetGraphCycle (i);
            }
        }

        return std::nullopt;
    }

    //  A header press: sorts by the column, then the other way, then by the
    //  time again.
    void  SortBy (int column)
    {
        if (column != m_sortColumn)
        {
            m_sortColumn       = column;
            m_isSortDescending = false;
        }
        else if (!m_isSortDescending)
        {
            m_isSortDescending = true;
        }
        else
        {
            m_sortColumn       = (int) kTimeColumn;
            m_isSortDescending = false;
        }

        m_list->SetSortIndicator (m_sortColumn, m_isSortDescending);
        m_isDirty        = true;
        m_isFullBuildDue = true;
    }

    int   GetSortColumn     () const { return m_sortColumn; }

    //  The rows are stored in position order, which is their order by time and
    //  then by cycle.
    bool  IsInPositionOrder () const { return m_sortColumn == (int) kTimeColumn && !m_isSortDescending; }
    bool  IsSortDescending  () const { return m_isSortDescending; }

    void  SetColumnShown (size_t column, bool isShown) { m_list->SetColumnVisible (column, isShown); }
    bool  IsColumnShown  (size_t column) const         { return m_list->IsColumnVisible (column); }

    //  The visible columns of the selected rows, or of every row listed, a tab
    //  between cells and a line for each row, with no heading.
    std::wstring  GetText (bool isSelectedOnly) const
    {
        std::wstring  text;
        Cells         cells;
        size_t        i     = 0;
        size_t        c     = 0;
        bool          first = true;



        for (i = 0; i < m_view.size(); i++)
        {
            if (m_view[i] == kTopRow || (isSelectedOnly && !m_list->IsRowSelected ((int) i)))
            {
                continue;
            }

            ProvideRow ((int) i, cells);
            first = true;

            for (c = 0; c < cells.size(); c++)
            {
                if (!m_list->IsColumnVisible (c))
                {
                    continue;
                }

                text += first ? L"" : L"\t";
                text += cells[c].text;
                first = false;
            }

            text += L"\r\n";
        }

        return text;
    }

    //  Which columns are visible, as 1 or 0 each, and the widths the user
    //  dragged, in pixels, 0 for none: "11110 0,0,140,0,0".
    std::string  GetColumnsText() const
    {
        std::string  shown;
        std::string  widths;
        size_t       c      = 0;



        for (c = 0; c < m_list->GetColumnCount(); c++)
        {
            shown  += m_list->IsColumnVisible (c) ? '1' : '0';
            widths += std::format ("{}{}", (c > 0) ? "," : "", m_list->GetColumnOverrideWidthPx (c));
        }

        return shown + " " + widths;
    }

    void  SetColumnsText (const std::string & text)
    {
        size_t       space  = text.find (' ');
        std::string  shown  = text.substr (0, space);
        std::string  widths = (space == std::string::npos) ? std::string() : text.substr (space + 1);
        size_t       c      = 0;
        size_t       start  = 0;
        size_t       comma  = 0;
        int          width  = 0;



        //  A choice saved with another set of columns does not fit this one.
        if (shown.size() != m_list->GetColumnCount())
        {
            return;
        }

        for (c = 0; c < shown.size(); c++)
        {
            m_list->SetColumnVisible (c, shown[c] == '1');
        }

        for (c = 0; c < m_list->GetColumnCount() && start < widths.size(); c++)
        {
            comma = widths.find (',', start);
            width = std::atoi (widths.substr (start, comma - start).c_str());

            if (width > 0)
            {
                m_list->SetColumnOverrideWidthPx (c, width);
            }

            start = (comma == std::string::npos) ? widths.size() : comma + 1;
        }
    }

    Stamp  GetHexStamp() const override { return { m_buildCount, m_rows.GetRows().size(), m_shownBefore }; }

    //  The bytes a hex view under the list displays for a row in the list's
    //  order, and for a group's row, those of its every entry.
    std::vector<Part>  GetHexParts (int viewRow) const override
    {
        std::vector<Part>      parts;
        std::optional<size_t>  index = GetIndexOf (viewRow);
        size_t                 at    = 0;



        if (!index.has_value())
        {
            return parts;
        }

        if (IsFirstEntryRow (viewRow) || !IsGroupRow (m_rows.GetRows()[*index]))
        {
            return { FindHexPart (*index) };
        }

        for (at = *index; at != Grouper::kNone; at = m_grouper->GetNext (at))
        {
            parts.push_back (FindHexPart (at));
        }

        return parts;
    }

    bool  IsUnderRow (int viewRow, int groupRow) const override
    {
        std::optional<size_t>  index = GetIndexOf (viewRow);
        std::optional<size_t>  first = GetIndexOf (groupRow);



        return viewRow != groupRow && index.has_value() && first.has_value() && !IsFirstEntryRow (groupRow) && GetGroupFirst (*index) == *first;
    }

    //  Those of the newest row before the machine's position that has any and
    //  that the filters let through.
    Part  GetNewestPart() const override
    {
        const std::vector<Row>  & rows = m_rows.GetRows();



        for (size_t i = rows.size(); i > 0; i--)
        {
            if (rows[i - 1].position < m_shownBefore && rows[i - 1].data != nullptr && HasHexBytes (rows[i - 1]) && IsLetThrough (GetListedIndex (i - 1)))
            {
                return { rows[i - 1].data, FindHexBlocks (i - 1) };
            }
        }

        return {};
    }

    //  Whether the filters let the pane's row at `index` through.
    bool  IsLetThrough (size_t index) const { return PassesFilters (m_rows.GetRows()[index], index); }

    const Row &  GetViewRow (int viewRow) const { return m_rows.GetRows()[(size_t) m_view[(size_t) viewRow]]; }

    //  The bytes the row in the list's order has, as a sector's; null for
    //  none.
    std::shared_ptr<const std::vector<Byte>>  GetRowData (int viewRow) const
    {
        if (viewRow < 0 || (size_t) viewRow >= m_view.size() || m_view[(size_t) viewRow] == kTopRow)
        {
            return nullptr;
        }

        return HasHexBytes (GetViewRow (viewRow)) ? GetViewRow (viewRow).data : nullptr;
    }

    //  The rows behind the list, in the list's order: indices into the
    //  pane's rows, kTopRow for the row above the oldest. An open group's index
    //  is there twice, for its row and then for its first entry.
    const std::vector<int>  & GetView         () const { return m_view; }
    bool                      IsFirstEntryRow (int viewRow) const { return viewRow > 0 && (size_t) viewRow < m_view.size() && m_view[(size_t) viewRow] == m_view[(size_t) viewRow - 1]; }

    //  The row of the list that a row of the pane is in, or -1: for the first
    //  entry of an open group, the entry's and not the group's.
    int  FindViewRow (size_t index) const
    {
        std::vector<int>::const_reverse_iterator  found = std::ranges::find (m_view.rbegin(), m_view.rend(), (int) index);



        return (found != m_view.rend()) ? (int) std::distance (found, m_view.rend()) - 1 : -1;
    }

    const EventLogRows<T>   & GetRows       () const { return m_rows; }
    size_t                    GetBuildCount () const { return m_buildCount; }

    void  ProvideRow (int viewRow, Cells & out) const
    {
        if (viewRow < 0 || (size_t) viewRow >= m_view.size())
        {
            out.assign (GetSpecs().size(), DxuiListView::Cell());
            return;
        }

        MakeRowCells (m_view[(size_t) viewRow], out, IsFirstEntryRow (viewRow));

        if (m_textColors && GetInstructionColumns().has_value())
        {
            LogInstructionText::ColorCells (out[GetInstructionColumns()->first], out[GetInstructionColumns()->second], m_textColors());
        }
    }

    //  The cells of the row at `index` in the pane's rows, or of the row
    //  above the oldest for kTopRow. With isEntry, a group's first entry alone.
    void  MakeRowCells (int index, Cells & out, bool isEntry = false) const
    {
        const ColumnSpecs  & specs = GetSpecs();
        const Row          * row   = nullptr;



        out.assign (specs.size(), DxuiListView::Cell());

        if (index == kTopRow)
        {
            out[GetTextColumn()].text = m_rows.IsRebuilding() ? EventLogText::GetRebuildingText()
                                      : m_rows.IsAtStart()    ? EventLogText::GetStartText()
                                                              : EventLogText::GetEarlierText();
            out[GetTextColumn()].dim  = true;
            return;
        }

        row = &m_rows.GetRows()[(size_t) index];

        if (row->kind == DebugLogRowKind::Event)
        {
            MakeEventCells (*row, out, isEntry);
            SetRowTips     (index, out);
            return;
        }

        out[kTimeColumn].text  = EventLogText::FormatTime (row->wallTime);
        out[kCycleColumn].text = (row->cycle != 0) ? EventLogText::FormatCycle (row->cycle) : std::wstring();

        switch (row->kind)
        {
            case DebugLogRowKind::Event:
                break;

            case DebugLogRowKind::Unavailable:
                SetMarkCells (out, EventLogText::GetUnavailableLabel(), EventLogText::GetUnavailableText());
                break;

            case DebugLogRowKind::Reset:
                SetMarkCells (out, EventLogText::GetResetLabel(), L"");
                break;

            case DebugLogRowKind::PowerCycle:
                SetMarkCells (out, EventLogText::GetPowerCycleLabel(), L"");
                break;
        }
    }

    //  An event row's cells before the row's tip is added to them.
    void  MakeEventCells (const Row & row, Cells & out, bool isEntry = false) const
    {
        out.assign (GetSpecs().size(), DxuiListView::Cell());

        out[kTimeColumn].text  = EventLogText::FormatTime  (row.wallTime);
        out[kCycleColumn].text = EventLogText::FormatCycle (row.cycle);

        MakeCells (row, out);

        if (m_grouper != nullptr)
        {
            AddGroupCells (row, out, isEntry);
        }
        else if (isEntry)
        {
            ClearGroupCells (out);
        }
    }

    //  Every cell of an event's row has the row's tip: the event and its
    //  detail, its cycle and the cycles since the event before it, and the
    //  row's other columns, ahead of any tip the cell has.
    void  SetRowTips (int index, Cells & out) const
    {
        const ColumnSpecs  & specs    = GetSpecs();
        const Row          & row      = m_rows.GetRows()[(size_t) index];
        const Row          * previous = nullptr;
        std::wstring         tip;
        std::wstring         missing  = GetMissingText (row);



        for (int i = index - 1; i >= 0 && previous == nullptr; i--)
        {
            previous = (m_rows.GetRows()[(size_t) i].kind == DebugLogRowKind::Event) ? &m_rows.GetRows()[(size_t) i] : nullptr;
        }

        tip = out[GetLabelColumn()].text;

        if (GetTextColumn() != GetLabelColumn() && !out[GetTextColumn()].text.empty())
        {
            tip += (tip.empty() ? L"" : L": ") + out[GetTextColumn()].text;
        }

        tip += L"\nCycle " + EventLogText::FormatCycle (row.cycle);

        if (previous != nullptr && row.cycle >= previous->cycle)
        {
            tip += L", " + EventLogText::FormatCycle (row.cycle - previous->cycle) + L" cycles after the event before it";
        }

        for (size_t c = 0; c < specs.size() && c < out.size(); c++)
        {
            if (c != kCycleColumn && c != GetLabelColumn() && c != GetTextColumn() && !out[c].text.empty())
            {
                tip += L"\n" + std::wstring (specs[c].title) + L": " + out[c].text;
            }
        }

        if (!missing.empty())
        {
            tip += L"\n" + missing;
        }

        for (DxuiListView::Cell & cell : out)
        {
            cell.tip = cell.tip.empty() ? tip : tip + L"\n\n" + cell.tip;
        }
    }

protected:
    //  The filters of a column and those after it, saved before that column
    //  was added, move one column on.
    void  MoveFiltersForNewColumn (size_t column)
    {
        std::map<size_t, std::set<std::wstring>>  values;
        std::map<size_t, Comparison>              comparisons;
        std::map<size_t, TextMatch>               matches;



        for (auto & [at, checked] : m_valueFilters)
        {
            values[(at >= column) ? at + 1 : at] = std::move (checked);
        }

        for (const auto & [at, comparison] : m_compareFilters)
        {
            comparisons[(at >= column) ? at + 1 : at] = comparison;
        }

        for (const auto & [at, match] : m_textFilters)
        {
            matches[(at >= column) ? at + 1 : at] = match;
        }

        m_valueFilters   = std::move (values);
        m_compareFilters = std::move (comparisons);
        m_textFilters    = std::move (matches);
        ForgetVerdicts (0);
        MarkDirty();
    }

    using ColumnSpecs = std::vector<ColumnSpec>;
    using Grouper     = LogGrouper<T>;

    //  Which rows are one thing. With none, each entry has a row.
    void             SetGrouper     (std::unique_ptr<Grouper> grouper) { m_grouper = std::move (grouper); }
    const Grouper *  GetGrouper     () const                           { return m_grouper.get(); }

    //  The row in the list that a row is under, or the row itself.
    size_t           GetListedIndex (size_t index) const               { return IsUnderClosedRow (index) ? m_grouper->GetFirst (index) : index; }

    //  A line for a row's tip about what the events of this log lack, or
    //  none.
    virtual std::wstring  GetMissingText (const Row & row) const { (void) row; return std::wstring(); }

    virtual ColumnSpecs  GetColumnSpecs () const = 0;

    //  Notes every text a fitted column can have, when that is a fixed set,
    //  with the list's NoteFitText.
    virtual void         NoteFitTexts   () {}

    //  The last entry that a row in the list is for.
    virtual size_t  GetLastEntry    (size_t index) const { return IsClosedGroup (index) ? m_grouper->GetLast (index) : index; }

    //  Whether a row is one for several entries, and isn't open.
    bool            IsClosedGroup   (size_t index) const { return m_grouper != nullptr && !m_isEveryRowShown && m_grouper->IsFirst (index) && !m_openGroups.contains (GetGroupKey (index)); }

    //  The first and last rows of the group a row is in, whether that group is
    //  open, and whether any is. The grouper's, unless a pane has other groups.
    virtual size_t  GetGroupFirst   (size_t index) const { return (m_grouper != nullptr && !m_isEveryRowShown) ? m_grouper->GetFirst (index) : index; }
    virtual size_t  GetGroupLast    (size_t first) const { return (m_grouper != nullptr && !m_isEveryRowShown) ? m_grouper->GetLast (first) : first; }
    virtual bool    IsGroupOpen     (size_t first) const { return m_openGroups.contains (GetGroupKey (first)); }
    virtual bool    HasOpenGroups   () const { return !m_openGroups.empty(); }

    //  Looks over the rows from `from` on before the filter runs on them,
    //  the rows before it looked over already. GetSettledCount is the count of
    //  the first `count` rows whose filtering no newer row can change.
    virtual void    PrepareView     (const std::vector<Row> & rows, size_t from) { (void) rows; (void) from; }
    virtual size_t  GetSettledCount (const std::vector<Row> & rows, size_t count) const { (void) rows; return count; }
    virtual bool    Matches         (const Row & row, size_t index) const = 0;

    //  Whether a row's data is bytes for the hex view and not text, and the
    //  bytes for a row, which can be another row's.
    virtual bool    HasHexBytes     (const Row & row) const { (void) row; return true; }
    virtual Bytes   FindHexBytes    (size_t index) const { return m_rows.GetRows()[index].data; }

    //  What the blocks or sectors of a row's bytes are on their disk, if known.
    std::vector<LogBlock>  FindHexBlocks (size_t index) const { return (m_grouper != nullptr) ? m_grouper->GetBlocks (m_rows.GetRows(), index) : std::vector<LogBlock>(); }
    Part                   FindHexPart   (size_t index) const { return { FindHexBytes (index), FindHexBlocks (index) }; }

    virtual void    MakeCells       (const Row & row, Cells & out) const = 0;

    //  Takes the group's text out of the cells of its first entry, for a pane
    //  whose groups aren't the grouper's.
    virtual void    ClearGroupCells (Cells & out) const { (void) out; }
    virtual size_t  GetLabelColumn  () const = 0;
    virtual size_t  GetTextColumn   () const = 0;

    //  The columns of the PC and of the instruction there, for a pane with
    //  them.
    virtual std::optional<std::pair<size_t, size_t>>  GetInstructionColumns () const { return std::nullopt; }

    //  The value a column's filter has for a row: the cell's text, unless it
    //  has a number in it that would make a value of each row.
    virtual std::wstring  GetFilterValue (const Row & row, size_t column, const Cells & cells) const { (void) row; return cells[column].text; }

    //  A number for the event fields a value column's text is made from, so
    //  events with the same key have the same text. None makes the text of
    //  every event.
    virtual std::optional<uint64_t>  GetFilterKey (const Row & row, size_t column) const { (void) row; (void) column; return std::nullopt; }

    //  The number a row sorts by in a column of numbers, or none to sort it
    //  by its text: "1,300" does not come before "300".
    virtual std::optional<uint64_t>  GetSortNumber (const Row & row, size_t index, size_t column) const { (void) row; (void) index; (void) column; return std::nullopt; }

private:
    using GroupKey = std::pair<uint64_t, size_t>;

    //  A row's cycle in a log's graph.
    uint64_t  GetGraphCycle (size_t index) const { return m_rows.GetRows()[index].event.cycle; }

    bool  IsInCycles (size_t index, const Range & cycles) const
    {
        return m_rows.GetRows()[index].kind == DebugLogRowKind::Event && GetGraphCycle (index) < cycles.second && GetGraphCycle (GetLastEntry (index)) >= cycles.first;
    }

    //  The ranges of the list's rows in the marked cycles. A row between two
    //  of them that isn't an entry, such as a reset's, is in their range. With no
    //  entry in the cycles, the mark is where one would be in the list, unless it
    //  is sorted.
    void  UpdateMarkedRows()
    {
        DxuiListView::RowRanges  ranges;
        bool                     isJoined = false;



        m_isMarkClosed = m_markedCycles.has_value() && !m_rows.GetRows().empty() && GetGraphCycle (m_rows.GetRows().size() - 1) >= m_markedCycles->second;

        for (size_t i = 0; m_markedCycles.has_value() && i < m_view.size(); i++)
        {
            bool  isEntry = m_view[i] != kTopRow && m_rows.GetRows()[(size_t) m_view[i]].kind == DebugLogRowKind::Event;

            if (!isEntry)
            {
                continue;
            }

            if (!IsInCycles ((size_t) m_view[i], *m_markedCycles))
            {
                isJoined = false;
                continue;
            }

            if (!isJoined)
            {
                ranges.push_back ({ (int) i, (int) i });
            }

            ranges.back().second = (int) i + 1;
            isJoined             = true;
        }

        if (ranges.empty() && m_markedCycles.has_value() && IsInPositionOrder() && !m_view.empty())
        {
            int  place = (int) FindRowAfter (m_markedCycles->second);

            ranges.push_back ({ place, place });
        }

        m_list->SetMarkedRows (std::move (ranges), m_markArgb);
    }

    //  The first of the list's rows that is an entry at or after a cycle, or the
    //  number of rows.
    size_t  FindRowAfter (uint64_t cycle) const
    {
        for (size_t i = 0; i < m_view.size(); i++)
        {
            if (m_view[i] != kTopRow && m_rows.GetRows()[(size_t) m_view[i]].kind == DebugLogRowKind::Event && GetGraphCycle ((size_t) m_view[i]) >= cycle)
            {
                return i;
            }
        }

        return m_view.size();
    }

    //  After newer rows were added at the end of the list. Once there is an
    //  entry past the marked cycles, none of them can be in the range.
    void  ExtendMarkedRows()
    {
        if (!m_markedCycles.has_value())
        {
            return;
        }

        if (m_isMarkClosed)
        {
            m_list->SetMarkedRows (m_list->GetMarkedRows(), m_markArgb);
            return;
        }

        UpdateMarkedRows();
    }

    const ColumnSpecs &  GetSpecs() const
    {
        if (m_specs.empty())
        {
            m_specs = GetColumnSpecs();
        }

        return m_specs;
    }

    //  A group by its first row's position, and that row's place among the
    //  rows at the same position, which stay the same as older rows go in
    //  front.
    GroupKey  GetGroupKey (size_t first) const
    {
        const std::vector<Row>  & rows  = m_rows.GetRows();
        size_t                    place = 0;



        while (first > place && rows[first - place - 1].position == rows[first].position)
        {
            place++;
        }

        return { rows[first].position, place };
    }

    //  The grouper's cells, with the arrow of a row that opens in the text
    //  column. The entry the row begins with is in that cell's tip.
    void  AddGroupCells (const Row & row, Cells & out, bool isEntry) const
    {
        using Twisty = DxuiListView::Cell::Twisty;

        const std::vector<Row>  & rows  = m_rows.GetRows();
        size_t                    index = 0;
        DxuiListView::Cell      & cell  = out[GetTextColumn()];
        std::wstring              entry;



        if (rows.empty() || &row < rows.data() || &row >= rows.data() + rows.size())
        {
            return;
        }

        index = (size_t) (&row - rows.data());

        m_grouper->AddRowCells (rows, index, out);

        if (m_isEveryRowShown)
        {
            return;
        }

        if (isEntry)
        {
            cell.treeDepth = 1;
            return;
        }

        cell.treeDepth = !m_grouper->CanOpen() ? -1 : m_grouper->IsFirst (index) ? 0 : 1;

        if (m_grouper->IsFirst (index) && m_grouper->GetCount (index) > 1)
        {
            entry = cell.text;

            m_grouper->AddGroupCells (rows, index, out);

            if (!m_grouper->CanOpen())
            {
                return;
            }

            cell.twisty = m_openGroups.contains (GetGroupKey (index)) ? Twisty::Expanded : Twisty::Collapsed;
            cell.tip    = std::format (L"{} entries, the first: {}{}{}", m_grouper->GetCount (index), entry, cell.tip.empty() ? L"" : L"\n", cell.tip);
        }
    }

    //  Whether a row has the text of its group, which its event alone doesn't
    //  have.
    bool  IsGroupRow (const Row & row) const
    {
        size_t  index = (size_t) (&row - m_rows.GetRows().data());



        return m_grouper != nullptr && !m_isEveryRowShown && m_grouper->IsFirst (index) && m_grouper->GetCount (index) > 1;
    }

    //  Whether the row is under a row in the list that isn't open.
    bool  IsUnderClosedRow (size_t index) const
    {
        size_t  first = GetGroupFirst (index);



        return first != index && !IsGroupOpen (first) && PassesFilters (m_rows.GetRows()[first], first);
    }

    //  The open row in the list that a row is listed under, or none for a row
    //  that is under no other.
    std::optional<size_t>  FindOpenRow (size_t index) const
    {
        size_t  first = GetGroupFirst (index);



        return (first != index && IsGroupOpen (first) && PassesFilters (m_rows.GetRows()[first], first)) ? std::optional<size_t> (first) : std::nullopt;
    }

    //  Whether a group's row is open and its first entry is let through by the
    //  column filters, with that entry's text and not the group's.
    bool  IsFirstEntryShown (size_t first) const
    {
        Cells  cells;



        if (!HasOpenGroups() || GetGroupFirst (first) != first || GetGroupLast (first) == first || !IsGroupOpen (first))
        {
            return false;
        }

        if (HasColumnFilters())
        {
            MakeRowCells ((int) first, cells, true);
        }

        return !HasColumnFilters() || PassesColumnFilters (first, cells);
    }

    //  The entries of the open rows added below them, each in position order,
    //  the group's first one first. The view has the rows that are under no
    //  other, in any order, and `opened` the entries by the row they are under.
    void  AddOpenedRows (const std::unordered_map<size_t, std::vector<int>> & opened)
    {
        std::vector<int>  view;



        if (!HasOpenGroups())
        {
            return;
        }

        view.reserve (m_view.size());

        for (int index : m_view)
        {
            auto  found = (index == kTopRow) ? opened.end() : opened.find ((size_t) index);

            view.push_back (index);

            if (index != kTopRow && IsFirstEntryShown ((size_t) index))
            {
                view.push_back (index);
            }

            if (found != opened.end())
            {
                view.insert (view.end(), found->second.begin(), found->second.end());
            }
        }

        m_view = std::move (view);
    }

    //  A newer row added to a view in position order: last, or below the open
    //  row it is under.
    void  AddNewerRow (size_t index)
    {
        std::optional<size_t>       open = HasOpenGroups() ? FindOpenRow (index) : std::nullopt;
        std::vector<int>::iterator  at   = m_view.end();



        if (open.has_value())
        {
            at = std::find (m_view.rbegin(), m_view.rend(), (int) *open).base();
            at = std::find_if (at, m_view.end(), [&] (int each) { return GetGroupFirst ((size_t) each) != *open; });
        }

        m_isRowInserted = m_isRowInserted || at != m_view.end();

        m_view.insert (at, (int) index);
    }

    //  Scrolls to the row that was at the top. In position order, to the next
    //  one when it has left the list.
    void  ShowKeptTop()
    {
        std::vector<int>::const_iterator  found = std::ranges::find (m_view, (int) *m_keepTop);



        if (found == m_view.end() && IsInPositionOrder())
        {
            found = std::ranges::find_if (m_view, [this] (int index) { return index != kTopRow && (size_t) index >= *m_keepTop; });
        }

        if (found != m_view.end())
        {
            m_list->MoveTopRow ((int) std::distance (m_view.cbegin(), found));
        }
    }

    //  PrepareView, then the groups of the rows that aren't grouped yet.
    //  Whether the text that changed in a row already in the view can move it
    //  in or out of a filter.
    bool  PrepareRows (const std::vector<Row> & rows, size_t from)
    {
        std::vector<size_t>  changed;
        bool                 isFiltered = HasColumnFilters();



        PrepareView (rows, from);

        if (m_grouper == nullptr)
        {
            return false;
        }

        m_grouper->Build (rows, m_shownBefore, from == 0);

        changed          = m_grouper->TakeChanged();
        m_isGroupChanged = m_isGroupChanged || !changed.empty();

        return isFiltered && std::ranges::any_of (changed, [&] (size_t first)
        {
            bool  wasShown = first < m_verdicts.size() && m_verdicts[first] == Verdict::Shown;



            if (first < m_verdicts.size())
            {
                m_verdicts[first] = Verdict::Unknown;
            }

            return PassesFilters (rows[first], first) != wasShown;
        });
    }

    //  An event the list has a row for.
    bool  IsShownEvent (const Row & row, size_t index) const
    {
        return !IsUnderClosedRow (index) && PassesFilters (row, index);
    }

    //  An event the pane's filter and the column filters let through. A
    //  column's text and number come from the cells the list shows.
    bool  PassesFilters (const Row & row, size_t index) const
    {
        Cells  cells;



        if (!Matches (row, index))
        {
            return false;
        }

        if (!HasColumnFilters())
        {
            return true;
        }

        //  A row's cells are made once per set of filters: the verdict is
        //  cached until the filters or the rows around it change.
        if (index < m_verdicts.size() && m_verdicts[index] != Verdict::Unknown)
        {
            return m_verdicts[index] == Verdict::Shown;
        }

        if (m_verdicts.size() <= index)
        {
            m_verdicts.resize (index + 1, Verdict::Unknown);
        }

        MakeRowCells ((int) index, cells);

        m_verdicts[index] = PassesColumnFilters (index, cells) ? Verdict::Shown : Verdict::Hidden;

        return m_verdicts[index] == Verdict::Shown;
    }

    //  Whether the column filters let a row with these cells through.
    bool  PassesColumnFilters (size_t index, const Cells & cells) const
    {

        for (const auto & [column, checked] : m_valueFilters)
        {
            if (column >= cells.size() || !checked.contains (GetFilterValue (m_rows.GetRows()[index], column, cells)))
            {
                return false;
            }
        }

        for (const auto & [column, comparison] : m_compareFilters)
        {
            std::optional<uint64_t>  number = (column < cells.size()) ? ParseFilterNumber (column, cells[column].text) : std::nullopt;

            if (!number.has_value() || !IsInside (comparison, *number))
            {
                return false;
            }
        }

        for (const auto & [column, match] : m_textFilters)
        {
            bool  isFound = column < cells.size() && Contains (cells[column].text, match.text);

            if (isFound == match.isExcluded)
            {
                return false;
            }
        }

        return true;
    }

    //  The verdicts from the row at `from` on are made again.
    void  ForgetVerdicts (size_t from)
    {
        if (from < m_verdicts.size())
        {
            m_verdicts.resize (from);
        }
    }

    bool  HasColumnFilters() const
    {
        return !m_valueFilters.empty() || !m_compareFilters.empty() || !m_textFilters.empty();
    }

    static bool  Contains (const std::wstring & cell, const std::wstring & text)
    {
        return FindStringOrdinal (FIND_FROMSTART, cell.c_str(), (int) cell.size(), text.c_str(), (int) text.size(), TRUE) >= 0;
    }

    static bool  IsInside (const Comparison & comparison, uint64_t number)
    {
        switch (comparison.op)
        {
        case Op::Less:    return number <  comparison.first;
        case Op::Greater: return number >  comparison.first;
        case Op::Between: return number >= comparison.first && number <= comparison.last;
        default:          return number == comparison.first;
        }
    }

    //  Where one column is both, it has the text, or the label with no text.
    void  SetMarkCells (Cells & out, const wchar_t * label, const wchar_t * text) const
    {
        bool  isOneColumn  = GetTextColumn() == GetLabelColumn();
        bool  isLabelShown = GetSpecs()[GetLabelColumn()].isShown;
        bool  hasText      = text[0] != L'\0';



        //  A log with no column for the label has it in the text's column.
        out[GetTextColumn()].text  = (isLabelShown || hasText) ? text : label;
        out[GetLabelColumn()].text = (isOneColumn && hasText)  ? text : label;
        out[GetLabelColumn()].dim  = true;
        out[GetTextColumn()].dim   = true;
    }

    //  The rows that pass the filter, before the machine's position, in
    //  position order with the row above the oldest first, or sorted.
    void  BuildView()
    {
        const std::vector<Row>                        & rows = m_rows.GetRows();
        std::unordered_map<size_t, std::vector<int>>    opened;
        std::optional<size_t>                           open;
        size_t                                          i    = 0;



        ForgetVerdicts (GetSettledCount (rows, std::min (m_viewRowCount, rows.size())));

        m_view.clear();
        m_buildCount++;

        if (IsInPositionOrder())
        {
            m_view.push_back (kTopRow);
        }

        (void) PrepareRows (rows, 0);

        for (i = 0; i < rows.size() && rows[i].position < m_shownBefore; i++)
        {
            if (rows[i].kind == DebugLogRowKind::Event && !IsShownEvent (rows[i], i))
            {
                continue;
            }

            open = HasOpenGroups() ? FindOpenRow (i) : std::nullopt;

            (open.has_value() ? opened[*open] : m_view).push_back ((int) i);
        }

        m_viewRowCount = rows.size();

        if (!IsInPositionOrder())
        {
            SortView();
        }

        AddOpenedRows (opened);
    }

    //  The view extended with the rows added since it was built, in position
    //  order. The rows whose filtering the new rows can change are filtered
    //  again; false when that moves a row already in the view, and a full
    //  build follows.
    bool  ExtendView()
    {
        const std::vector<Row>  & rows    = m_rows.GetRows();
        size_t                    from    = GetSettledCount (rows, std::min (m_viewRowCount, rows.size()));
        size_t                    i       = 0;
        size_t                    kept    = 0;
        std::vector<int>          removed;
        bool                      isMoved = false;



        ForgetVerdicts (from);

        //  A row to be filtered again can be anywhere below an open one.
        if (HasOpenGroups() && from < m_viewRowCount)
        {
            return false;
        }

        while (!m_view.empty() && m_view.back() != kTopRow && (size_t) m_view.back() >= from)
        {
            removed.insert (removed.begin(), m_view.back());
            m_view.pop_back();
        }

        kept    = m_view.size();
        isMoved = PrepareRows (rows, from);

        for (i = from; i < rows.size(); i++)
        {
            if (rows[i].kind != DebugLogRowKind::Event || IsShownEvent (rows[i], i))
            {
                AddNewerRow (i);
            }
        }

        m_viewRowCount = rows.size();

        return !isMoved && m_view.size() >= kept + removed.size() && std::equal (removed.begin(), removed.end(), m_view.begin() + (ptrdiff_t) kept);
    }

    //  The sorted view with the rows added since it was built each put in its
    //  place, after the rows that sort the same, which are older. False when
    //  the new rows can change the filtering of a row already in the view,
    //  and a full build follows.
    bool  ExtendSortedView()
    {
        const std::vector<Row>  & rows    = m_rows.GetRows();
        size_t                    from    = GetSettledCount (rows, std::min (m_viewRowCount, rows.size()));
        size_t                    i       = 0;
        bool                      isMoved = std::ranges::any_of (m_view, [from] (int index) { return index != kTopRow && (size_t) index >= from; });



        ForgetVerdicts (from);

        //  An open row's entries aren't in the sort's order.
        if (isMoved || HasOpenGroups() || PrepareRows (rows, from))
        {
            return false;
        }

        m_sortKeys.resize (rows.size());
        m_sortNumbers.resize (rows.size());

        for (i = from; i < rows.size(); i++)
        {
            if (rows[i].kind == DebugLogRowKind::Event && !IsShownEvent (rows[i], i))
            {
                continue;
            }

            m_sortKeys[i]    = GetSortKey ((int) i);
            m_sortNumbers[i] = GetSortNumber (rows[i], i, (size_t) m_sortColumn);
            m_view.insert (std::ranges::upper_bound (m_view, (int) i, [this] (int a, int b) { return IsSortedBefore (a, b); }), (int) i);
        }

        m_viewRowCount = rows.size();

        return true;
    }

    //  Past kMaxRows with the list at its newest row, or past kHardMaxRows
    //  wherever it is, the oldest rows dropped down to kRetainedRows, and a
    //  request to the machine's thread with where the rows start now. None
    //  while older rows are being rebuilt or a request for them is
    //  outstanding. The count of rows dropped.
    size_t  TrimRows (bool isAtTail)
    {
        size_t  most    = isAtTail ? kMaxRows : kHardMaxRows;
        size_t  dropped = 0;



        if (m_rows.GetRows().size() <= most || m_rows.IsRebuilding() || m_isEarlierPending)
        {
            return 0;
        }

        dropped       = m_rows.TrimFront (kRetainedRows);
        m_requestedAt = UINT64_MAX;

        m_request ({ DebugLogRequest::Kind::DropBefore, m_rows.GetHeldFrom() });

        return dropped;
    }

    //  The cycle column sorts by number, the time column by position, and the
    //  others by their text. Rows that tie stay in position order.
    void  SortView()
    {
        m_sortKeys.assign    (m_rows.GetRows().size(), std::wstring());
        m_sortNumbers.assign (m_rows.GetRows().size(), std::nullopt);

        for (int index : m_view)
        {
            m_sortKeys[(size_t) index]    = GetSortKey (index);
            m_sortNumbers[(size_t) index] = GetSortNumber (m_rows.GetRows()[(size_t) index], (size_t) index, (size_t) m_sortColumn);
        }

        std::ranges::stable_sort (m_view, [this] (int a, int b) { return IsSortedBefore (a, b); });
    }

    //  The text a row sorts by: its cell in the sort column, none for the
    //  time and cycle columns, which sort by number.
    std::wstring  GetSortKey (int index) const
    {
        size_t  column = (size_t) m_sortColumn;
        Cells   cells;



        if (column == kTimeColumn || column == kCycleColumn)
        {
            return {};
        }

        MakeRowCells (index, cells);

        return (column < cells.size()) ? cells[column].text : std::wstring();
    }

    //  Whether the row at index a sorts before the row at index b.
    bool  IsSortedBefore (int a, int b) const
    {
        const Row  & left   = m_rows.GetRows()[(size_t) a];
        const Row  & right  = m_rows.GetRows()[(size_t) b];
        size_t       column = (size_t) m_sortColumn;



        if (column == kCycleColumn)
        {
            return m_isSortDescending ? right.cycle < left.cycle : left.cycle < right.cycle;
        }

        if (column == kTimeColumn)
        {
            return m_isSortDescending ? b < a : a < b;
        }

        //  Rows with a number go first, by number, and the rest by text, so
        //  the order is one a sort can follow.
        if (m_sortNumbers[(size_t) a].has_value() != m_sortNumbers[(size_t) b].has_value())
        {
            return m_isSortDescending ? m_sortNumbers[(size_t) b].has_value() : m_sortNumbers[(size_t) a].has_value();
        }

        if (m_sortNumbers[(size_t) a].has_value())
        {
            return m_isSortDescending ? *m_sortNumbers[(size_t) b] < *m_sortNumbers[(size_t) a] : *m_sortNumbers[(size_t) a] < *m_sortNumbers[(size_t) b];
        }

        return m_isSortDescending ? m_sortKeys[(size_t) b] < m_sortKeys[(size_t) a] : m_sortKeys[(size_t) a] < m_sortKeys[(size_t) b];
    }

    //  The rows behind the list's selection, its anchor and its keyboard
    //  row, read through the view they were made in, once between two
    //  refreshes: a delta applied after the first changes the rows the view
    //  indexes.
    void  TakeSelection()
    {
        if (m_isSelectionTaken)
        {
            return;
        }

        m_selected.clear();

        m_viewTop   = GetTopIndex();
        m_isTopKept = false;

        for (int row : m_list->GetSelectedRows())
        {
            if (std::optional<ListedRow> listed = GetListedRow (row); listed.has_value())
            {
                m_selected.push_back (*listed);
            }
        }

        std::ranges::sort (m_selected);

        m_anchor           = GetListedRow (m_list->GetAnchorRow());
        m_keyboardRow      = GetListedRow (m_list->GetSelectedRow());
        m_isSelectionTaken = true;
    }

    std::optional<size_t>  GetIndexOf (int viewRow) const
    {
        if (viewRow < 0 || (size_t) viewRow >= m_view.size() || m_view[(size_t) viewRow] == kTopRow)
        {
            return std::nullopt;
        }

        return (size_t) m_view[(size_t) viewRow];
    }

    std::optional<ListedRow>  GetListedRow (int viewRow) const
    {
        std::optional<size_t>  index = GetIndexOf (viewRow);



        return index.has_value() ? std::optional<ListedRow> ({ *index, IsFirstEntryRow (viewRow) }) : std::nullopt;
    }

    std::optional<size_t>  GetTopIndex() const
    {
        int  top = m_list->GetTopRow();



        for (; top >= 0 && (size_t) top < m_view.size(); top++)
        {
            if (m_view[(size_t) top] != kTopRow)
            {
                return (size_t) m_view[(size_t) top];
            }
        }

        return std::nullopt;
    }

    DxuiListView                          * m_list;
    RequestFn                               m_request;
    EventLogRows<T>                         m_rows;
    std::vector<int>                        m_view;
    std::vector<std::wstring>               m_sortKeys;   // the sort column's text of each row in a sorted view, by row index
    std::vector<std::optional<uint64_t>>    m_sortNumbers;   // the sort column's number of each row, where it has one
    size_t                                  m_buildCount       = 0;   // full builds of the view, for a test
    uint32_t                                m_markArgb         = 0;
    bool                                    m_isMarkClosed     = false;   // an entry past the marked cycles has come
    TextColorsFn                            m_textColors;
    std::optional<Range>                    m_markedCycles;
    mutable ColumnSpecs                     m_specs;
    std::vector<ListedRow>                  m_selected;
    std::optional<ListedRow>                m_anchor;
    std::optional<ListedRow>                m_keyboardRow;
    std::optional<size_t>                   m_keepTop;
    std::optional<size_t>                   m_viewTop;   // the top row's index, moved on by each delta since the view was built
    bool                                    m_isTopKept        = false;   // a delta since the view was built put rows in front or dropped rows above
    bool                                    m_isEarlierPending = false;   // "earlier" was sent and no delta has come from it yet
    uint64_t                                m_shownBefore      = UINT64_MAX;
    size_t                                  m_viewRowCount     = 0;        // the rows the view was built over
    GraphBuildPace                          m_pace;
    uint64_t                                m_requestedAt      = UINT64_MAX;
    int                                     m_sortColumn       = (int) kTimeColumn;
    bool                                    m_isSortDescending = false;
    bool                                    m_isShown          = false;
    uint64_t                                m_revision         = 0;
    bool                                    m_isDirty          = true;
    bool                                    m_isSelectionTaken = false;
    bool                                    m_isFullBuildDue   = true;
    bool                                    m_isRowInserted    = false;   // the last extension put a row above the last one

    //  Whether each row passes the column filters, for the rows looked at
    //  since the filters or the rows before them last changed.
    enum class Verdict : uint8_t { Unknown, Shown, Hidden };

    mutable std::vector<Verdict>  m_verdicts;

    //  The groups, and those open.
    std::unique_ptr<LogGrouper<T>>  m_grouper;
    std::set<GroupKey>              m_openGroups;
    bool                            m_isEveryRowShown = false;
    bool                            m_isGroupChanged  = false;

    //  The column filters: each column's checked values, and its comparison.
    std::map<size_t, std::set<std::wstring>>  m_valueFilters;
    std::map<size_t, Comparison>              m_compareFilters;
    std::map<size_t, TextMatch>               m_textFilters;
};
