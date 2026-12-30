#include "Pch.h"

#include "Ui/Debugger/Panes/BasicProgramController.h"
#include "Ui/Debugger/BreakpointActions.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/SessionActions.h"

#include "Core/UnicodeSymbols.h"
#include "Core/TextEncoding.h"
#include "Ui/Debugger/CodeMargins.h"
#include "Ui/Debugger/DebuggerFilePicker.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DisassemblyCells.h"
#include "Ui/Debugger/Panes/BasicPanes.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Debugger/Source/SourcePathList.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::BasicProgramController
//
////////////////////////////////////////////////////////////////////////////////

BasicProgramController::BasicProgramController (const DebuggerPaneParts & parts) :
    m_windowHost   (parts.windowHost),
    m_paneScaler   (parts.scaler),
    m_paneWindow   (parts.window),
    m_paneDialogs  (parts.dialogs),
    m_paneViews    (parts.views),
    m_paneRouting  (parts.routing),
    m_panePlaces   (parts.places),
    m_paneCommands (parts.commands),
    m_latest       (parts.latest),
    m_look         (parts.look),
    m_bar          (parts, DebuggerLayout::kBasicProgram, L"BASIC program toolbar")
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::~BasicProgramController
//
////////////////////////////////////////////////////////////////////////////////

BasicProgramController::~BasicProgramController() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::GetId
//
////////////////////////////////////////////////////////////////////////////////

const std::wstring & BasicProgramController::GetId() const
{
    static const std::wstring  s_kId = DebuggerLayout::kBasicProgram;



    return s_kId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::CreateControls()
{
    m_list  = m_paneWindow.CreateChild<DxuiListView>();
    m_model = std::make_unique<BasicProgramPane> (m_list, [this] (Word line) { ToggleBreakpoint (line); });

    m_bar.Create();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::Configure
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::Configure()
{
    m_model->Configure (CodeMargins::kGlyphDip);
    m_list->SetOwnerWindow (m_paneRouting.GetOwnerHwnd());
    m_list->SetOnPaste     ([this] { Paste(); });

    m_bar.Configure();
    m_bar.GetBar()->SetEntries (MakeBarEntries());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::MakeBarEntries
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiToolbar::Entry> BasicProgramController::MakeBarEntries()
{
    struct Row
    {
        const wchar_t          * label;
        const wchar_t          * glyph;
        const wchar_t          * tip;
        std::function<void()>    dispatch;
    };

    std::vector<Row>                 rows    =
    {
        { L"Load",  s_kpszMdl2OpenFile, L"Load a BASIC listing from a file as the program in memory", [this] { LoadPicked(); } },
        { L"Save",  s_kpszMdl2Save,     L"Save the program in memory to a file as a listing",              [this] { Save(); } },
        { L"Clear", s_kpszMdl2Delete,   L"Clear the program in memory, as NEW does",                       [this] { Clear(); } },
    };
    std::vector<DxuiToolbar::Entry>  entries;



    for (Row & row : rows)
    {
        std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();
        DxuiToolbar::Entry            entry;

        command->id       = (int) entries.size() + 1;
        command->label    = row.label;
        command->glyph    = row.glyph;
        command->tip      = row.tip;
        command->dispatch = std::move (row.dispatch);

        entry.command  = command;
        entry.kind     = DxuiToolbar::Kind::Command;
        entry.iconOnly = true;
        entries.push_back (std::move (entry));
    }

    return entries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::AddToDock
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (L"BASIC program");
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart (m_list);

    dock.AddPane (DebuggerLayout::kBasicProgram, L"BASIC program", m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * BasicProgramController::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::Apply
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::Apply (const DebuggerViewSnapshot & snapshot)
{
    Follow    (snapshot);
    ApplyRows (snapshot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::Follow
//
//  The pane comes forward at the line when the machine stops in the
//  interpreter while a program runs, and at a BASIC line breakpoint's line
//  when one is set. At a stop in machine code the program called, the code
//  view stays in front. An instruction step or a run to the cursor doesn't
//  change which pane is in front, wherever it stops, and a breakpoint on an
//  address brings the code view forward over this pane. Only a breakpoint
//  moves the focus.
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::Follow (const DebuggerViewSnapshot & snapshot)
{
    static constexpr Word                                    kInterpreterFirst = 0xD000;
    static constexpr Word                                    kInterpreterLast  = 0xF7FF;
    const std::optional<DebuggerViewSnapshot::BasicState>  & basic             = snapshot.basic;
    bool                                                     isStop            = snapshot.isPaused && !m_wasPaused;
    std::set<int>                                            ids;
    std::optional<Word>                                      line;



    m_wasPaused = snapshot.isPaused;
    m_isStop    = isStop && !IsMachineStop (snapshot) && basic.has_value() && basic->line.has_value() &&
                  snapshot.pc >= kInterpreterFirst && snapshot.pc <= kInterpreterLast;

    if (m_isStop)
    {
        line = basic->line;
        m_panePlaces.OpenPaneBehind (DebuggerLayout::kBasicVariables);
    }

    if (isStop && snapshot.stopReason != StopReason::Step && snapshot.stopReason != StopReason::RunTo && IsMachineStop (snapshot) && m_list->IsVisible())
    {
        m_panePlaces.OpenPane (DebuggerLayout::GetCodePaneId (snapshot.followView), false);
    }

    for (const DebuggerViewSnapshot::BreakpointLine & bp : snapshot.breakpoints)
    {
        if (bp.info.kind != BreakpointKind::BasicLine)
        {
            continue;
        }

        ids.insert (bp.id);

        if (m_breakpointIds.has_value() && !m_breakpointIds->contains (bp.id))
        {
            line = bp.info.address;
        }
    }

    m_breakpointIds = std::move (ids);

    if (line.has_value())
    {
        ShowLine (*line, snapshot.stopReason == StopReason::Breakpoint);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::IsMachineStop
//
//  Whether the machine stopped for something at the instruction level, not
//  for a BASIC step, a BASIC error, a BASIC line's breakpoint or a pause.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicProgramController::IsMachineStop (const DebuggerViewSnapshot & snapshot)
{
    auto  isBasicLine = [&snapshot] (const DebuggerViewSnapshot::BreakpointLine & bp)
    {
        return bp.id == snapshot.stopBreakpoint && bp.info.kind == BreakpointKind::BasicLine;
    };



    switch (snapshot.stopReason)
    {
        case StopReason::Breakpoint:
            return std::ranges::none_of (snapshot.breakpoints, isBasicLine);

        case StopReason::Watchpoint:
        case StopReason::Step:
        case StopReason::RunTo:
        case StopReason::Brk:
        case StopReason::InvalidOpcode:
        case StopReason::UnstableOpcode:
        case StopReason::Disk:
            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::ApplyRows
//
//  The pane follows the line being run, a new line scrolled into view.
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::ApplyRows (const DebuggerViewSnapshot & snapshot)
{
    const std::optional<DebuggerViewSnapshot::BasicState>  & basic = snapshot.basic;
    BasicProgramPane::Style                                  style;



    if (!m_isReading)
    {
        return;
    }

    style.pcIcon           = m_look.GetPcIcon (nullptr);
    style.enabledIcon      = m_look.GetBreakpointIcon (true);
    style.disabledIcon     = m_look.GetBreakpointIcon (false);
    style.pcOnEnabledIcon  = m_look.GetPcIcon (style.enabledIcon);
    style.pcOnDisabledIcon = m_look.GetPcIcon (style.disabledIcon);
    style.hoverIcon        = m_look.GetHoverBreakpointIcon();
    style.hoverRow         = m_model->GetStyle().hoverRow;
    style.pcRowArgb        = m_look.GetTextColors().pcRow;
    style.textArgb         = (m_look.GetTheme() != nullptr) ? m_look.GetTheme()->Foreground() : 0;
    style.syntax           = m_look.GetTextColors().syntax;

    (void) UpdateWrap();

    m_model->SetStyle (style);
    m_model->SetHeat  (snapshot.heatColumns, m_paneViews.IsCodeHeatOn() ? std::optional<HeatMapView::Palette> (m_look.GetHeatPalette()) : std::nullopt);
    m_model->Apply    (basic, snapshot.breakpoints);

    if (m_pendingLine.has_value() && basic.has_value() && basic->hasProgram)
    {
        m_model->ShowLine (*m_pendingLine);
        m_pendingLine.reset();
    }

    if (basic.has_value() && basic->line != m_shownLine)
    {
        m_shownLine = basic->line;

        if (m_shownLine.has_value())
        {
            m_model->ShowLine (*m_shownLine);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::UpdateWrap
//
//  The listing wraps at two thirds of the list's width past the gutter and
//  the heat column, with the rest for the values, measured in the
//  list's face. True when the width changed.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicProgramController::UpdateWrap()
{
    constexpr float        kListingShare = 2.0f / 3.0f;
    IDxuiTextRenderer    * text          = m_paneWindow.GetTextRenderer();
    const DxuiDpiScaler  & scaler        = m_paneScaler;
    const RECT           & bounds        = m_list->GetBounds();
    float                  fontPx        = scaler.ToPxf (m_list->GetFontSizeDip());
    const wchar_t        * face          = m_list->GetFace();
    float                  pads          = scaler.ToPxf ((float) (m_list->GetCellPadLeftDip() + m_list->GetCellPadRightDip()));
    float                  widthPx       = 0.0f;



    widthPx = (float) (bounds.right - bounds.left) - (float) m_list->GetColumnEffectiveWidthPx (BasicProgramPane::kGutterColumn) -
              (float) m_list->GetColumnEffectiveWidthPx (BasicProgramPane::kHeatColumn);
    widthPx = std::floor (std::max (0.0f, widthPx * kListingShare - pads));

    if (text == nullptr || widthPx <= 0.0f || widthPx == m_model->GetWrapPx())
    {
        return false;
    }

    m_model->SetWrap (widthPx, [text, fontPx, face] (const std::wstring & run)
    {
        float    w  = 0.0f;
        float    h  = 0.0f;
        HRESULT  hr = text->MeasureString (run.c_str(), fontPx, face, w, h);



        IGNORE_RETURN_VALUE (hr, S_OK);
        return w;
    });

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::Tick
//
//  Whether the machine's thread reads the program follows whether the pane
//  is open and on screen; each change is sent to the host.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicProgramController::Tick (int64_t nowMs)
{
    IDebuggerWindowHost  * host     = m_windowHost;
    bool                   isWanted = m_panePlaces.IsPaneOpen (DebuggerLayout::kBasicProgram) && m_list->IsVisible();
    bool                   isFading = m_isReading && m_model->Tick (nowMs);



    //  A new width wraps the listing again at once, with no snapshot to wait for.
    if (m_isReading && UpdateWrap() && m_latest.Get() != nullptr)
    {
        ApplyRows (*m_latest.Get());
    }

    if (isWanted == m_isReading || host == nullptr)
    {
        return isFading;
    }

    m_isReading = isWanted;
    m_shownLine.reset();
    host->SetDebuggerBasicShown (isWanted);
    return isFading;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::RouteEarlyMouse
//
//  The listing's gutter, ahead of the list, which would take a press there
//  as the start of a text selection.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicProgramController::RouteEarlyMouse (const DxuiMouseEvent & ev)
{
    return m_list != nullptr && m_paneRouting.IsRoutable (m_list) && m_list->IsVisible() && m_model->OnGutterMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::ToggleBreakpoint
//
//  A line breakpoint there is cleared, or one is set, as one step the
//  Breakpoints pane can undo.
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::ToggleBreakpoint (Word line)
{
    std::optional<int>    id = FindBreakpoint (line);
    DebuggerAction        action;
    BreakpointDefinition  definition;



    if (m_latest.Get() == nullptr)
    {
        return;
    }

    definition.type    = BreakpointDefinition::Type::BasicLine;
    definition.address = std::to_string (line);

    action = id.has_value() ? BreakpointActions::GetClearBreakpoint (*id, m_latest.GetMode())
                            : BreakpointActions::GetDefineBreakpoint (definition, m_latest.GetMode());

    m_paneCommands.RunAction (BreakpointActions::GetBreakpointStep ({ BreakpointStep::Kind::Actions, { action }, {} }));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::ToggleFocusBreakpoint
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::ToggleFocusBreakpoint()
{
    std::optional<Word>  line = (m_list != nullptr) ? m_model->GetLineOfRow (m_list->GetSelectedRow()) : std::nullopt;



    if (line.has_value())
    {
        ToggleBreakpoint (*line);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::FindBreakpoint
//
//  The id of the breakpoint on a line of the program.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> BasicProgramController::FindBreakpoint (Word line) const
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    std::optional<int>            id;



    if (snapshot == nullptr)
    {
        return id;
    }

    for (const DebuggerViewSnapshot::BreakpointLine & bp : snapshot->breakpoints)
    {
        id = (bp.info.kind == BreakpointKind::BasicLine && bp.info.address == line) ? std::optional<int> (bp.id) : id;
    }

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::AddMenuItems
//
//  Copy for the text selected or the rows, the line's breakpoint, and the
//  bar's Load and Save.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicProgramController::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    std::optional<Word>  line = m_model->GetLineOfRow (row);



    if (list != m_list)
    {
        return false;
    }

    items.push_back ({ L"Copy",  [this] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), m_list->GetSelectionText()); } });
    items.push_back ({ L"Paste", [this] { Paste(); } });

    //  The line's breakpoint rows, as the disassembly's are.
    if (line.has_value())
    {
        const DebuggerViewSnapshot  * snapshot = m_latest.Get();
        std::optional<int>            id       = FindBreakpoint (*line);
        std::optional<bool>           enabled;



        for (const DebuggerViewSnapshot::BreakpointLine & bp : (snapshot != nullptr && id.has_value()) ? snapshot->breakpoints : std::vector<DebuggerViewSnapshot::BreakpointLine>())
        {
            enabled = (bp.id == *id) ? std::optional<bool> (bp.enabled) : enabled;
        }

        items.push_back (PaneMenu::MakeSeparator());
        PaneMenu::AddBreakpointRows (items, enabled,
                                     [this, at = *line] { ToggleBreakpoint (at); },
                                     [this, bp = id.value_or (-1)] (bool on)
                                     {
                                         m_paneCommands.RunAction (BreakpointActions::GetBreakpointStep ({ BreakpointStep::Kind::Actions,
                                                                                                 { BreakpointActions::GetEnableBreakpoint (bp, on, m_latest.GetMode()) }, {} }));
                                     },
                                     [this, at = *line] { ToggleBreakpoint (at); });
    }

    items.push_back (PaneMenu::MakeSeparator());
    items.push_back ({ L"Load BASIC program...", [this] { LoadPicked(); } });
    items.push_back ({ L"Save BASIC program...", [this] { Save(); } });
    items.push_back ({ L"Clear BASIC program...", [this] { Clear(); } });

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::ShowLine
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::ShowLine (Word line, bool isFocused)
{
    if (isFocused)
    {
        m_panePlaces.OpenPane (DebuggerLayout::kBasicProgram, true);
    }
    else
    {
        m_panePlaces.OpenPane (DebuggerLayout::kBasicProgram, false);
    }

    m_model->ShowLine (line);
    m_pendingLine = line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::OnMappedAction
//
//  With the keys in the list a step is the interpreter's (FR-174): step into
//  runs to the next statement, step over to the next line, and step out to
//  the statement after the newest GOSUB returns.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicProgramController::OnMappedAction (DebuggerKeySchemes::Action action, IDxuiControl * focused)
{
    std::optional<DebugVerb>  verb;



    if (focused != m_list)
    {
        return false;
    }

    switch (action)
    {
    case DebuggerKeySchemes::Action::StepInto: verb = DebugVerb::BasicStep;     break;
    case DebuggerKeySchemes::Action::StepOver: verb = DebugVerb::BasicStepLine; break;
    case DebuggerKeySchemes::Action::StepOut:  verb = DebugVerb::BasicStepOut;  break;
    default:                                                                    break;
    }

    if (!verb.has_value())
    {
        return false;
    }

    m_paneCommands.RunAction (RunActions::GetBasicStep (*verb, m_latest.GetMode()));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::GetListingFilterLabel
//
//  The file dialogs' first filter, for the machine's BASIC.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BasicProgramController::GetListingFilterLabel() const
{
    const DebuggerViewSnapshot  * snapshot   = m_latest.Get();
    bool                          isBusiness = snapshot != nullptr && snapshot->basic.has_value() && snapshot->basic->dialect == "Business BASIC";



    return isBusiness ? L"Business BASIC listings" : L"Applesoft BASIC listings";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::LoadPicked
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::LoadPicked()
{
    HRESULT                hr     = S_OK;
    FileDialogSpec         spec;
    std::filesystem::path  chosen;
    bool                   picked = false;



    spec.filters = { { GetListingFilterLabel(), L"*.bas" }, { L"Text files", L"*.txt" }, { L"All files", L"*.*" } };

    hr = DebuggerFilePicker::PickToOpen (m_windowHost, m_paneRouting.GetOwnerHwnd(), "basic", spec, chosen, picked);
    CHR (hr);

    BAIL_OUT_IF (!picked, S_OK);

    Load (chosen.wstring());

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::Load
//
//  A program in memory is replaced only once the user confirms; with a
//  known empty one, the question is skipped.
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::Load (const std::wstring & path, const std::wstring & label)
{
    const DebuggerViewSnapshot  * snapshot     = m_latest.Get();
    bool                          isKnownEmpty = snapshot != nullptr && snapshot->basic.has_value() && (!snapshot->basic->hasProgram || snapshot->basic->lines.empty());
    std::wstring                  name         = label.empty() ? std::filesystem::path (path).filename().wstring() : label;



    if (!isKnownEmpty &&
        m_paneDialogs.ShowMessageBox (m_paneRouting.GetOwnerHwnd(), std::format (L"Replace the BASIC program in memory with {}?", name), L"Load BASIC program", MB_YESNO | MB_ICONQUESTION) != IDYES)
    {
        return;
    }

    m_paneCommands.RunAction (SessionActions::GetLoadBasic (SourcePathList::WideToUtf8 (path), m_latest.GetMode()));
    m_panePlaces.OpenPane (DebuggerLayout::kBasicProgram, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::Paste
//
//  The clipboard's text, written to a file in the temporary folder and loaded
//  from there, as a listing the user picks is.
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::Paste()
{
    std::wstring           text;
    std::filesystem::path  path;
    std::error_code        error;
    std::ofstream          file;



    if (!DxuiClipboard::GetText (m_paneRouting.GetOwnerHwnd(), text) || text.find_first_not_of (L" \t\r\n") == std::wstring::npos)
    {
        return;
    }

    path = std::filesystem::temp_directory_path (error) / L"Casso pasted listing.bas";

    if (error)
    {
        return;
    }

    file.open (path, std::ios::binary | std::ios::trunc);
    file << TextEncoding::WideToNarrow (text);
    file.close();

    if (file.fail())
    {
        return;
    }

    Load (path.wstring(), L"the pasted listing");
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::Save
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::Save()
{
    HRESULT                hr     = S_OK;
    FileDialogSpec         spec;
    std::filesystem::path  chosen;
    bool                   picked = false;



    BAIL_OUT_IF (m_windowHost == nullptr, S_OK);

    spec.filters          = { { GetListingFilterLabel(), L"*.bas" }, { L"All files", L"*.*" } };
    spec.defaultExtension = L"bas";
    spec.defaultFileName  = L"program.bas";

    hr = DebuggerFilePicker::PickToSave (m_windowHost, m_paneRouting.GetOwnerHwnd(), "basic", spec, chosen, picked);
    CHR (hr);

    BAIL_OUT_IF (!picked, S_OK);

    m_paneCommands.RunAction (SessionActions::GetSaveBasic (SourcePathList::WideToUtf8 (chosen.wstring()), m_latest.GetMode()));

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramController::Clear
//
////////////////////////////////////////////////////////////////////////////////

void BasicProgramController::Clear()
{
    const DebuggerViewSnapshot  * snapshot     = m_latest.Get();
    bool                          isKnownEmpty = snapshot != nullptr && snapshot->basic.has_value() && (!snapshot->basic->hasProgram || snapshot->basic->lines.empty());



    if (!isKnownEmpty &&
        m_paneDialogs.ShowMessageBox (m_paneRouting.GetOwnerHwnd(), L"Clear the BASIC program in memory?", L"Clear BASIC program", MB_YESNO | MB_ICONQUESTION) != IDYES)
    {
        return;
    }

    m_paneCommands.RunAction (SessionActions::GetClearBasic (m_latest.GetMode()));
    m_panePlaces.OpenPane (DebuggerLayout::kBasicProgram, true);
}
