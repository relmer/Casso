#include "Pch.h"

#include "Ui/Debugger/Panes/SoftRegistersPane.h"

#include "Core/TextEncoding.h"
#include "Debugger/CSoftRegisters.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerPaneLook.h"
#include "Ui/Debugger/DensePaneList.h"
#include "Ui/Debugger/IDebuggerWindowHost.h"
#include "Ui/Debugger/LatestSnapshot.h"
#include "Ui/Debugger/MemoryActions.h"
#include "Ui/Debugger/PaneBarSlot.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/TextDialog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::SoftRegistersPane
//
////////////////////////////////////////////////////////////////////////////////

SoftRegistersPane::SoftRegistersPane (const DebuggerPaneParts & parts) :
    m_paneWindow   (parts.window),
    m_paneScaler   (parts.scaler),
    m_windowHost   (parts.windowHost),
    m_paneLayout   (parts.layout),
    m_paneRouting  (parts.routing),
    m_paneBars     (parts.bars),
    m_paneTips     (parts.tips),
    m_paneFocus    (parts.focus),
    m_paneReplies  (parts.replies),
    m_paneCommands (parts.commands),
    m_latest       (parts.latest),
    m_look         (parts.look),
    m_id           (DebuggerLayout::kSoftRegisters),
    m_slot         (std::make_unique<DebuggerPaneFrame> (L"Imaginary registers view"))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::~SoftRegistersPane
//
////////////////////////////////////////////////////////////////////////////////

SoftRegistersPane::~SoftRegistersPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::GetViewMenuRank
//
//  The View menu has a row for the pane while C debug info is loaded.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> SoftRegistersPane::GetViewMenuRank (const DebuggerViewSnapshot * snapshot) const
{
    bool  hasInfo = snapshot != nullptr ? snapshot->cInfo != nullptr : m_visibility.HasInfo();



    return hasInfo ? DebuggerLayout::GetViewMenuRank (m_id) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::CreateControls
//
//  The segmented control is created after the grid, so it paints over it.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegistersPane::CreateControls()
{
    m_grid     = m_paneWindow.CreateChild<SoftRegisterGrid>();
    m_segments = m_paneWindow.CreateChild<DxuiSegmentedControl>();

    //  Tab goes to the segmented control and then to the grid, whatever else is beside them.
    m_segments->SetTabAnchor (m_grid);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::CreateOverlays
//
//  The value box, drawn over its cell.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegistersPane::CreateOverlays()
{
    m_editor = m_paneWindow.CreateChild<DxuiTextInput>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::Configure
//
//  The choice of view is the saved one, or Both when none was saved.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegistersPane::Configure()
{
    int  saved = (m_windowHost != nullptr) ? m_windowHost->GetDebuggerSoftRegisterView() : -1;



    m_view = SoftRegisterLayout::GetViewAt (saved);

    m_segments->SetSegments ({ L"RC (8-bit)", L"RS (16-bit)", L"Both" });
    m_segments->SetSelected (SoftRegisterLayout::GetSegmentOf (m_view));
    m_segments->SetOnChange ([this] (int segment) { SetView (segment); });
    m_segments->SetVisible  (false);

    m_grid->SetOnActivate ([this] (size_t index) { BeginEdit (index); });
    m_grid->SetTipFn      ([this] (POINT clientPx, DxuiTip & tip) { return m_paneRouting.IsRoutable (m_grid) && m_grid->TryGetTipAt (clientPx, tip); });

    m_editor->SetVisible   (false);
    m_editor->SetOverText  (true);
    m_editor->SetHwnd      (m_paneRouting.GetOwnerHwnd());
    m_editor->SetMaxLength (kRsEditChars);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::AddToDock
//
//  The slot the segmented control is placed over, above the grid.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegistersPane::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (GetTitle());
    m_frame->AddPart (m_slot.get(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart (m_grid);

    dock.AddPane (m_id, GetTitle(), m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * SoftRegistersPane::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> SoftRegistersPane::GetControls() const
{
    return { m_slot.get(), m_grid, m_editor, m_segments };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::RequestClose
//
//  A closed pane stays closed until the next ELF file loads.
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegistersPane::RequestClose()
{
    m_visibility.Close();

    m_paneLayout.RelayoutDock();
    m_paneLayout.UpdateWindowMenus();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::SetView
//
//  A choice is saved with the debugger's other settings.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegistersPane::SetView (int segment)
{
    m_view = SoftRegisterLayout::GetViewAt (segment);

    if (m_segments->GetSelected() != SoftRegisterLayout::GetSegmentOf (m_view))
    {
        m_segments->SetSelected (SoftRegisterLayout::GetSegmentOf (m_view));
    }

    if (m_windowHost != nullptr)
    {
        m_windowHost->SetDebuggerSoftRegisterView (SoftRegisterLayout::GetSegmentOf (m_view));
    }

    RebuildCells();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::RebuildCells
//
//  A register changed since the last stop has the color of a changed value
//  in the Registers pane and a changed-value tip. RS0 also has a tip, since
//  its cell is too narrow for those words; a changed RS0 has both, on
//  separate lines.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegistersPane::RebuildCells()
{
    const StopChanges                  & changes = m_latest.GetStopChanges();
    std::vector<SoftRegisterGrid::Cell>  cells;



    m_shownRows = SoftRegisterLayout::GetShownRows (m_registers, m_view);

    for (size_t index : m_shownRows)
    {
        const DebuggerViewSnapshot::RegisterRow  & row  = m_registers[index];
        SoftRegisterGrid::Cell                     cell;



        cell.index     = index;
        cell.text      = SoftRegisterLayout::GetCellText (row);
        cell.isChanged = changes.IsChanged ("R:" + row.name);

        cell.tip = SoftRegisterLayout::GetCellTip (row.name, cell.isChanged, ColorLegend::GetText (ColorLegend::Meaning::Changed));

        cells.push_back (std::move (cell));
    }

    m_grid->SetChangedArgb (m_look.GetTextColors().changed);
    m_grid->SetCells (std::move (cells));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::Apply
//
//  The pane's visibility follows the snapshot's C debug info, and the dock
//  lays out again when it changes.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegistersPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    bool  isChanged = m_visibility.Apply (snapshot);



    m_isPaused  = snapshot.isPaused;
    m_pc        = snapshot.pc;
    m_cycles    = snapshot.cycles;
    m_registers = snapshot.softRegisters;

    m_history.OnSnapshot (snapshot.isPaused, snapshot.pc, snapshot.cycles);

    if (m_editIndex.has_value() && *m_editIndex >= m_registers.size())
    {
        EndEdit (false);
    }

    RebuildCells();

    if (isChanged)
    {
        m_paneLayout.RelayoutDock();
        m_paneLayout.UpdateWindowMenus();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::SetTextZoom
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegistersPane::SetTextZoom (float zoom)
{
    m_zoom = zoom;

    m_grid->SetTextZoom (zoom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::Tick
//
//  The segmented control's pill slides over a few frames.
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegistersPane::Tick (int64_t nowMs)
{
    m_segments->Tick (nowMs);
    m_grid->Tick (nowMs);

    return m_segments->WantsTick();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::PlaceBar
//
//  The segmented control is visible while its slot is, over the slot's left
//  end, in the window the pane is in and clipped to the slot.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegistersPane::PlaceBar()
{
    bool          isShown = m_segments != nullptr && m_slot->IsVisible();
    DxuiWindow  * host    = nullptr;
    RECT          slot    = {};
    RECT          strip   = {};
    int           inset   = 0;
    int           width   = 0;
    int           height  = 0;
    int           top     = 0;



    if (m_segments == nullptr)
    {
        return;
    }

    m_segments->SetVisible (isShown);

    //  A hidden control has no focus, or it would go on taking the keys;
    //  they go back to the command line.
    if (!isShown)
    {
        if (m_paneFocus.GetFocusedControl() == m_segments)
        {
            m_paneFocus.FocusDefault();
        }

        m_segments->SetFocused (false);
        return;
    }

    host   = m_paneBars.GetPaneWindow (m_id);
    slot   = m_slot->GetBounds();
    strip  = m_paneBars.GetBarStrip (m_id, slot);
    inset  = DxuiPaneMetrics::GetContentTextInsetPx (m_paneScaler);
    width  = (std::min) (m_segments->GetMinWidthPx (m_paneScaler), (int) (strip.right - strip.left) - inset);
    height = (std::min) (m_paneScaler.ToPx (kSegmentHeightDip), (int) (strip.bottom - strip.top));
    top    = strip.top + ((strip.bottom - strip.top) - height) / 2;

    m_segments->Layout (RECT { strip.left + inset, top, strip.left + inset + (std::max) (width, 0), top + height }, m_paneScaler);
    host->SetChildClip (m_segments, slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::RouteBarMouse
//
//  The segmented control takes the pointer over it, from the window the pane
//  is in. A press focuses it, so its keys work.
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegistersPane::RouteBarMouse (const DxuiMouseEvent & ev)
{
    bool  isOver = m_segments != nullptr && m_segments->IsVisible() && m_paneRouting.IsBarRouted (m_id) &&
                   DxuiDockSite::Contains (m_segments->GetBounds(), ev.positionDip);



    if (!isOver)
    {
        if (m_segments != nullptr && m_segments->GetHoverIndex() >= 0)
        {
            m_segments->SetMouseHover (-1, -1);
        }

        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        m_paneFocus.FocusControl (m_segments);
    }

    m_paneTips.UpdateTooltip (ev.positionDip);

    return m_segments->OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::RouteContentMouse
//
//  The grid takes the pointer over it; a press focuses it.
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegistersPane::RouteContentMouse (const DxuiMouseEvent & ev)
{
    bool  isOver = m_grid != nullptr && m_grid->IsVisible() && m_paneRouting.IsRoutable (m_grid) &&
                   DxuiDockSite::Contains (m_grid->GetBounds(), ev.positionDip);



    if (!isOver && !(m_grid != nullptr && ev.kind == DxuiMouseEventKind::Up))
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        m_paneFocus.FocusControl (m_grid);
    }

    if (isOver || ev.kind == DxuiMouseEventKind::Up)
    {
        bool  isHandled = m_grid->OnMouse (ev);

        m_paneLayout.Repaint();
        return isHandled;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::TryGetRegisterByte
//
//  The value of an RC register, from the snapshot's row.
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegistersPane::TryGetRegisterByte (const std::string & name, Byte & value) const
{
    for (const DebuggerViewSnapshot::RegisterRow & row : m_registers)
    {
        Word  parsed = 0;

        if (row.name == name && TextDialog::TryParseHexWord (TextEncoding::NarrowToWide (row.value), parsed) && parsed <= 0xFF)
        {
            value = (Byte) parsed;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::BeginEdit
//
//  Only a paused machine takes an edit. The box is in the grid's face and
//  size, over the cell's digits, with the digits in it selected so typing
//  replaces them.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegistersPane::BeginEdit (size_t index)
{
    const std::vector<SoftRegisterGrid::Cell>  & cells    = m_grid->GetCells();
    int                                          position = -1;
    RECT                                         value    = {};
    bool                                         isWord   = false;



    if (index >= m_registers.size())
    {
        return;
    }

    if (!m_isPaused)
    {
        m_paneReplies.ShowPaneReply (GetId(), { "Pause the machine to edit its registers." }, false);
        return;
    }

    for (size_t i = 0; i < cells.size(); i++)
    {
        if (cells[i].index == index)
        {
            position = (int) i;
        }
    }

    if (position < 0 || !m_grid->TryGetValueRect (position, value))
    {
        return;
    }

    if (m_editIndex.has_value())
    {
        EndEdit (false);
    }

    isWord        = CSoftRegisters::IsWordName (m_registers[index].name);
    m_editIndex   = index;

    m_editor->SetTextRenderer (m_paneWindow.GetTextRenderer());
    m_editor->SetFont         (DxuiTheme::kMonoFace, DensePaneList::kFontDip * m_zoom);
    m_editor->SetMaxLength    (isWord ? kRsEditChars : kRcEditChars);
    m_editor->SetText         (TextEncoding::NarrowToWide (m_registers[index].value));
    m_editor->Layout          (value, m_paneScaler);
    m_editor->SetVisible      (true);
    m_paneFocus.FocusControl  (m_editor);
    m_editor->SelectAll();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::EndEdit
//
//  A click anywhere else commits what was typed. What is not hex, or is more
//  than a byte for an RC register, is dropped. An RC edit is a step of the
//  pane's undo; an RS edit is written by R and is not.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegistersPane::EndEdit (bool isCommitted)
{
    Word          typed  = 0;
    Byte          before = 0;
    bool          isHex  = false;
    bool          isWord = false;
    std::string   name;



    if (!m_editIndex.has_value())
    {
        return;
    }

    name   = (*m_editIndex < m_registers.size()) ? m_registers[*m_editIndex].name : std::string();
    isWord = CSoftRegisters::IsWordName (name);
    isHex  = TextDialog::TryParseHexWord (m_editor->GetText(), typed);

    m_editIndex.reset();
    m_editor->SetVisible (false);
    m_paneFocus.FocusControl (m_grid);
    m_paneLayout.Repaint();

    if (!isCommitted || !isHex || name.empty())
    {
        return;
    }

    if (isWord)
    {
        m_paneCommands.RunAction (MemoryActions::GetSetRegister (name, typed, m_latest.GetMode()));
    }
    else if (typed <= 0xFF && TryGetRegisterByte (name, before))
    {
        m_history.Record (name, before, (Byte) typed, m_pc, m_cycles);
        m_paneCommands.RunAction (MemoryActions::GetSetRegister (name, typed, m_latest.GetMode()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::Undo
//
//  The pane's last edit taken back, or with `redo` made again, while the
//  machine is at the stop it was made at.
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegistersPane::Undo (bool redo)
{
    std::optional<DebuggerAction>  action = redo ? m_history.TryRedo (m_latest.GetMode()) : m_history.TryUndo (m_latest.GetMode());



    if (action.has_value())
    {
        m_paneCommands.RunAction (*action);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::RouteEditMouse
//
//  The box being edited takes the pointer while it is over the box; a press
//  or a wheel anywhere else commits the edit and passes the event on.
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegistersPane::RouteEditMouse (const DxuiMouseEvent & ev)
{
    if (!m_editIndex.has_value())
    {
        return false;
    }

    if (DxuiDockSite::Contains (m_editor->GetBounds(), ev.positionDip))
    {
        m_editor->OnMouse (ev);
        m_paneLayout.Repaint();
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Wheel)
    {
        EndEdit (true);
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegistersPane::RouteEditKey
//
//  The box being edited takes every key: Enter commits what was typed, and
//  Escape cancels the edit. In the grid, Ctrl+Z and Ctrl+Y undo and redo the
//  pane's edits.
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegistersPane::RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused)
{
    if (m_editIndex.has_value())
    {
        if (ev.kind == DxuiKeyEventKind::Down && (ev.vk == VK_RETURN || ev.vk == VK_ESCAPE))
        {
            EndEdit (ev.vk == VK_RETURN);
        }
        else
        {
            m_editor->OnKey (ev);
        }

        m_paneLayout.RepaintLater();
        return true;
    }

    if (focused == m_grid && ev.kind == DxuiKeyEventKind::Down && ev.ctrl && !ev.alt && (ev.vk == 'Z' || ev.vk == 'Y'))
    {
        Undo (ev.vk == 'Y');
        return true;
    }

    return false;
}
