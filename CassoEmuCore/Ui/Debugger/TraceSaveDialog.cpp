#include "Pch.h"

#include "Ui/Debugger/TraceSaveDialog.h"
#include "Ui/Debugger/DebuggerCommandLines.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/TraceColumnsDialog.h"
#include "Ui/Debugger/TraceProcessorChoice.h"
#include "Debugger/CommandModeHelp.h"
#include "Debugger/DebugExpressionEvaluator.h"
#include "Debugger/Source/SourcePathList.h"
#include "Core/TextEncoding.h"
#include "Debugger/AccessHeatMap.h"



//  The drop-down's labels, in Cycles' order.
static constexpr const wchar_t *  s_kCyclesLabels[] = { L"Counted from power-on", L"Counted from the first line", L"Left out" };





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetInitialFields
//
////////////////////////////////////////////////////////////////////////////////

TraceSaveDialog::Fields TraceSaveDialog::GetInitialFields (bool isStopped, bool hasMarks, const TraceColumns & columns, const TraceSkip & paneSkip)
{
    Fields  fields;



    fields.range   = hasMarks ? Range::Marks : isStopped ? Range::SinceStop : Range::Newest;
    fields.columns = columns;
    fields.cycles  = GetCyclesFor (columns, Cycles::Absolute);
    fields.skip    = paneSkip;
    return fields;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetRangeText
//
////////////////////////////////////////////////////////////////////////////////

std::pair<std::wstring, std::wstring> TraceSaveDialog::GetRangeText (Range range)
{
    switch (range)
    {
    case Range::Newest:    return { L"The most recent", L"entries" };
    case Range::SinceStop: return { L"Entries from last run", L"until now" };
    case Range::Hits:      return { L"The entries between the last two hits on", L"" };
    case Range::Frames:    return { L"Entries during the last", std::format (L"frames of video at {:.2f} fps", AccessHeatMap::kFramesPerSecond) };
    case Range::Marks:     return { L"The entries between the trace start and trace end marks", L"" };
    default:               return {};
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetMarksText
//
////////////////////////////////////////////////////////////////////////////////

std::array<std::wstring, 3> TraceSaveDialog::GetMarkLine (const Marks & marks, bool isStart, LPCWSTR locale)
{
    const std::optional<uint64_t> &  cycle    = isStart ? marks.start : marks.end;
    uint64_t                         wallTime = isStart ? marks.startWallTime : marks.endWallTime;
    std::wstring                     word     = isStart ? L"Start" : L"End";



    if (!cycle.has_value())
    {
        return { word, L"not set", L"" };
    }

    return { word, DebuggerStatusText::FormatWallClock (wallTime, locale), L"cycle " + DebuggerStatusText::FormatCount (*cycle, locale) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetRunText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TraceSaveDialog::GetRunText (const Marks & marks, LPCWSTR locale)
{
    if (!marks.runStart.has_value() || marks.stopCycle < *marks.runStart || *marks.runStart < marks.historyBegin)
    {
        return std::wstring();
    }

    return std::format (L"{}, cycle {}", DebuggerStatusText::FormatClock (marks.runStartTime, locale), DebuggerStatusText::FormatCount (*marks.runStart, locale));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetBreakpointItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> TraceSaveDialog::GetBreakpointItems (const Marks & marks)
{
    std::vector<std::wstring>  items = { L"the breakpoint that stopped the machine" };



    for (const auto & [id, line] : marks.breakpoints)
    {
        items.push_back (line);
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetDefaultPath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TraceSaveDialog::GetDefaultPath (const std::filesystem::path & folder, const SYSTEMTIME & time)
{
    std::wstring  name = std::format (L"trace {:04}-{:02}-{:02} {:02}{:02}{:02}.txt", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond);



    return (folder / name).wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetFilterError
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TraceSaveDialog::GetFilterError (const std::wstring & condition, const Marks * marks)
{
    std::string  text       = SourcePathList::WideToUtf8 (condition);
    std::string  parseError;
    Expression   expression;
    HRESULT      hr         = S_OK;



    if (text.find_first_not_of (" \t") == std::string::npos)
    {
        return std::wstring();
    }

    hr = DebugExpressionEvaluator::ParseCondition (text, expression, parseError);

    if (SUCCEEDED (hr) && marks != nullptr && marks->checkFilter)
    {
        parseError = marks->checkFilter (text);
        hr         = parseError.empty() ? S_OK : E_FAIL;
    }

    return FAILED (hr) ? L"The filter can't be read: " + TextEncoding::NarrowToWide (parseError) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetNumberError
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TraceSaveDialog::GetNumberError (Range range, const std::wstring & number, uint64_t most)
{
    std::wstring  text    = number;
    bool          isDigit = false;
    uint64_t      value   = 0;



    text.erase (0, text.find_first_not_of (L" \t"));
    text.erase (text.find_last_not_of (L" \t") + 1);
    most = (std::clamp) (most, (uint64_t) 1, kMaxNumber);

    if ((range != Range::Newest && range != Range::Frames) || (text.empty() && range == Range::Newest))
    {
        return std::wstring();
    }

    isDigit = !text.empty() && text.size() <= 9 && std::ranges::all_of (text, [] (wchar_t ch) { return ch >= L'0' && ch <= L'9'; });
    value   = isDigit ? std::stoull (text) : 0;

    return (value >= 1 && value <= most) ? std::wstring() : std::format (L"Enter a number from 1 to {}.", most);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::Validate
//
////////////////////////////////////////////////////////////////////////////////

void TraceSaveDialog::Validate()
{
    Range         range       = (Range) m_ranges.GetRadios().GetSelected();
    std::wstring  newestError = (range == Range::Newest) ? GetNumberError (range, m_newest.GetText(), m_marks.entryCount) : std::wstring();
    std::wstring  framesError = (range == Range::Frames) ? GetNumberError (range, m_frames.GetText(), m_marks.frameCount) : std::wstring();
    std::wstring  filterError = GetFilterError (m_condition.GetText(), &m_marks);



    m_newest.SetError    (!newestError.empty());
    m_frames.SetError    (!framesError.empty());
    m_condition.SetError (!filterError.empty());
    m_error.SetText      (!newestError.empty() ? newestError : !framesError.empty() ? framesError : filterError);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetCyclesFor
//
////////////////////////////////////////////////////////////////////////////////

TraceSaveDialog::Cycles TraceSaveDialog::GetCyclesFor (const TraceColumns & columns, Cycles cycles)
{
    if (!columns.IsShown (TraceColumn::Cycles))
    {
        return Cycles::Off;
    }

    return cycles == Cycles::Off ? Cycles::Absolute : cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::ChooseColumns
//
////////////////////////////////////////////////////////////////////////////////

void TraceSaveDialog::ChooseColumns()
{
    std::optional<TraceColumns>  chosen = TraceColumnsDialog::Run (GetHwnd(), m_theme, L"Select the columns to save.", m_fields.columns, m_fields.hasZ80);



    if (chosen.has_value())
    {
        m_fields.columns = *chosen;
        m_cycles.SetSelected ((int) GetCyclesFor (*chosen, (Cycles) m_cycles.GetSelectedIndex()));
        m_columns.SetText    (chosen->GetTitles());
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetCallsItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> TraceSaveDialog::GetCallsItems (const TraceSkip & paneSkip)
{
    std::vector<std::wstring>  items = { L"Save every call", L"Skip all calls" };



    if (paneSkip.HasRoutines() && !paneSkip.areCallsSkipped)
    {
        items.push_back (L"Skip the calls the Trace pane skips");
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetSkipFor
//
////////////////////////////////////////////////////////////////////////////////

TraceSkip TraceSaveDialog::GetSkipFor (Calls calls, const TraceSkip & paneSkip)
{
    TraceSkip  skip = (calls == Calls::AsPane) ? paneSkip : TraceSkip();



    skip.areCallsSkipped = skip.areCallsSkipped || calls == Calls::Skip;
    return skip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetCallsFor
//
////////////////////////////////////////////////////////////////////////////////

TraceSaveDialog::Calls TraceSaveDialog::GetCallsFor (const TraceSkip & skip)
{
    if (skip.areCallsSkipped)
    {
        return Calls::Skip;
    }

    return skip.HasRoutines() ? Calls::AsPane : Calls::Save;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::TryMakeSave
//
//  The options follow the file name: the span, then CYCLES, COLUMNS, CPU,
//  SKIP, COLLAPSE and IF, which has to be last. The
//  newest entries with a number are COUNT. The default columns have no
//  COLUMNS, with the cycle column or without it.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveDialog::TryMakeSave (const std::string & path, const Fields & fields, CommandMode mode, DebuggerAction & action, std::wstring & error)
{
    static constexpr const char *  kVerb        = "HISTORY SAVE ";
    std::string                    line         = DebuggerCommandLines::GetLineWithFileName (kVerb, path);
    std::string                    name         = line.substr (strlen (kVerb));
    std::string                    number       = SourcePathList::WideToUtf8 (fields.number);
    std::string                    condition    = SourcePathList::WideToUtf8 (fields.condition);
    bool                           isNumbered   = fields.range == Range::Newest || fields.range == Range::Hits || fields.range == Range::Frames;
    bool                           hasNumber    = false;
    bool                           hasCondition = false;
    HRESULT                        hr           = S_OK;
    uint64_t                       value        = 0;
    HistoryRange                   range        = HistoryRange::None;
    Expression                     expression;
    std::string                    parseError;
    TraceColumns                   columns      = fields.columns;
    TraceColumns                   defaults     = TraceColumns::GetDefault (fields.hasZ80);
    bool                           isOff        = fields.cycles == Cycles::Off;
    bool                           isListed     = false;



    number    = number.substr (std::min (number.size(), number.find_first_not_of (" \t")));
    number    = number.substr (0, number.find_last_not_of (" \t") + 1);
    hasNumber = isNumbered && !number.empty();

    error = GetNumberError (fields.range, fields.number, kMaxNumber);

    if (!error.empty())
    {
        return false;
    }

    //  HITS has a breakpoint's id here, or nothing.
    value = hasNumber ? std::stoull (number) : 0;

    hasCondition = condition.find_first_not_of (" \t") != std::string::npos;
    hr           = hasCondition ? DebugExpressionEvaluator::ParseCondition (condition, expression, parseError, CommandModeHelp::GetNumberSyntax (mode)) : S_OK;

    if (FAILED (hr))
    {
        error = L"The filter can't be read: " + TextEncoding::NarrowToWide (parseError);
        return false;
    }

    if (isOff && columns.IsShown (TraceColumn::Cycles) && !columns.SetShown (TraceColumn::Cycles, false))
    {
        error = L"Choose at least one column to save.";
        return false;
    }

    (void) defaults.SetShown (TraceColumn::Cycles, !isOff);
    isListed = columns.GetShown() != defaults.GetShown();

    switch (fields.range)
    {
    case Range::Newest:    range = hasNumber ? HistoryRange::Count : HistoryRange::None; line += hasNumber ? std::format (" COUNT {}", value) : ""; break;
    case Range::SinceStop: line += " LAST";                                                                                                      break;
    case Range::Hits:      range = HistoryRange::Hits;   line += hasNumber ? std::format (" HITS {}", value) : " HITS";                          break;
    case Range::Frames:    range = HistoryRange::Frames; line += std::format (" FRAMES {}", value);                                              break;
    case Range::Marks:     range = HistoryRange::Marks;  line += " MARKS";                                                                       break;
    }

    line += (isOff && !isListed) ? " CYCLES OFF" : (fields.cycles == Cycles::FromFirstLine) ? " CYCLES FROM0" : "";
    line += isListed ? " COLUMNS " + columns.FormatShown() : "";
    line += fields.skip.processor.has_value() ? std::format (" CPU {}", DebugProcessorText::GetWord (*fields.skip.processor)) : "";
    line += fields.skip.HasRoutines() ? " SKIP " + fields.skip.FormatWord() : "";
    line += fields.isCollapsed ? " COLLAPSE" : "";
    line += expression.IsEmpty() ? std::string() : " IF " + condition;

    action                        = DebuggerActions::Make (DebugVerb::SaveHistory, line, mode);
    action.command.text           = name;
    action.command.isFromLastStop = fields.range == Range::SinceStop;
    action.command.historyRange   = range;
    action.command.rangeArgument  = hasNumber ? std::optional<uint64_t> (value) : std::nullopt;
    action.command.cycleColumn    = isOff ? TraceCycleColumn::Off : (fields.cycles == Cycles::FromFirstLine) ? TraceCycleColumn::FromFirstLine : TraceCycleColumn::Absolute;
    action.command.columns        = isListed ? columns : TraceColumns();
    action.command.hasColumns     = isListed;
    action.command.traceSkip      = fields.skip;
    action.command.isCollapsed    = fields.isCollapsed;
    action.command.expression     = std::move (expression);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void TraceSaveDialog::OnCreate()
{
    DxuiButton                        * ok   = nullptr;
    std::vector<TraceRangePanel::Row>   rows;
    std::wstring                        run;



    for (DxuiLabel * label : { &m_fileLabel, &m_file, &m_rangeLabel, &m_newestAfter, &m_framesAfter, &m_cyclesLabel, &m_columnsLabel, &m_columns, &m_processorsLabel, &m_callsLabel, &m_loopsLabel,
                               &m_conditionLabel, &m_conditionNoteLabel, &m_conditionNote, &m_error })
    {
        label->SetTextRole  (DxuiTextRole::Body);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    //  The range pieces in the radio labels' font, so they read as one
    //  sentence with them.
    for (DxuiLabel * label : { &m_runOpen, &m_runValue, &m_runClose, &m_markCells[0][0], &m_markCells[0][1], &m_markCells[0][2],
                               &m_markCells[1][0], &m_markCells[1][1], &m_markCells[1][2] })
    {
        label->SetTextRole    (DxuiTextRole::Body);
        label->SetFontSizeDip (DxuiRadioGroup::s_kFontDip);
        label->SetFontFace    (DxuiTheme::kBodyFace);
        label->SetTextAlign   (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    m_error.SetTextRole       (DxuiTextRole::Error);
    m_conditionNote.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_rangeLabel.SetTextAlign    (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_file.SetElide              (DxuiElide::PathHead);

    m_fileLabel.SetText      (L"File");
    m_rangeLabel.SetText     (L"Save");
    m_cyclesLabel.SetText    (L"Cycles");
    m_columnsLabel.SetText   (L"Columns");
    m_processorsLabel.SetText (L"Processors");
    m_callsLabel.SetText     (L"Calls");
    m_loopsLabel.SetText     (L"Loops");
    m_conditionLabel.SetText (L"Filter");
    m_conditionNote.SetText  (L"Saves only the entries where the filter is true. The expression is evaluated at each trace entry "
                              L"with that entry's register values. Expressions can use only registers, symbols, numbers, and operators.");
    m_newestAfter.SetText    (GetRangeText (Range::Newest).second);
    m_framesAfter.SetText    (GetRangeText (Range::Frames).second);

    m_cycles.SetItems     (std::vector<std::wstring> (std::begin (s_kCyclesLabels), std::end (s_kCyclesLabels)));
    m_cycles.SetSelected  ((int) m_fields.cycles);
    m_cycles.SetPopupHost (GetPopupHost());
    m_cycles.SetSelect    ([this] (int selected)
    {
        (void) m_fields.columns.SetShown (TraceColumn::Cycles, (Cycles) selected != Cycles::Off);
        m_columns.SetText (m_fields.columns.GetTitles());
        Invalidate();
    });

    m_columns.SetText          (m_fields.columns.GetTitles());
    m_columns.SetElide         (DxuiElide::Tail);
    m_columnsButton.SetLabel   (L"Choose...");
    m_columnsButton.SetOnClick ([this]() { ChooseColumns(); });

    m_breakpoint.SetItems     (GetBreakpointItems (m_marks));
    m_breakpoint.SetSelected  (0);
    m_breakpoint.SetPopupHost (GetPopupHost());

    m_processors.SetItems     (TraceProcessorChoice::GetLabels (m_marks.name6502));
    m_processors.SetSelected  ((int) TraceProcessorChoice::GetIndex (m_fields.skip.processor));
    m_processors.SetPopupHost (GetPopupHost());

    m_processors.SetVisible      (m_fields.hasZ80);
    m_processorsLabel.SetVisible (m_fields.hasZ80);

    m_calls.SetItems     (GetCallsItems (m_marks.paneSkip));
    m_calls.SetSelected  ((int) GetCallsFor (m_fields.skip));
    m_calls.SetPopupHost (GetPopupHost());

    m_collapse.SetLabel    (L"Write a repeating loop once, then the number of times it ran again");
    m_collapse.SetChecked  (m_fields.isCollapsed);

    for (DxuiTextInput * input : { &m_newest, &m_frames, &m_condition })
    {
        input->SetTheme        (m_theme);
        input->SetHwnd         (GetHwnd());
        input->SetTextRenderer (GetTextRenderer());
    }

    m_file.SetText             (m_fields.path);
    m_browseButton.SetLabel    (L"Browse...");
    m_browseButton.SetOnClick  ([this]()
    {
        std::optional<std::wstring>  picked = m_browse ? m_browse (m_fields.path) : std::nullopt;



        if (picked.has_value())
        {
            m_fields.path = *picked;
            m_file.SetText (*picked);
            Invalidate();
        }
    });

    for (DxuiTextInput * input : { &m_newest, &m_frames })
    {
        input->SetValidator   ([] (const std::wstring & text) { return std::ranges::all_of (text, [] (wchar_t ch) { return ch >= L'0' && ch <= L'9'; }); });
        input->SetOnFocusLost ([this]() { Validate(); });
    }

    m_newest.SetMaxLength      (9);
    m_newest.SetPlaceholder    (L"all");
    m_frames.SetPlaceholder    (m_marks.frameCount < kMaxNumber ? std::format (L"1 to {}", m_marks.frameCount) : std::wstring());
    m_newest.SetText           (m_fields.range == Range::Newest ? m_fields.number : std::wstring());
    m_newest.SetOnChange       ([this] (const std::wstring &) { m_ranges.Select ((int) Range::Newest); Validate(); });
    m_frames.SetMaxLength      (9);
    m_frames.SetText           (m_fields.range == Range::Frames ? m_fields.number : std::wstring());
    m_frames.SetOnChange       ([this] (const std::wstring &) { m_ranges.Select ((int) Range::Frames); Validate(); });
    m_breakpoint.SetSelect     ([this] (int) { m_ranges.Select ((int) Range::Hits); Validate(); });
    m_condition.SetMaxLength   (200);
    m_condition.SetText        (m_fields.condition);
    m_condition.SetPlaceholder (L"Leave empty for no filter");
    m_condition.SetOnChange    ([this] (const std::wstring &) { Validate(); });
    m_condition.SetOnFocusLost ([this]() { Validate(); });
    m_ranges.GetRadios().SetOnChange ([this] (int) { Validate(); });

    for (int i = 0; i <= (int) Range::Marks; i++)
    {
        TraceRangePanel::Row  row;



        row.option.label = GetRangeText ((Range) i).first;

        switch ((Range) i)
        {
        case Range::Newest: row.field = &m_newest;     row.fieldDip = kNumberDip; row.after = &m_newestAfter; break;
        case Range::Hits:   row.field = &m_breakpoint; row.fieldDip = kListDip;                               break;
        case Range::Frames: row.field = &m_frames;     row.fieldDip = kNumberDip; row.after = &m_framesAfter; break;
        case Range::Marks:
            row.option.enabled = HasMarkedSpan (m_marks);

            for (size_t m = 0; m < m_markCells.size(); m++)
            {
                std::array<std::wstring, 3>  line = GetMarkLine (m_marks, m == 0, LOCALE_NAME_USER_DEFAULT);



                for (size_t c = 0; c < line.size(); c++)
                {
                    m_markCells[m][c].SetText (line[c]);
                    m_markCells[m][c].SetTextRole (!row.option.enabled ? DxuiTextRole::Disabled : (c == 0 || line[2].empty()) ? DxuiTextRole::Body : DxuiTextRole::Link);
                }

                row.lines.push_back ({ &m_markCells[m][0], &m_markCells[m][1], &m_markCells[m][2] });
            }

            break;
        case Range::SinceStop:
            run = GetRunText (m_marks, LOCALE_NAME_USER_DEFAULT);

            if (!run.empty())
            {
                m_runOpen.SetText  (L" (");
                m_runValue.SetText (run);
                m_runClose.SetText (L") " + GetRangeText (Range::SinceStop).second);
                m_runValue.SetTextRole (DxuiTextRole::Link);
                row.trail = { &m_runOpen, &m_runValue, &m_runClose };
            }
            else
            {
                row.option.label += L" " + GetRangeText (Range::SinceStop).second;

                if (m_marks.runStart.has_value() && *m_marks.runStart < m_marks.historyBegin)
                {
                    row.option.description = L"The run began before the oldest entry kept";
                }
            }

            break;
        default:                                                                                              break;
        }

        rows.push_back (std::move (row));
    }

    m_ranges.Build (std::move (rows), GetTextRenderer());
    m_ranges.Select ((int) m_fields.range);

    m_body = CreateDialogContent<FieldDialogPanel>();
    m_body->Add      (m_rangeLabel,         m_ranges, kRangeDip);
    m_body->Add      (m_cyclesLabel,        m_cycles);
    m_body->Add      (m_columnsLabel,       m_columns, m_columnsButton, kBrowseDip);
    m_body->Add      (m_processorsLabel,    m_processors);
    m_body->Add      (m_callsLabel,         m_calls);
    m_body->Add      (m_loopsLabel,         m_collapse);
    m_body->Add      (m_conditionLabel,     m_condition);
    m_body->Add      (m_conditionNoteLabel, m_conditionNote, kNoteDip);
    m_body->Add      (m_fileLabel,          m_file, m_browseButton, kBrowseDip);
    m_body->SetError (m_error);

    ok = AddDialogButton (L"OK", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    ok->SetOnClick ([this]()
    {
        Fields          edited;
        DebuggerAction  action;
        std::wstring    error;
        std::wstring    question;
        int             at       = 0;
        int             choice   = IDYES;
        std::error_code ec;



        edited.path        = m_fields.path;
        edited.range       = (Range) m_ranges.GetRadios().GetSelected();
        edited.number      = (edited.range == Range::Newest) ? m_newest.GetText() : (edited.range == Range::Frames) ? m_frames.GetText() : std::wstring();

        if (edited.range == Range::Hits)
        {
            at            = m_breakpoint.GetSelectedIndex();
            edited.number = (at > 0 && (size_t) at <= m_marks.breakpoints.size()) ? std::to_wstring (m_marks.breakpoints[(size_t) (at - 1)].first) : std::wstring();
        }

        edited.cycles      = (Cycles) m_cycles.GetSelectedIndex();
        edited.columns     = m_fields.columns;
        edited.hasZ80      = m_fields.hasZ80;
        edited.skip        = GetSkipFor ((Calls) m_calls.GetSelectedIndex(), m_marks.paneSkip);
        edited.skip.processor = TraceProcessorChoice::GetChoice ((size_t) m_processors.GetSelectedIndex());
        edited.isCollapsed = m_collapse.IsChecked();
        edited.condition   = m_condition.GetText();

        error = GetNumberError (edited.range, edited.number, edited.range == Range::Frames ? m_marks.frameCount : m_marks.entryCount);

        if (error.empty())
        {
            error = GetFilterError (edited.condition, &m_marks);
        }

        if (!error.empty() || !TryMakeSave (SourcePathList::WideToUtf8 (edited.path), edited, CommandMode::AppleWin, action, error))
        {
            m_error.SetText (error);
            Invalidate();
            return;
        }

        if (std::filesystem::exists (std::filesystem::path (edited.path), ec))
        {
            question = L"\"" + std::filesystem::path (edited.path).filename().wstring() + L"\" already exists. Replace it?";
            choice   = DxuiMessageBox (GetHwnd(), m_theme, question.c_str(), L"Save trace", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING);
        }

        if (choice != IDYES)
        {
            return;
        }

        m_result = edited;
        EndDialog (IDOK);
    });

    SetInitialFocus (&m_ranges.GetRadios());
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::RunModal
//
////////////////////////////////////////////////////////////////////////////////

std::optional<TraceSaveDialog::Fields> TraceSaveDialog::RunModal (HWND owner, const IDxuiTheme * theme, const Fields & initial, const Marks & marks, BrowseFn browse)
{
    HRESULT                           hr     = S_OK;
    std::unique_ptr<TraceSaveDialog>  dialog = std::make_unique<TraceSaveDialog>();
    DxuiWindow::CreateParams          params;



    dialog->m_theme  = theme;
    dialog->m_browse = std::move (browse);
    dialog->m_fields = initial;
    dialog->m_marks  = marks;

    params.title                    = L"Save trace";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { 760, 594 + (initial.hasZ80 ? FieldDialogPanel::kRowDip + FieldDialogPanel::kGapDip : 0) };
    params.minSizeDip               = params.initialSizeDip;
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog->Create (params);

    if (FAILED (hr))
    {
        return std::nullopt;
    }

    dialog->SetTheme (theme);
    dialog->ShowModalDialog (IDOK);

    return dialog->m_result;
}
