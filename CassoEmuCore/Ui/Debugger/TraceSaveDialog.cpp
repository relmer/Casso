#include "Pch.h"

#include "Ui/Debugger/TraceSaveDialog.h"
#include "Ui/Debugger/DebuggerCommandLines.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Debugger/DebugExpressionEvaluator.h"
#include "Debugger/Source/SourcePathList.h"
#include "Core/TextEncoding.h"



//  The drop-downs' labels, in Range's and Cycles' order.
static constexpr const wchar_t *  s_kRangeLabels[]  = { L"The newest entries", L"The last run or step", L"One pass between two breakpoint hits", L"The last video frames", L"Between the trace marks" };
static constexpr const wchar_t *  s_kCyclesLabels[] = { L"Counted from power-on", L"Counted from the first line", L"Left out" };





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetInitialFields
//
////////////////////////////////////////////////////////////////////////////////

TraceSaveDialog::Fields TraceSaveDialog::GetInitialFields (bool isStopped)
{
    Fields  fields;



    fields.range = isStopped ? Range::SinceStop : Range::Newest;
    return fields;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetNumberLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TraceSaveDialog::GetNumberLabel (Range range)
{
    switch (range)
    {
    case Range::Newest: return L"Entries";
    case Range::Frames: return L"Frames";
    default:            return std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetNumberPlaceholder
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TraceSaveDialog::GetNumberPlaceholder (Range range)
{
    switch (range)
    {
    case Range::Newest: return L"Number of trace entries to save, or blank for all";
    case Range::Frames: return L"Number of video frames";
    default:            return std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetMarksText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TraceSaveDialog::GetMarksText (const Marks & marks, LPCWSTR locale)
{
    auto  describe = [locale] (const wchar_t * which, const std::optional<uint64_t> & cycle)
    {
        return cycle.has_value() ? std::format (L"{} at cycle {} ({})", which, *cycle, DebuggerStatusText::FormatTime (*cycle, locale))
                                 : std::format (L"{} not set", which);
    };



    return describe (L"Start", marks.start) + L"\n" + describe (L"End", marks.end);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::GetBreakpointItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> TraceSaveDialog::GetBreakpointItems (const Marks & marks)
{
    std::vector<std::wstring>  items = { L"The breakpoint that stopped the machine" };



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

std::wstring TraceSaveDialog::GetFilterError (const std::wstring & condition)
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
    return FAILED (hr) ? L"The filter can't be read: " + TextEncoding::NarrowToWide (parseError) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::TryMakeSave
//
//  The words follow the file name in the order HISTORY SAVE takes them off
//  its end: the span, then CYCLES, then COLLAPSE, then IF. The newest
//  entries with a number are COUNT.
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



    number    = number.substr (std::min (number.size(), number.find_first_not_of (" \t")));
    number    = number.substr (0, number.find_last_not_of (" \t") + 1);
    hasNumber = isNumbered && !number.empty();

    if (hasNumber && (!std::ranges::all_of (number, [] (char ch) { return ch >= '0' && ch <= '9'; }) || number.size() > 9))
    {
        error = L"Type a whole number in decimal, as 500.";
        return false;
    }

    value = hasNumber ? std::stoull (number) : 0;

    if (hasNumber && value == 0 && fields.range != Range::Hits)
    {
        error = L"The number must be more than zero.";
        return false;
    }

    if (fields.range == Range::Frames && !hasNumber)
    {
        error = L"Type how many video frames to save.";
        return false;
    }

    hasCondition = condition.find_first_not_of (" \t") != std::string::npos;
    hr           = hasCondition ? DebugExpressionEvaluator::ParseCondition (condition, expression, parseError) : S_OK;

    if (FAILED (hr))
    {
        error = L"The filter can't be read: " + TextEncoding::NarrowToWide (parseError);
        return false;
    }

    switch (fields.range)
    {
    case Range::Newest:    range = hasNumber ? HistoryRange::Count : HistoryRange::None; line += hasNumber ? std::format (" COUNT {}", value) : ""; break;
    case Range::SinceStop: line += " LAST";                                                                                                      break;
    case Range::Hits:      range = HistoryRange::Hits;   line += hasNumber ? std::format (" HITS {}", value) : " HITS";                          break;
    case Range::Frames:    range = HistoryRange::Frames; line += std::format (" FRAMES {}", value);                                              break;
    case Range::Marks:     range = HistoryRange::Marks;  line += " MARKS";                                                                       break;
    }

    line += (fields.cycles == Cycles::Off) ? " CYCLES OFF" : (fields.cycles == Cycles::FromFirstLine) ? " CYCLES FROM0" : "";
    line += fields.isCollapsed ? " COLLAPSE" : "";
    line += expression.IsEmpty() ? std::string() : " IF " + condition;

    action                        = DebuggerActions::Make (DebugVerb::SaveHistory, line, mode);
    action.command.text           = name;
    action.command.isFromLastStop = fields.range == Range::SinceStop;
    action.command.historyRange   = range;
    action.command.rangeArgument  = hasNumber ? std::optional<uint64_t> (value) : std::nullopt;
    action.command.cycleColumn    = (fields.cycles == Cycles::Off) ? TraceCycleColumn::Off : (fields.cycles == Cycles::FromFirstLine) ? TraceCycleColumn::FromFirstLine : TraceCycleColumn::Absolute;
    action.command.isCollapsed    = fields.isCollapsed;
    action.command.expression     = std::move (expression);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::ShowRangeFields
//
//  The number row is visible for a choice with a number, labeled for it;
//  the marks row is visible for the marks.
//
////////////////////////////////////////////////////////////////////////////////

void TraceSaveDialog::ShowRangeFields()
{
    Range         range    = (Range) m_range.GetSelectedIndex();
    std::wstring  label    = GetNumberLabel (range);
    bool          isMarks  = range == Range::Marks;
    bool          isHits   = range == Range::Hits;



    m_numberLabel.SetText     (label);
    m_numberLabel.SetVisible  (!label.empty());
    m_number.SetPlaceholder   (GetNumberPlaceholder (range));
    m_number.SetVisible       (!label.empty());
    m_marksLabel.SetVisible   (isMarks);
    m_marksText.SetVisible    (isMarks);
    m_breakpointLabel.SetVisible (isHits);
    m_breakpoint.SetVisible      (isHits);

    if (m_body != nullptr && GetScaler() != nullptr)
    {
        m_body->Layout (m_body->GetBounds(), *GetScaler());
    }

    //  A field shown takes the focus only once it is in the tab order.
    RefreshFocusOrder (&m_range);

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void TraceSaveDialog::OnCreate()
{
    DxuiButton  * ok = nullptr;



    for (DxuiLabel * label : { &m_fileLabel, &m_rangeLabel, &m_numberLabel, &m_marksLabel, &m_marksText, &m_cyclesLabel, &m_loopsLabel,
                               &m_breakpointLabel, &m_conditionLabel, &m_conditionNoteLabel, &m_conditionNote, &m_error })
    {
        label->SetTextRole  (DxuiTextRole::Body);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    m_error.SetTextRole       (DxuiTextRole::Error);
    m_conditionNote.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    m_fileLabel.SetText      (L"File");
    m_rangeLabel.SetText     (L"Save");
    m_marksLabel.SetText     (L"Marks");
    m_marksText.SetText      (GetMarksText (m_marks, LOCALE_NAME_USER_DEFAULT));
    m_cyclesLabel.SetText    (L"Cycles");
    m_loopsLabel.SetText     (L"Loops");
    m_breakpointLabel.SetText (L"Breakpoint");
    m_conditionLabel.SetText (L"Filter");
    m_conditionNote.SetText  (L"Only instructions where this is true are saved, tested with the registers after each one ran. "
                              L"Use A, X, Y, S, P, PC and symbols, as X == 0 or A >= $80. Memory can't be tested.");

    m_range.SetItems     (std::vector<std::wstring> (std::begin (s_kRangeLabels), std::end (s_kRangeLabels)));
    m_range.SetSelected  ((int) m_fields.range);
    m_range.SetPopupHost (GetPopupHost());
    m_range.SetSelect    ([this] (int) { m_number.SetText (std::wstring()); ShowRangeFields(); });

    m_cycles.SetItems     (std::vector<std::wstring> (std::begin (s_kCyclesLabels), std::end (s_kCyclesLabels)));
    m_cycles.SetSelected  ((int) m_fields.cycles);
    m_cycles.SetPopupHost (GetPopupHost());

    m_breakpoint.SetItems     (GetBreakpointItems (m_marks));
    m_breakpoint.SetSelected  (0);
    m_breakpoint.SetPopupHost (GetPopupHost());

    m_collapse.SetLabel    (L"Write a repeating loop once, then the number of times it ran again");
    m_collapse.SetChecked  (m_fields.isCollapsed);

    for (DxuiTextInput * input : { &m_file, &m_number, &m_condition })
    {
        input->SetTheme        (m_theme);
        input->SetHwnd         (GetHwnd());
        input->SetTextRenderer (GetTextRenderer());
    }

    m_file.SetMaxLength        (MAX_PATH);
    m_file.SetText             (m_fields.path);
    m_browseButton.SetLabel    (L"Browse...");
    m_browseButton.SetOnClick  ([this]()
    {
        std::optional<std::wstring>  picked = m_browse ? m_browse (m_file.GetText()) : std::nullopt;



        if (picked.has_value())
        {
            m_file.SetText (*picked);
            Invalidate();
        }
    });

    m_number.SetMaxLength      (9);
    m_number.SetText           (m_fields.number);
    m_condition.SetMaxLength   (200);
    m_condition.SetText        (m_fields.condition);
    m_condition.SetPlaceholder (L"Blank to save every instruction");
    m_condition.SetOnFocusLost ([this]()
    {
        m_error.SetText (GetFilterError (m_condition.GetText()));
        Invalidate();
    });

    m_body = CreateDialogContent<FieldDialogPanel>();
    m_body->Add      (m_fileLabel,          m_file, m_browseButton, kBrowseDip);
    m_body->Add      (m_rangeLabel,         m_range);
    m_body->Add      (m_numberLabel,        m_number);
    m_body->Add      (m_breakpointLabel,    m_breakpoint);
    m_body->Add      (m_marksLabel,         m_marksText, kMarksDip);
    m_body->Add      (m_cyclesLabel,        m_cycles);
    m_body->Add      (m_loopsLabel,         m_collapse);
    m_body->Add      (m_conditionLabel,     m_condition);
    m_body->Add      (m_conditionNoteLabel, m_conditionNote, kNoteDip);
    m_body->SetError (m_error);

    ShowRangeFields();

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



        edited.path        = m_file.GetText();
        edited.range       = (Range)  m_range.GetSelectedIndex();
        edited.number      = m_number.GetText();

        if (edited.range == Range::Hits)
        {
            at            = m_breakpoint.GetSelectedIndex();
            edited.number = (at > 0 && (size_t) at <= m_marks.breakpoints.size()) ? std::to_wstring (m_marks.breakpoints[(size_t) (at - 1)].first) : std::wstring();
        }

        edited.cycles      = (Cycles) m_cycles.GetSelectedIndex();
        edited.isCollapsed = m_collapse.IsChecked();
        edited.condition   = m_condition.GetText();

        if (edited.path.find_first_not_of (L" \t") == std::wstring::npos)
        {
            m_error.SetText (L"Type a file name, or pick one with Browse.");
            Invalidate();
            return;
        }

        if (!TryMakeSave (SourcePathList::WideToUtf8 (edited.path), edited, CommandMode::AppleWin, action, error))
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

    SetInitialFocus (&m_file);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog::RunModal
//
////////////////////////////////////////////////////////////////////////////////

std::optional<TraceSaveDialog::Fields> TraceSaveDialog::RunModal (HWND owner, const IDxuiTheme * theme, const Fields & initial, const Marks & marks, BrowseFn browse)
{
    HRESULT                   hr     = S_OK;
    TraceSaveDialog           dialog;
    DxuiWindow::CreateParams  params;



    dialog.m_theme  = theme;
    dialog.m_browse = std::move (browse);
    dialog.m_fields = initial;
    dialog.m_marks  = marks;

    params.title                    = L"Save trace";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { 640, 520 };
    params.minSizeDip               = params.initialSizeDip;
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog.Create (params);

    if (FAILED (hr))
    {
        return std::nullopt;
    }

    dialog.SetTheme (theme);
    dialog.ShowModalDialog (IDOK);

    return dialog.m_result;
}
