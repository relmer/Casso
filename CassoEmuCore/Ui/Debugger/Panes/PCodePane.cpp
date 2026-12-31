#include "Pch.h"

#include "Ui/Debugger/Panes/PCodePane.h"

#include "Core/TextEncoding.h"
#include "Debugger/Pascal/PascalView.h"
#include "Ui/Debugger/BreakpointActions.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerPaneLook.h"
#include "Ui/Debugger/DensePaneList.h"
#include "Ui/Debugger/LatestSnapshot.h"
#include "Ui/Debugger/CodeMargins.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/PaneMenuRows.h"
#include "Ui/Debugger/Panes/PascalLabelMenu.h"
#include "Ui/Debugger/PascalSourcePlaces.h"
#include "Ui/Debugger/RunActions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::PCodePane
//
////////////////////////////////////////////////////////////////////////////////

PCodePane::PCodePane (const DebuggerPaneParts & parts) :
    m_paneWindow   (parts.window),
    m_paneLayout   (parts.layout),
    m_paneRouting  (parts.routing),
    m_panePlaces   (parts.places),
    m_paneNavigator (parts.navigator),
    m_paneCommands (parts.commands),
    m_paneDialogs  (parts.dialogs),
    m_latest       (parts.latest),
    m_look         (parts.look),
    m_id           (DebuggerLayout::kPCode)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::~PCodePane
//
////////////////////////////////////////////////////////////////////////////////

PCodePane::~PCodePane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetViewMenuRank
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> PCodePane::GetViewMenuRank (const DebuggerViewSnapshot * snapshot) const
{
    bool  hasProgram = (snapshot != nullptr) ? snapshot->hasPascal : m_visibility.HasProgram();



    return hasProgram ? DebuggerLayout::GetViewMenuRank (m_id) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::CreateControls()
{
    m_heading = m_paneWindow.CreateChild<DxuiLabel>();
    m_list    = m_paneWindow.CreateChild<DxuiListView>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::Configure()
{
    m_heading->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_list->SetColumns ({ { L"",        CodeMargins::kGlyphDip, false, DxuiTextHAlign::Left },
                          { L"Offset",  0,                      false, DxuiTextHAlign::Left },
                          { L"Bytes",   0,                      false, DxuiTextHAlign::Left },
                          { L"P-code",  0,                      false, DxuiTextHAlign::Left },
                          { L"Operand", 0,                      true,  DxuiTextHAlign::Left } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::AddToDock
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (GetTitle());
    m_frame->AddPart (m_heading, [] (int, const DxuiDpiScaler & scaler) { return scaler.ToPx (kHeadingDip); },
                      [this] { return !m_heading->GetText().empty(); });
    m_frame->AddPart (m_list);
    m_frame->SetPartTextAligned (m_heading);

    dock.AddPane (m_id, GetTitle(), m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * PCodePane::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::RequestClose
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::RequestClose()
{
    m_visibility.Close();
    m_paneLayout.RelayoutDock();
    m_paneLayout.UpdateWindowMenus();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::Apply
//
//  The marked instruction is scrolled into view at each stop, and when another
//  frame is selected.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::Apply (const DebuggerViewSnapshot & snapshot)
{
    bool            isChanged  = m_visibility.Apply (snapshot.hasPascal);
    bool            hadHeading = !m_heading->GetText().empty();
    bool            isNewStop  = snapshot.isPaused && (!m_wasPaused || snapshot.cycles != m_cycles);
    PascalPosition  before     = m_position;



    if (isNewStop || m_frameIndex != snapshot.pascalFrame)
    {
        m_shown.reset();
    }

    if (snapshot.isPaused)
    {
        m_frameIndex = snapshot.pascalFrame;
        ReadLines (snapshot);
        m_cycles = snapshot.cycles;
    }

    ShowRows (snapshot);
    m_wasPaused = snapshot.isPaused;

    if (snapshot.isPaused && m_markedRow >= 0 && (isNewStop || before != m_position))
    {
        m_list->SetSelectedRow (m_markedRow);
    }

    if (isChanged || hadHeading != !m_heading->GetText().empty())
    {
        m_paneLayout.RelayoutDock();
        m_paneLayout.UpdateWindowMenus();
    }

    if (isNewStop)
    {
        ComeForward (snapshot);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ComeForward
//
//  While steps go by p-code instruction, the pane comes forward at the end of
//  one. The focus does not move.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ComeForward (const DebuggerViewSnapshot & snapshot)
{
    if (m_visibility.IsShown() && snapshot.stopReason == StopReason::PascalStep && snapshot.GetStepUnit() == StepUnit::PCode)
    {
        m_panePlaces.OpenPane (m_id, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ReadLines
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ReadLines (const DebuggerViewSnapshot & snapshot)
{
    const PascalView          * view    = snapshot.pascalView.get();
    const PascalFrameView     * frame   = (view != nullptr && snapshot.pascalFrame < view->frames.size()) ? &view->frames[snapshot.pascalFrame] : nullptr;
    const PascalSegmentView   * segment = nullptr;
    const PascalCodeProcedure * code    = nullptr;



    m_lines.clear();
    m_note.clear();
    m_markedRow = -1;
    m_position  = (frame != nullptr) ? frame->position : PascalPosition();

    if (frame == nullptr)
    {
        m_heading->SetText (L"");
        return;
    }

    m_position = m_shown.value_or (frame->position);
    segment    = view->FindSegment (m_position.segment);
    segment    = (segment != nullptr && segment->code->hash == m_position.segmentHash) ? segment : nullptr;
    code       = (segment != nullptr) ? segment->code->FindProcedure (m_position.procedure) : nullptr;

    SetHeading (frame, segment);

    if (code == nullptr || code->isDamaged)
    {
        m_note = L"The code of the procedure is not in memory.";
        return;
    }

    if (code->isAssembly)
    {
        m_note = L"This procedure is 6502 code. It is in the Disassembly pane.";
        return;
    }

    segment->code->GetInstructions (m_position.procedure, m_lines);

    if (!m_shown.has_value() || (m_shown->procedure == frame->position.procedure && m_shown->segment == frame->position.segment))
    {
        m_markedRow = FindRow (frame->position.offset);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::SetHeading
//
//  A procedure that was gone to has its identifier in the text the source view
//  opens, when that has one.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::SetHeading (const PascalFrameView * frame, const PascalSegmentView * segment)
{
    std::string  segmentName   = frame->segmentName;
    std::string  procedureName = frame->procedureName;



    if (m_shown.has_value())
    {
        segmentName   = (segment != nullptr) ? segment->name : std::format ("segment {}", m_position.segment);
        procedureName = std::format ("procedure {}", m_position.procedure);

        if (m_latest.Get() != nullptr)
        {
            procedureName = PascalSourcePlaces::FindProcedure (*m_latest.Get(), m_position).value_or (procedureName);
        }
    }

    m_heading->SetText (TextEncoding::NarrowToWide (std::format ("{}, {}", segmentName, procedureName)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::FindRow
//
////////////////////////////////////////////////////////////////////////////////

int PCodePane::FindRow (int offset) const
{
    auto  found = std::ranges::find_if (m_lines, [offset] (const PCodeLine & line) { return !line.isCase && (int) line.offset == offset; });



    return (found != m_lines.end()) ? (int) (found - m_lines.begin()) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ShowPosition
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ShowPosition (const PascalPosition & position)
{
    int  row = -1;



    if (m_latest.Get() == nullptr || m_latest.Get()->pascalView == nullptr)
    {
        return;
    }

    m_shown = position;
    ReadLines (*m_latest.Get());
    ShowRows  (*m_latest.Get());
    row = FindRow (position.offset);

    if (row >= 0)
    {
        m_list->SetSelectedRow (row);
    }

    m_paneLayout.RelayoutDock();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GoToSource
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::GoToSource (int row)
{
    std::optional<PascalSourcePlaces::Line>  line;



    if (m_latest.Get() == nullptr || row < 0 || row >= (int) m_lines.size() || m_lines[(size_t) row].isCase)
    {
        return;
    }

    line = PascalSourcePlaces::FindLine (*m_latest.Get(), GetPosition (row));

    if (line.has_value())
    {
        m_paneNavigator.OpenSource (line->file, line->line);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ShowRows
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ShowRows (const DebuggerViewSnapshot & snapshot)
{
    std::shared_ptr<const DxuiIconImage>          enabledIcon  = m_look.GetBreakpointIcon (true);
    std::shared_ptr<const DxuiIconImage>          disabledIcon = m_look.GetBreakpointIcon (false);
    std::vector<std::vector<DxuiListView::Cell>>  rows;



    for (size_t i = 0; i < m_lines.size(); i++)
    {
        const PCodeLine                             & line       = m_lines[i];
        const DebuggerViewSnapshot::BreakpointLine  * breakpoint = FindBreakpoint (snapshot, (int) i);
        std::shared_ptr<const DxuiIconImage>          dot        = (breakpoint == nullptr) ? nullptr : breakpoint->enabled ? enabledIcon : disabledIcon;
        std::vector<DxuiListView::Cell>               cells (5);
        std::wstring                                  bytes;



        for (Byte value : line.bytes)
        {
            bytes += std::format (L"{}{:02X}", bytes.empty() ? L"" : L" ", value);
        }

        cells[kGutterColumn].icon = ((int) i == m_markedRow) ? m_look.GetPcIcon (dot)
                                  : (dot != nullptr)         ? dot
                                  : ((int) i == m_hoverRow)  ? m_look.GetHoverBreakpointIcon()
                                  :                            nullptr;
        cells[1].text = std::to_wstring (line.offset);
        cells[2].text = bytes;
        cells[3].text = TextEncoding::NarrowToWide (line.mnemonic);
        cells[4].text = TextEncoding::NarrowToWide (line.operand);

        if ((int) i == m_markedRow)
        {
            for (DxuiListView::Cell & cell : cells)
            {
                cell.background = m_look.GetTextColors().pcRow;
            }
        }

        rows.push_back (std::move (cells));
    }

    if (!m_note.empty())
    {
        rows.push_back ({ DxuiListView::Cell { m_note, true } });
        rows.back()[0].spansRow = true;
    }

    m_list->SetRows (std::move (rows));
    DensePaneList::FitColumnsWhilePaused (m_list, snapshot.isPaused, m_fittedText);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetPosition
//
////////////////////////////////////////////////////////////////////////////////

PascalPosition PCodePane::GetPosition (int row) const
{
    PascalPosition  position = m_position;



    position.offset = (int) m_lines[(size_t) row].offset;
    return position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::FindBreakpoint
//
//  A breakpoint on a variable has the position of its procedure, which isn't
//  where it stops.
//
////////////////////////////////////////////////////////////////////////////////

const DebuggerViewSnapshot::BreakpointLine * PCodePane::FindBreakpoint (const DebuggerViewSnapshot & snapshot, int row) const
{
    PascalPosition  position;



    if (row < 0 || row >= (int) m_lines.size() || m_lines[(size_t) row].isCase)
    {
        return nullptr;
    }

    position = GetPosition (row);

    for (const DebuggerViewSnapshot::BreakpointLine & bp : snapshot.breakpoints)
    {
        PascalPosition  other;



        if (!bp.info.pascalSpec.has_value() || !bp.info.pascalSpec->hasPosition || bp.info.kind == BreakpointKind::PascalChange)
        {
            continue;
        }

        other             = bp.info.pascalSpec->position;
        other.segmentHash = other.segmentHash.empty() ? position.segmentHash : other.segmentHash;

        if (other == position)
        {
            return &bp;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ToggleBreakpoint
//
//  One step that the Breakpoints pane can undo.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ToggleBreakpoint (int row)
{
    const DebuggerViewSnapshot                  * snapshot = m_latest.Get();
    const DebuggerViewSnapshot::BreakpointLine  * found    = nullptr;
    DebuggerAction                                action;
    BreakpointDefinition                          definition;
    PascalBreakSpec                               spec;



    if (snapshot == nullptr || row < 0 || row >= (int) m_lines.size() || m_lines[(size_t) row].isCase)
    {
        return;
    }

    found              = FindBreakpoint (*snapshot, row);
    spec.hasPosition   = true;
    spec.position      = GetPosition (row);
    definition.type    = BreakpointDefinition::Type::PascalPlace;
    definition.address = spec.Format();
    action             = (found != nullptr) ? BreakpointActions::GetClearBreakpoint (found->id, m_latest.GetMode())
                                            : BreakpointActions::GetDefineBreakpoint (definition, m_latest.GetMode());

    m_paneCommands.RunAction (BreakpointActions::GetBreakpointStep ({ BreakpointStep::Kind::Actions, { action }, {} }));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::AddMenuItems
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    const DebuggerViewSnapshot                  * snapshot = m_latest.Get();
    const DebuggerViewSnapshot::BreakpointLine  * found    = nullptr;
    std::optional<DebugAddress>                   address;
    std::optional<bool>                           enabled;
    int                                           id       = 0;



    if (list != m_list)
    {
        return false;
    }

    items.push_back ({ L"Copy", [this] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), m_list->GetSelectionText()); } });

    if (snapshot == nullptr || row < 0 || row >= (int) m_lines.size() || m_lines[(size_t) row].isCase)
    {
        return true;
    }

    address = PascalSourcePlaces::FindAddress (*snapshot, GetPosition (row));

    if (PascalSourcePlaces::FindLine (*snapshot, GetPosition (row)).has_value())
    {
        items.push_back ({ L"Go to Pascal source", [this, row] { GoToSource (row); } });
    }

    if (address.has_value())
    {
        PaneMenuRows::AddBookmark (m_latest, m_paneCommands, address->GetAddress(), items, address->GetWord());
    }

    PascalLabelMenu::AddItem (items, m_paneDialogs, m_paneCommands, m_latest, PascalLabelChoices::FindProcedure (*snapshot, m_position));

    found = FindBreakpoint (*snapshot, row);

    if (found != nullptr)
    {
        enabled = found->enabled;
        id      = found->id;
    }

    items.push_back (PaneMenu::MakeSeparator());
    PaneMenu::AddBreakpointRows (items, enabled,
                                 [this, row] { ToggleBreakpoint (row); },
                                 [this, id] (bool on)
                                 {
                                     m_paneCommands.RunAction (BreakpointActions::GetBreakpointStep ({ BreakpointStep::Kind::Actions,
                                                                                             { BreakpointActions::GetEnableBreakpoint (id, on, m_latest.GetMode()) }, {} }));
                                 },
                                 [this, row] { ToggleBreakpoint (row); });

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetFocusAddress
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebugAddress> PCodePane::GetFocusAddress (const IDxuiControl * focused) const
{
    int  row = m_list->GetSelectedRow();



    if (focused != m_list || m_latest.Get() == nullptr || row < 0 || row >= (int) m_lines.size() || m_lines[(size_t) row].isCase)
    {
        return std::nullopt;
    }

    return PascalSourcePlaces::FindAddress (*m_latest.Get(), GetPosition (row));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::OnMappedAction
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::OnMappedAction (DebuggerKeySchemes::Action action, IDxuiControl * focused)
{
    if (focused == m_list && action == DebuggerKeySchemes::Action::SwitchPascalView)
    {
        GoToSource (m_list->GetSelectedRow());
        return true;
    }

    if (focused == m_list && action == DebuggerKeySchemes::Action::LabelPascal && m_latest.Get() != nullptr)
    {
        PascalLabelMenu::Run (m_paneDialogs, m_paneCommands, m_latest, PascalLabelChoices::FindProcedure (*m_latest.Get(), m_position));
        return true;
    }

    if (focused != m_list || action != DebuggerKeySchemes::Action::ToggleBreakpoint)
    {
        return false;
    }

    ToggleBreakpoint (m_list->GetSelectedRow());
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetGutterRowAt
//
////////////////////////////////////////////////////////////////////////////////

int PCodePane::GetGutterRowAt (POINT clientPx) const
{
    RECT  bounds = m_list->GetBounds();
    int   x      = clientPx.x - bounds.left;
    int   row    = -1;



    if (clientPx.x < bounds.left || clientPx.x >= bounds.right || clientPx.y < bounds.top || clientPx.y >= bounds.bottom ||
        x + m_list->GetLeftPx() >= m_list->GetPaneLeadPx() + m_list->GetColumnEffectiveWidthPx (kGutterColumn))
    {
        return -1;
    }

    row = m_list->HitTestRow (x, clientPx.y - bounds.top);

    return (row >= 0 && row < (int) m_lines.size() && !m_lines[(size_t) row].isCase) ? row : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::SetHoverRow
//
//  The row under the pointer in the margin has the gray breakpoint that a click
//  would set.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::SetHoverRow (int row)
{
    if (row == m_hoverRow)
    {
        return;
    }

    m_hoverRow = row;

    if (m_latest.Get() != nullptr)
    {
        ShowRows (*m_latest.Get());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::RouteEarlyMouse
//
//  A press in the pane sets the step unit to p-code instructions, as a press in
//  a source document sets it to lines. One in the margin also sets or clears a
//  breakpoint.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::RouteEarlyMouse (const DxuiMouseEvent & ev)
{
    std::optional<DebuggerAction>  follow;
    bool                           isPress = ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left;
    int                            row     = -1;



    if (m_list == nullptr || !m_paneRouting.IsRoutable (m_list) || !m_list->IsVisible())
    {
        return false;
    }

    row = (ev.kind == DxuiMouseEventKind::Leave) ? -1 : GetGutterRowAt (ev.positionDip);

    if (!isPress)
    {
        SetHoverRow (row);
        return false;
    }

    if (DxuiDockSite::Contains (m_list->GetBounds(), ev.positionDip))
    {
        follow = RunActions::GetSteppingToFollow (m_latest.Get(), StepUnit::PCode);
    }

    if (follow.has_value())
    {
        m_paneCommands.RunAction (*follow);
    }

    if (row >= 0)
    {
        ToggleBreakpoint (row);
    }

    return row >= 0;
}
