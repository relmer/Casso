#include "Pch.h"

#include "CassoExplorer/Window/DriveTestTreeEditor.h"
#include "CassoExplorer/Model/DiskAssignment.h"
#include "CassoExplorer/Model/RunDrop.h"
#include "CassoExplorer/Model/DiskTreeNodes.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoExplorer/Window/ComputerPage.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "Core/TextEncoding.h"
#include "Seams/IMessageBoxes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::DriveTestTreeEditor
//
////////////////////////////////////////////////////////////////////////////////

DriveTestTreeEditor::DriveTestTreeEditor (
    ExplorerContext   & context,
    DxuiWindow        & window,
    DriveTestServices & services,
    NodeFn              selectNode,
    NodeFn              onChanged)
    : m_context    (context),
      m_window     (window),
      m_services   (services),
      m_selectNode (std::move (selectNode)),
      m_onChanged  (std::move (onChanged))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::~DriveTestTreeEditor
//
////////////////////////////////////////////////////////////////////////////////

DriveTestTreeEditor::~DriveTestTreeEditor() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::Create
//
//  The edit box is a child of the window, hidden until a rename starts.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::Create (DxuiTreeView & tree)
{
    m_tree = &tree;
    m_box  = m_window.CreateChild<DxuiTextInput>();

    m_box->SetVisible      (false);
    m_box->SetOverText     (true);
    m_box->SetHwnd         (m_window.GetHwnd());
    m_box->SetTextRenderer (m_window.GetTextRenderer());
    m_box->SetMaxLength    (DriveTestTreeActions::kMaxLabelLength);

    m_tree->SetOnContextMenu ([this] (const std::wstring & nodeId) { return GetMenuRows (nodeId); });

    m_tree->SetCanMark ([] (const std::wstring & nodeId)
    {
        DriveTestSelection  selection;

        return DriveTestTreeModel::TryParseNodeId (nodeId, selection) && selection.kind == DriveTestNodeKind::Run;
    });

    m_tree->SetDragHandlers ([this] (const std::wstring & nodeId) { return CanDrag (nodeId); },
                             [this] (const std::wstring & draggedId, const std::wstring & overId)
                             {
                                 DriveMoveTarget  target;
                                 RunDropTarget    runTarget;
                                 std::wstring     nodeId;

                                 if (TryGetRunTarget (draggedId, overId, runTarget))
                                 {
                                     nodeId = runTarget.nodeId;
                                 }
                                 else if (!TryGetDropTarget (draggedId, overId, target, nodeId))
                                 {
                                     nodeId.clear();
                                 }

                                 return nodeId;
                             },
                             [this] (const std::wstring & draggedId, const std::wstring & targetId) { Drop (draggedId, targetId); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::TryGetRenameRect
//
//  Over the node's label to the tree's right edge, with the row scrolled into
//  view first. False for a node that is not in the tree.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::TryGetRenameRect (const std::wstring & nodeId, RECT & outRect)
{
    int                    row     = (m_tree != nullptr) ? m_tree->FindRowById (nodeId) : -1;
    const DxuiDpiScaler  * scaler  = m_window.GetScaler();
    RECT                   tree    = {};
    bool                   isFound = false;



    if (row < 0 || scaler == nullptr)
    {
        return false;
    }

    m_tree->EnsureRowVisible (row);

    tree    = m_tree->GetBounds();
    isFound = m_tree->GetLabelTextRect (row, outRect);

    if (isFound)
    {
        outRect.right = (std::max) (outRect.right, (LONG) tree.right - scaler->ToPx (kRenameEdgeDip));
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::Layout
//
//  A rename's box is placed over its label again. A rename whose label is
//  not in the tree any more is canceled.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::Layout()
{
    RECT   rect    = {};
    bool   isFound = false;



    if (m_box == nullptr || m_tree == nullptr || !IsRenaming() || m_window.GetScaler() == nullptr)
    {
        return;
    }

    isFound = TryGetRenameRect (m_renameId, rect);

    if (isFound)
    {
        m_box->Layout (rect, *m_window.GetScaler());
    }
    else
    {
        EndRename (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::IsLabelAcceptable
//
//  Whether the box has a label that can be saved: not empty.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::IsLabelAcceptable() const
{
    std::string  label;



    return m_box != nullptr && DriveTestTreeActions::TryNormalizeLabel (m_box->GetText(), label);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::BeginRename
//
//  The box is over the node's label with the label selected, and has the
//  keyboard. False for a node that cannot be renamed or is not in the tree.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::BeginRename (const std::wstring & nodeId)
{
    DriveTestSelection  selection;
    RECT                rect      = {};
    bool                isParsed  = DriveTestTreeModel::TryParseNodeId (nodeId, selection);
    bool                canRename = false;
    bool                hasRect   = false;



    if (m_box == nullptr || m_tree == nullptr || m_window.GetScaler() == nullptr || !isParsed)
    {
        return false;
    }

    canRename = DriveTestTreeActions::CanRename (m_services.store->GetCatalog(), selection);

    if (!canRename)
    {
        return false;
    }

    if (IsRenaming())
    {
        EndRename (false);
    }

    hasRect = TryGetRenameRect (nodeId, rect);

    if (!hasRect)
    {
        return false;
    }

    m_box->SetTheme        (m_window.GetTheme());
    m_box->SetTextRenderer (m_window.GetTextRenderer());
    m_box->SetText         (DriveTestTreeActions::GetLabel (m_services.store->GetCatalog(), selection));
    m_box->Layout          (rect, *m_window.GetScaler());
    m_box->SetVisible      (true);
    m_box->SetFocused      (true);
    m_box->SelectAll();

    m_tree->SetFocused (false);

    m_renameId = nodeId;

    m_window.Invalidate();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::EndRename
//
//  The box is hidden and the tree has the keyboard. A committed label that
//  is not empty and is not the old one is saved.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::EndRename (bool isCommitted)
{
    HRESULT             hr       = S_OK;
    DriveTestSelection  selection;
    std::wstring        nodeId   = m_renameId;
    std::wstring        text;
    std::wstring        selectId;
    std::string         label;
    bool                isParsed = DriveTestTreeModel::TryParseNodeId (nodeId, selection);
    bool                isNew    = false;



    if (!IsRenaming())
    {
        return;
    }

    text = m_box->GetText();

    m_renameId.clear();

    m_box->SetVisible (false);
    m_box->SetFocused (false);
    m_tree->SetFocused (true);

    if (isCommitted && isParsed && DriveTestTreeActions::TryNormalizeLabel (text, label))
    {
        isNew = TextEncoding::Utf8ToWide (label) != DriveTestTreeActions::GetLabel (m_services.store->GetCatalog(), selection);

        if (isNew)
        {
            hr = DriveTestTreeActions::Rename (*m_services.store, selection, text, selectId);
            Apply (hr, selectId);
        }
    }

    m_window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::Apply
//
//  A change that succeeded is followed by the window's rebuild, selecting
//  the node. One that failed is reported, and the window is rebuilt from
//  the catalog as it is, since the change may have been made in memory.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::Apply (HRESULT hr, const std::wstring & selectNodeId)
{
    std::wstring  nodeId = selectNodeId;



    if (FAILED (hr))
    {
        m_context.messageBoxes.Show (m_window.GetHwnd(), m_context.theme, L"The change couldn't be saved.", kCaption, MB_OK | MB_ICONERROR, {}, -1);

        nodeId = m_tree->GetHighlightedId();
    }

    m_onChanged (nodeId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::HandleRenameKey
//
//  A rename has every key. Enter commits a label that is not empty, and
//  Escape cancels. The rest edit the label.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::HandleRenameKey (const DxuiKeyEvent & ev)
{
    bool  isDown   = ev.kind == DxuiKeyEventKind::Down;
    bool  isEnter  = isDown && ev.vk == VK_RETURN;
    bool  isEscape = isDown && ev.vk == VK_ESCAPE;



    if (isEscape)
    {
        EndRename (false);
    }
    else if (isEnter)
    {
        if (IsLabelAcceptable())
        {
            EndRename (true);
        }
    }
    else
    {
        m_box->OnKey (ev);
    }

    m_window.Invalidate();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::HandleKey
//
//  F2 renames, Delete deletes after a confirmation, and Escape cancels a
//  drag.
//  False for a key the editor does not use or a node it cannot be used on.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::HandleKey (const DxuiKeyEvent & ev)
{
    std::wstring  nodeId    = (m_tree != nullptr) ? m_tree->GetHighlightedId() : std::wstring();
    bool          isDown    = ev.kind == DxuiKeyEventKind::Down;
    bool          hasMods   = ev.ctrl || ev.alt || ev.shift;
    bool          isHandled = false;



    if (IsRenaming())
    {
        return HandleRenameKey (ev);
    }

    if (IsDragging())
    {
        if (isDown && ev.vk == VK_ESCAPE)
        {
            m_tree->CancelDrag();
        }

        return true;
    }

    if (!isDown || m_tree == nullptr || nodeId.empty())
    {
        return false;
    }

    if (ev.vk == VK_F2 && !hasMods)
    {
        isHandled = BeginRename (nodeId);
    }
    else if (ev.vk == VK_DELETE && !hasMods)
    {
        isHandled = Delete (nodeId);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::AddMenuCommand
//
//  A row for a command that stays alive as long as the menu. A row that is
//  not enabled is dimmed and does nothing.
//
////////////////////////////////////////////////////////////////////////////////

DxuiCommand & DriveTestTreeEditor::AddMenuCommand (
    std::vector<DxuiPopupMenuItem> & items,
    const std::wstring             & label,
    const std::wstring             & accelerator,
    bool                             isEnabled,
    std::function<void()>            dispatch)
{
    std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();



    command->label       = label;
    command->accelerator = accelerator;
    command->dispatch    = std::move (dispatch);

    if (!isEnabled)
    {
        command->isEnabled = []() { return false; };
    }

    items.push_back (DxuiPopupMenuItem::ForCommand (command));
    m_menuCommands.push_back (command);

    return *command;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::AddMoveToRows
//
//  A row for each computer the drive can move to, then Not attached.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::AddMoveToRows (std::vector<DxuiPopupMenuItem> & rows, const std::string & driveId)
{
    std::vector<DriveMoveTarget>  targets = DriveTestTreeActions::GetDriveMoveTargets (m_services.store->GetCatalog(), driveId);



    for (const DriveMoveTarget & target : targets)
    {
        if (target.isNotAttached && !rows.empty())
        {
            rows.push_back (DxuiPopupMenuItem::ForSeparator());
        }

        AddMenuCommand (rows, ComputerPage::EscapeAmpersands (target.text), std::wstring(), true, [this, driveId, target]()
        {
            MoveDriveTo (driveId, target);
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::AddRunMoveRows
//
//  A row for each drive the runs can move to.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::AddRunMoveRows (std::vector<DxuiPopupMenuItem> & rows, const DriveTestSelection & selection, const std::vector<std::string> & runIds)
{
    for (const ComputerDriveOption & option : DriveTestTreeActions::GetRunMoveTargets (m_services.store->GetCatalog(), selection.driveId))
    {
        AddMenuCommand (rows, ComputerPage::EscapeAmpersands (option.text), std::wstring(), true, [this, selection, runIds, toDriveId = option.driveId]()
        {
            MoveRuns (selection, runIds, toDriveId);
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::AddReplaceRows
//
//  A row for each other drive that fits the position, then New drive.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::AddReplaceRows (std::vector<DxuiPopupMenuItem> & rows, const std::string & driveId)
{
    for (const ComputerDriveOption & option : DriveTestTreeActions::GetReplacements (m_services.store->GetCatalog(), driveId))
    {
        if (option.isNewDrive && !rows.empty())
        {
            rows.push_back (DxuiPopupMenuItem::ForSeparator());
        }

        AddMenuCommand (rows, ComputerPage::EscapeAmpersands (option.text), std::wstring(), true, [this, driveId, option]()
        {
            ReplaceDrive (driveId, option);
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::AddSubmenu
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::AddSubmenu (
    std::vector<DxuiPopupMenuItem> & items,
    const DriveTestMenuEntry       & entry,
    std::vector<DxuiPopupMenuItem>   rows)
{
    std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();



    command->label     = entry.label;
    command->isEnabled = [isEnabled = entry.isEnabled]() { return isEnabled; };

    m_menuCommands.push_back (command);
    items.push_back (DxuiPopupMenuItem::ForSubmenu (command, std::move (rows)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::AddEntryRow
//
//  Move to... opens a list of the places for a drive and of the drives for a
//  run, and Replace with... a list of the drives. The rest are commands.
//  Delete has a separator above it.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::AddEntryRow (
    std::vector<DxuiPopupMenuItem> & items,
    const DriveTestMenuEntry       & entry,
    const std::wstring             & nodeId,
    const DriveTestSelection       & selection)
{
    std::vector<DxuiPopupMenuItem>  rows;



    switch (entry.action)
    {
        case DriveTestTreeAction::Rename:
            AddMenuCommand (items, entry.label, entry.accelerator, entry.isEnabled, [this, nodeId]() { BeginRename (nodeId); });
            break;

        case DriveTestTreeAction::ExportReport:
            AddMenuCommand (items, entry.label, entry.accelerator, entry.isEnabled, [this, driveId = selection.driveId, runId = selection.runId]()
            {
                if (m_services.exportReport)
                {
                    m_services.exportReport (driveId, runId);
                }
            });
            break;

        case DriveTestTreeAction::ChooseDisk:
            AddMenuCommand (items, entry.label, entry.accelerator, entry.isEnabled, [this, nodeId, selection]() { ChooseDisk (nodeId, selection); });
            break;

        case DriveTestTreeAction::Delete:
            if (!items.empty())
            {
                items.push_back (DxuiPopupMenuItem::ForSeparator());
            }

            AddMenuCommand (items, entry.label, entry.accelerator, entry.isEnabled, [this, nodeId]() { Delete (nodeId); });
            break;

        case DriveTestTreeAction::MoveTo:
            if (selection.kind == DriveTestNodeKind::Run)
            {
                AddRunMoveRows (rows, selection, { selection.runId });
            }
            else
            {
                AddMoveToRows (rows, selection.driveId);
            }

            AddSubmenu (items, entry, std::move (rows));
            break;

        case DriveTestTreeAction::MoveLaterTo:
            AddRunMoveRows (rows, selection, DriveTestTreeActions::GetRunAndLater (m_services.getRuns(), selection.driveId, selection.runId));
            AddSubmenu     (items, entry, std::move (rows));
            break;

        case DriveTestTreeAction::ReplaceWith:
            AddReplaceRows (rows, selection.driveId);
            AddSubmenu     (items, entry, std::move (rows));
            break;

        case DriveTestTreeAction::SwapSides:
            AddMenuCommand (items, entry.label, entry.accelerator, entry.isEnabled, [this, nodeId, selection]() { SwapSides (nodeId, selection); });
            break;

        case DriveTestTreeAction::SortByName:
        case DriveTestTreeAction::SortByLatest:
        {
            DiskOrder      order   = (entry.action == DriveTestTreeAction::SortByName) ? DiskOrder::Name : DiskOrder::LatestTest;
            DxuiCommand  & command = AddMenuCommand (items, entry.label, entry.accelerator, entry.isEnabled, [this, nodeId, order]()
            {
                m_tree->BeginRowSlides();

                Apply (DriveTestTreeActions::SetDiskOrder (*m_services.store, order), nodeId);
            });

            command.radio     = true;
            command.isChecked = [isChosen = entry.isChosen.value_or (false)]() { return isChosen; };
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::GetMenuRows
//
//  The rows of the node's menu; none for a node that has no menu, or while
//  a rename or a drag is under way.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> DriveTestTreeEditor::GetMenuRows (const std::wstring & nodeId)
{
    DriveTestSelection               selection;
    std::vector<DriveTestMenuEntry>  entries;
    std::vector<DxuiPopupMenuItem>   items;
    std::vector<DriveTestSelection>  selected = GetSelectedRuns (nodeId);
    bool                             isParsed = DriveTestTreeModel::TryParseNodeId (nodeId, selection);
    bool                             hasLater = false;



    if (!isParsed || IsRenaming() || IsDragging())
    {
        return items;
    }

    if (selected.size() > 1)
    {
        m_menuCommands.clear();
        AddSelectedRows (items, nodeId, selected);

        return items;
    }

    hasLater = DriveTestTreeActions::GetRunAndLater (m_services.getRuns(), selection.driveId, selection.runId).size() > 1;
    entries  = DriveTestTreeActions::GetMenu (m_services.store->GetCatalog(), selection, m_services.connections->GetLinkTextsByComputer(), m_services.isTesting (selection.driveId), hasLater);

    m_menuCommands.clear();

    for (const DriveTestMenuEntry & entry : entries)
    {
        AddEntryRow (items, entry, nodeId, selection);
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::MoveDriveTo
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::MoveDriveTo (const std::string & driveId, const DriveMoveTarget & target)
{
    HRESULT       hr = S_OK;
    std::wstring  selectId;



    //  The rows slide to their new places, after a drop and after Move to.
    m_tree->BeginRowSlides();

    hr = DriveTestTreeActions::MoveDrive (*m_services.store, driveId, target, selectId);

    Apply (hr, selectId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::MoveRuns
//
//  The drive the runs move to is selected. For a run under a disk, the disk's
//  side is, since the run stays under it.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::MoveRuns (const DriveTestSelection & selection, const std::vector<std::string> & runIds, const std::string & toDriveId)
{
    HRESULT       hr = S_OK;
    std::wstring  selectId;



    m_tree->BeginRowSlides();

    hr = DriveTestTreeActions::MoveRuns (*m_services.store, selection.driveId, runIds, toDriveId, selectId);

    if (!selection.diskId.empty())
    {
        selectId = DiskTreeNodes::MakeSideId (selection.diskId);
    }

    Apply (hr, selectId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::ReplaceDrive
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::ReplaceDrive (const std::string & driveId, const ComputerDriveOption & option)
{
    HRESULT       hr = S_OK;
    std::wstring  selectId;



    m_tree->BeginRowSlides();

    hr = DriveTestTreeActions::Replace (*m_services.store, driveId, option, selectId);

    Apply (hr, selectId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::ChooseDisk
//
//  The run's row under its drive stays selected. Its row under a disk is under the
//  disk that was picked afterward.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::ChooseDisk (const std::wstring & nodeId, const DriveTestSelection & selection)
{
    const DiagnosticRun  * run      = nullptr;
    std::wstring           selectId = nodeId;



    if (!m_services.chooseDisk || !m_services.chooseDisk (std::vector<std::string> { selection.runId }))
    {
        return;
    }

    run = DiskAssignment::FindRun (m_services.getRuns(), selection.runId);

    if (run != nullptr && !selection.diskId.empty())
    {
        selectId = DiskTreeNodes::MakeRunId (run->diskId, selection.driveId, selection.runId);
    }

    m_onChanged (selectId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::Delete
//
//  A confirmation has Cancel as its default button. The node is deleted when
//  Delete is pressed in it. False for a node that cannot be deleted.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::Delete (const std::wstring & nodeId)
{
    HRESULT             hr        = S_OK;
    DriveTestSelection  selection;
    ComputerLinks       links     = m_services.connections->GetLinkTextsByComputer();
    std::wstring        text;
    std::wstring        selectId;
    int                 answer    = IDCANCEL;
    bool                isParsed  = DriveTestTreeModel::TryParseNodeId (nodeId, selection);
    bool                canDelete = isParsed && DriveTestTreeActions::CanDelete (m_services.store->GetCatalog(), selection, links, m_services.isTesting (selection.driveId));



    if (!canDelete)
    {
        return false;
    }

    if (GetSelectedRuns (nodeId).size() > 1)
    {
        return DeleteSelected (GetSelectedRuns (nodeId));
    }

    text = DriveTestTreeActions::GetDeleteText (m_services.store->GetCatalog(), m_services.getRuns(), selection);

    answer = m_context.messageBoxes.Show (m_window.GetHwnd(),
                                          m_context.theme,
                                          text,
                                          kCaption,
                                          MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2,
                                          { L"Delete", L"Cancel" },
                                          0);

    //  A test may have started or a drive may have changed while the box was open.
    canDelete = DriveTestTreeActions::CanDelete (m_services.store->GetCatalog(), selection, links, m_services.isTesting (selection.driveId));

    if (answer == IDOK && canDelete)
    {
        hr = DriveTestTreeActions::Delete (*m_services.store, selection, links, selectId);
        Apply (hr, selectId);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::CanDrag
//
//  A drive that is not built in, and a run, while nothing is being renamed.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::CanDrag (const std::wstring & nodeId) const
{
    DriveTestSelection  selection;
    const Drive       * drive    = nullptr;
    bool                isParsed = DriveTestTreeModel::TryParseNodeId (nodeId, selection);
    bool                isRun    = isParsed && selection.kind == DriveTestNodeKind::Run;



    if (isParsed && selection.kind == DriveTestNodeKind::Drive)
    {
        drive = m_services.store->FindDrive (selection.driveId);
    }

    return (isRun || (drive != nullptr && !drive->isBuiltIn)) && !IsRenaming();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::Drop
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::Drop (const std::wstring & draggedId, const std::wstring & targetId)
{
    DriveTestSelection  dragged;
    DriveMoveTarget     target;
    RunDropTarget       runTarget;
    std::wstring        nodeId;
    bool                isParsed = DriveTestTreeModel::TryParseNodeId (draggedId, dragged);



    if (isParsed && TryGetRunTarget (draggedId, targetId, runTarget))
    {
        DropRuns (GetSelectedRuns (draggedId), runTarget);
    }
    else if (isParsed && TryGetDropTarget (draggedId, targetId, target, nodeId))
    {
        MoveDriveTo (dragged.driveId, target);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::DropRuns
//
//
//  The side of the disk the runs move to is selected. Cancel is the default of
//  the prompt for the other runs that move with them.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::DropRuns (const std::vector<DriveTestSelection> & selected, const RunDropTarget & target)
{
    std::wstring  prompt = RunDrop::GetPrompt (m_services.store->GetCatalog(), m_services.getRuns(), selected, target);
    int           answer = IDOK;



    if (!target.driveId.empty())
    {
        MoveSelected (selected, target.driveId);
        return;
    }

    if (!prompt.empty())
    {
        answer = m_context.messageBoxes.Show (m_window.GetHwnd(), m_context.theme, prompt, kCaption, MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Move", L"Cancel" }, -1);
    }

    if (answer != IDOK || !m_services.setDisk)
    {
        return;
    }

    m_tree->BeginRowSlides();

    if (m_services.setDisk (RunDrop::ListRunIds (selected), target.disk))
    {
        m_onChanged (DiskTreeNodes::MakeSideId (target.disk.diskId));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::GetSelectedRuns
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DriveTestSelection> DriveTestTreeEditor::GetSelectedRuns (const std::wstring & nodeId) const
{
    std::vector<DriveTestSelection>  selected;



    for (const std::wstring & id : (m_tree != nullptr) ? m_tree->GetMarkedWith (nodeId) : std::vector<std::wstring>())
    {
        DriveTestSelection  selection;

        if (DriveTestTreeModel::TryParseNodeId (id, selection) && selection.kind == DriveTestNodeKind::Run)
        {
            selected.push_back (std::move (selection));
        }
    }

    return selected;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::MoveSelected
//
//
//  The runs that aren't the drive's move to it, and it is selected.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::MoveSelected (const std::vector<DriveTestSelection> & selected, const std::string & toDriveId)
{
    HRESULT                                          hr       = S_OK;
    std::map<std::string, std::vector<std::string>>  byDrive;
    std::wstring                                     selectId;



    for (const std::string & runId : RunDrop::ListRunIds (selected))
    {
        auto  found = std::find_if (selected.begin(), selected.end(), [&runId] (const DriveTestSelection & each) { return each.runId == runId; });

        if (found->driveId != toDriveId)
        {
            byDrive[found->driveId].push_back (runId);
        }
    }

    m_tree->BeginRowSlides();

    for (const auto & [driveId, runIds] : byDrive)
    {
        hr = DriveTestTreeActions::MoveRuns (*m_services.store, driveId, runIds, toDriveId, selectId);
        CHR (hr);
    }

Error:
    Apply (hr, selectId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::DeleteSelected
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::DeleteSelected (const std::vector<DriveTestSelection> & selected)
{
    HRESULT       hr       = S_OK;
    std::wstring  selectId;
    int           answer   = IDCANCEL;



    answer = m_context.messageBoxes.Show (m_window.GetHwnd(),
                                          m_context.theme,
                                          DriveTestTreeActions::GetDeleteRunsText (RunDrop::ListRunIds (selected).size()),
                                          kCaption,
                                          MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2,
                                          { L"Delete", L"Cancel" },
                                          0);

    if (answer == IDOK)
    {
        hr = DriveTestTreeActions::DeleteRuns (*m_services.store, selected, selectId);
        Apply (hr, selectId);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::SwapSides
//
//
//  The disk's row has another ID afterward, so it is opened again when it was
//  open.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::SwapSides (const std::wstring & nodeId, const DriveTestSelection & selection)
{
    HRESULT               hr       = S_OK;
    const DxuiTreeNode  * node     = m_tree->GetNodeAt (m_tree->FindRowById (nodeId));
    bool                  wasOpen  = node != nullptr && node->expanded;
    std::wstring          selectId;
    int                   row      = -1;



    hr = DriveTestTreeActions::SwapSides (*m_services.store, selection, selectId);

    Apply (hr, selectId);

    row = m_tree->FindRowById (selectId);

    if (wasOpen && row >= 0)
    {
        m_tree->SetRowExpanded (row, true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::AddSelectedRows
//
//
//  What can be done with all of the selected runs: another disk, a drive that
//  every one of them can move to, and Delete.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::AddSelectedRows (std::vector<DxuiPopupMenuItem> & items, const std::wstring & nodeId, const std::vector<DriveTestSelection> & selected)
{
    std::vector<DxuiPopupMenuItem>  rows;
    DriveTestMenuEntry              move;



    AddMenuCommand (items, L"&Choose disk...", L"", true, [this, nodeId, selected]()
    {
        if (m_services.chooseDisk && m_services.chooseDisk (RunDrop::ListRunIds (selected)))
        {
            m_onChanged (nodeId);
        }
    });

    for (const Drive & drive : m_services.store->GetCatalog().drives)
    {
        DriveTestSelection  over;
        RunDropTarget       target;
        DriveChoice         choice { drive.id, drive.label, drive.computerId, drive.position };

        over.kind    = DriveTestNodeKind::Drive;
        over.driveId = drive.id;

        if (RunDrop::TryGetTarget (m_services.store->GetCatalog(), m_services.getRuns(), selected, over, target))
        {
            AddMenuCommand (rows, ComputerPage::EscapeAmpersands (ComputerPageModel::GetDriveOptionText (m_services.store->GetCatalog(), choice)), L"", true, [this, selected, toDriveId = drive.id]()
            {
                MoveSelected (selected, toDriveId);
            });
        }
    }

    move.action    = DriveTestTreeAction::MoveTo;
    move.label     = L"&Move to...";
    move.isEnabled = !rows.empty();

    AddSubmenu (items, move, std::move (rows));

    items.push_back (DxuiPopupMenuItem::ForSeparator());
    AddMenuCommand  (items, L"&Delete", L"Del", true, [this, selected]() { DeleteSelected (selected); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::TryGetRunTarget
//
//
//  Where the dragged run, or the selected runs it is one of, go if they are
//  dropped on the row. False when a run isn't being dragged or they can't move
//  there.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::TryGetRunTarget (const std::wstring & draggedId, const std::wstring & overId, RunDropTarget & outTarget) const
{
    DriveTestSelection  over;
    bool                isParsed = DriveTestTreeModel::TryParseNodeId (overId, over);



    return isParsed && RunDrop::TryGetTarget (m_services.store->GetCatalog(), m_services.getRuns(), GetSelectedRuns (draggedId), over, outTarget);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::TryGetDropTarget
//
//  Where the dragged drive goes if it is dropped on the row, and the node it
//  lands on. False when the row is not a place the drive can move to.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::TryGetDropTarget (const std::wstring & draggedId, const std::wstring & overId, DriveMoveTarget & outTarget, std::wstring & outNodeId) const
{
    DriveTestSelection  dragged;
    DriveTestSelection  over;
    bool                isOver = false;



    if (DriveTestTreeModel::TryParseNodeId (draggedId, dragged) && dragged.kind == DriveTestNodeKind::Drive && DriveTestTreeModel::TryParseNodeId (overId, over))
    {
        isOver = DriveTestTreeActions::TryGetDropTarget (m_services.store->GetCatalog(), dragged.driveId, over, outTarget, outNodeId);
    }

    return isOver;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::HandleMouse
//
//  While a rename is open, the box has the events over it, and a press or
//  the wheel elsewhere ends it.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::HandleMouse (const DxuiMouseEvent & ev)
{
    RECT  box    = {};
    bool  isOver = false;



    if (m_box == nullptr || m_tree == nullptr)
    {
        return false;
    }

    if (IsRenaming())
    {
        box    = m_box->GetBounds();
        isOver = PtInRect (&box, ev.positionDip) != FALSE;

        if (!isOver && (ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Wheel))
        {
            EndRename (IsLabelAcceptable());
            return false;
        }

        m_box->OnMouse (ev);
        m_window.Invalidate();

        //  The right button's release is left to the window, which opens the
        //  box's menu.
        return isOver && !ev.IsRightRelease();
    }

    return false;
}
