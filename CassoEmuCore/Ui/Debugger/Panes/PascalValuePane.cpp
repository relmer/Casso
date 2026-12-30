#include "Pch.h"

#include "Ui/Debugger/Panes/PascalValuePane.h"

#include "Debugger/Pascal/PascalView.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DensePaneList.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/SessionActions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValuePane::PascalValuePane
//
////////////////////////////////////////////////////////////////////////////////

PascalValuePane::PascalValuePane (const DebuggerPaneParts & parts, std::wstring id, std::wstring title) :
    ValueEditPane  (parts, std::move (id), std::move (title), ColorLegend::Pane::Stack),
    m_paneLayout   (parts.layout),
    m_paneRouting  (parts.routing),
    m_paneCommands (parts.commands),
    m_latest       (parts.latest),
    m_look         (parts.look)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValuePane::~PascalValuePane
//
////////////////////////////////////////////////////////////////////////////////

PascalValuePane::~PascalValuePane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValuePane::GetViewMenuRank
//
//  The View menu has a row for the pane while a Pascal program is in memory.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> PascalValuePane::GetViewMenuRank (const DebuggerViewSnapshot * snapshot) const
{
    bool  hasProgram = (snapshot != nullptr) ? snapshot->hasPascal : m_visibility.HasProgram();



    return hasProgram ? DebuggerLayout::GetViewMenuRank (GetId()) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValuePane::Configure
//
//  A double-click or Enter on a row edits its word.
//
////////////////////////////////////////////////////////////////////////////////

void PascalValuePane::Configure()
{
    ValueEditPane::Configure();

    m_list->SetOnActivateRow ([this] (int row) { BeginEdit (row); });
    m_list->SetColumns (GetColumns());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValuePane::RequestClose
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValuePane::RequestClose()
{
    m_visibility.Close();
    m_paneLayout.RelayoutDock();
    m_paneLayout.UpdateWindowMenus();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValuePane::Apply
//
////////////////////////////////////////////////////////////////////////////////

void PascalValuePane::Apply (const DebuggerViewSnapshot & snapshot)
{
    const StopChanges                             & changes   = m_latest.GetStopChanges();
    std::vector<std::vector<DxuiListView::Cell>>    rows;
    bool                                            isChanged = m_visibility.Apply (snapshot.hasPascal);



    ValueEditPane::Apply (snapshot);
    m_rows = (snapshot.pascalView != nullptr) ? MakeRows (*snapshot.pascalView) : std::vector<Row>();

    for (const Row & row : m_rows)
    {
        DxuiListView::Cell  value = { row.value.has_value() ? std::format (L"{:04X}", *row.value) : row.text };



        if (!row.key.empty() && changes.IsChanged (row.key))
        {
            value.argb = m_look.GetTextColors().changed;
            value.tip  = ColorLegend::GetText (ColorLegend::Meaning::Changed);
        }

        rows.push_back ({ { row.label }, value });

        if (!row.note.empty())
        {
            rows.back().push_back ({ row.note });
        }
    }

    m_list->SetRows (std::move (rows));
    DensePaneList::FitColumnsWhilePaused (m_list, snapshot.isPaused, m_fittedText);
    m_history.OnSnapshot (snapshot.isPaused, snapshot.cycles);

    if (isChanged)
    {
        m_paneLayout.RelayoutDock();
        m_paneLayout.UpdateWindowMenus();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValuePane::GetEditWord
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> PascalValuePane::GetEditWord (int row) const
{
    return (row >= 0 && row < (int) m_rows.size() && !m_rows[(size_t) row].target.empty()) ? m_rows[(size_t) row].value : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValuePane::CommitWord
//
////////////////////////////////////////////////////////////////////////////////

void PascalValuePane::CommitWord (int row, Word typed)
{
    std::optional<Word>  value = GetEditWord (row);



    if (!value.has_value())
    {
        return;
    }

    m_history.Record (m_rows[(size_t) row].target, m_rows[(size_t) row].label, *value, typed, m_cycles);
    m_paneCommands.RunAction (SessionActions::GetPascalWrite (m_rows[(size_t) row].target, typed, m_latest.GetMode()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValuePane::AddMenuItems
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValuePane::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    if (list != m_list)
    {
        return false;
    }

    if (row >= 0 && row < (int) m_rows.size())
    {
        items.push_back ({ L"Copy", [this] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), m_list->GetSelectionText()); } });

        if (m_isPaused && GetEditWord (row).has_value())
        {
            items.push_back ({ L"Edit value", [this, row] { BeginEdit (row); } });
        }
    }

    AddUndoItems (items);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValuePane::RouteListKey
//
//  Ctrl+Z and Ctrl+Y undo and redo the pane's edits; F2 edits the selected word.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalValuePane::RouteListKey (const DxuiKeyEvent & ev)
{
    bool  isDown = ev.kind == DxuiKeyEventKind::Down && !ev.alt;



    if (isDown && ev.ctrl && (ev.vk == 'Z' || ev.vk == 'Y'))
    {
        Undo (ev.vk == 'Y');
        return true;
    }

    if (isDown && !ev.ctrl && ev.vk == VK_F2)
    {
        BeginEdit (m_list->GetSelectedRow());
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValuePane::Undo
//
////////////////////////////////////////////////////////////////////////////////

void PascalValuePane::Undo (bool redo)
{
    std::optional<DebuggerAction>  action = redo ? m_history.TryRedo (m_latest.GetMode()) : m_history.TryUndo (m_latest.GetMode());



    if (action.has_value())
    {
        m_paneCommands.RunAction (*action);
    }
}
