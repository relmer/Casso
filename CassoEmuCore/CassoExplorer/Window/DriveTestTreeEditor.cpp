#include "Pch.h"

#include "CassoExplorer/Window/DriveTestTreeEditor.h"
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
//  F2 renames, Delete deletes after a confirmation, and the Menu key and
//  Shift+F10 open the menu of the selected node. Escape cancels a drag.
//  False for a key the editor does not use or a node it cannot be used on.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::HandleKey (const DxuiKeyEvent & ev)
{
    std::wstring  nodeId    = (m_tree != nullptr) ? m_tree->GetHighlightedId() : std::wstring();
    bool          isDown    = ev.kind == DxuiKeyEventKind::Down;
    bool          hasMods   = ev.ctrl || ev.alt || ev.shift;
    bool          isMenu    = ev.vk == VK_APPS || (ev.vk == VK_F10 && ev.shift && !ev.ctrl && !ev.alt);
    bool          isHandled = false;



    if (IsRenaming())
    {
        return HandleRenameKey (ev);
    }

    if (m_isDragging)
    {
        if (isDown && ev.vk == VK_ESCAPE)
        {
            CancelDrag();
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
    else if (isMenu)
    {
        isHandled = ShowMenuAtKeyboard();
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::ShowMenuAtKeyboard
//
//  The menu of the selected node, at the bottom of its label. False for a
//  node that has no menu.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::ShowMenuAtKeyboard()
{
    std::wstring  nodeId = m_tree->GetHighlightedId();
    int           row    = m_tree->FindRowById (nodeId);
    RECT          bounds = m_tree->GetBounds();
    RECT          label  = {};
    bool          hasRow = row >= 0 && m_tree->GetLabelTextRect (row, label);
    POINT         at     = { bounds.left + m_window.GetScaler()->ToPx (kMenuOffsetDip), bounds.top + m_window.GetScaler()->ToPx (kMenuOffsetDip) };



    if (hasRow)
    {
        at = { label.left, label.bottom };
    }

    return ShowMenu (nodeId, at.x, at.y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::AddMenuCommand
//
//  A row for a command that stays alive as long as the menu. A row that is
//  not enabled is dimmed and does nothing.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::AddMenuCommand (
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
//  DriveTestTreeEditor::AddMoveToRunRows
//
//  A heading for each computer and Not attached, with a row under it for each
//  drive the run can move to.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::AddMoveToRunRows (std::vector<DxuiPopupMenuItem> & rows, const std::string & driveId, const std::string & runId)
{
    std::vector<RunMoveTarget>  targets = DriveTestTreeActions::GetRunMoveTargets (m_services.store->GetCatalog(), driveId);
    std::wstring                group;



    for (const RunMoveTarget & target : targets)
    {
        if (target.groupText != group)
        {
            group = target.groupText;

            rows.push_back (DxuiPopupMenuItem::ForHeader (group));
        }

        AddMenuCommand (rows, ComputerPage::EscapeAmpersands (target.driveText), std::wstring(), true, [this, driveId, runId, toDriveId = target.driveId]()
        {
            MoveRunTo (driveId, runId, toDriveId);
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::AddEntryRow
//
//  Move to... and Move to another drive... open a list of the places. The
//  rest are commands. Delete has a separator above it.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::AddEntryRow (
    std::vector<DxuiPopupMenuItem> & items,
    const DriveTestMenuEntry       & entry,
    const std::wstring             & nodeId,
    const DriveTestSelection       & selection)
{
    std::vector<DxuiPopupMenuItem>  rows;
    std::shared_ptr<DxuiCommand>    command;



    switch (entry.action)
    {
        case DriveTestTreeAction::Rename:
            AddMenuCommand (items, entry.label, entry.accelerator, entry.isEnabled, [this, nodeId]() { BeginRename (nodeId); });
            break;

        case DriveTestTreeAction::ExportReport:
            AddMenuCommand (items, entry.label, entry.accelerator, entry.isEnabled, [this, driveId = selection.driveId]()
            {
                if (m_services.exportReport)
                {
                    m_services.exportReport (driveId);
                }
            });
            break;

        case DriveTestTreeAction::Delete:
            if (!items.empty())
            {
                items.push_back (DxuiPopupMenuItem::ForSeparator());
            }

            AddMenuCommand (items, entry.label, entry.accelerator, entry.isEnabled, [this, nodeId]() { Delete (nodeId); });
            break;

        case DriveTestTreeAction::MoveTo:
        case DriveTestTreeAction::MoveToAnotherDrive:
            if (entry.action == DriveTestTreeAction::MoveTo)
            {
                AddMoveToRows (rows, selection.driveId);
            }
            else
            {
                AddMoveToRunRows (rows, selection.driveId, selection.runId);
            }

            command           = std::make_shared<DxuiCommand>();
            command->label    = entry.label;
            command->isEnabled = [isEnabled = entry.isEnabled]() { return isEnabled; };

            m_menuCommands.push_back (command);
            items.push_back (DxuiPopupMenuItem::ForSubmenu (command, std::move (rows)));
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::ShowMenu
//
//  The menu of the node, at the point in the window's client area. False
//  for a node that has no menu.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::ShowMenu (const std::wstring & nodeId, int x, int y)
{
    DriveTestSelection               selection;
    std::vector<DriveTestMenuEntry>  entries;
    std::vector<DxuiPopupMenuItem>   items;
    DxuiHwndSource                 * popup    = m_window.GetPopupHost();
    bool                             isParsed = DriveTestTreeModel::TryParseNodeId (nodeId, selection);



    if (!isParsed || popup == nullptr)
    {
        return false;
    }

    entries = DriveTestTreeActions::GetMenu (m_services.store->GetCatalog(), selection, m_services.connections->GetLinkTextsByComputer());

    if (entries.empty())
    {
        return false;
    }

    m_menuCommands.clear();

    for (const DriveTestMenuEntry & entry : entries)
    {
        AddEntryRow (items, entry, nodeId, selection);
    }

    DxuiContextMenu::Show (*popup, x, y, std::move (items));

    return true;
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



    hr = DriveTestTreeActions::MoveDrive (*m_services.store, driveId, target, selectId);

    Apply (hr, selectId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::MoveRunTo
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::MoveRunTo (const std::string & fromDriveId, const std::string & runId, const std::string & toDriveId)
{
    HRESULT       hr = S_OK;
    std::wstring  selectId;



    hr = DriveTestTreeActions::MoveRun (*m_services.store, fromDriveId, runId, toDriveId, selectId);

    Apply (hr, selectId);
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
    bool                canDelete = isParsed && DriveTestTreeActions::CanDelete (m_services.store->GetCatalog(), selection, links);



    if (!canDelete)
    {
        return false;
    }

    text = DriveTestTreeActions::GetDeleteText (m_services.store->GetCatalog(), m_services.getRuns(), selection);

    answer = m_context.messageBoxes.Show (m_window.GetHwnd(),
                                          m_context.theme,
                                          text,
                                          kCaption,
                                          MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2,
                                          { L"Delete", L"Cancel" },
                                          0);

    if (answer == IDOK)
    {
        hr = DriveTestTreeActions::Delete (*m_services.store, selection, links, selectId);
        Apply (hr, selectId);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::TryGetDropTarget
//
//  Where the dragged drive goes if it is dropped at the point, and the row
//  there. False when the point is not over a computer or Not attached that
//  the drive can move to.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::TryGetDropTarget (POINT point, DriveMoveTarget & outTarget, int & outRow) const
{
    DriveTestSelection    selection;
    int                   row    = m_tree->HitTestRow (point.x, point.y);
    const DxuiTreeNode  * node   = m_tree->GetNodeAt (row);
    bool                  isOver = false;



    if (node != nullptr && DriveTestTreeModel::TryParseNodeId (node->id, selection))
    {
        isOver = DriveTestTreeActions::TryGetDropTarget (m_services.store->GetCatalog(), m_pressDriveId, selection, outTarget);
    }

    outRow = isOver ? row : -1;

    return isOver;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::GetCursor
//
//  While a drive is dragged, the no-drop cursor at any point it cannot be
//  dropped at.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR DriveTestTreeEditor::GetCursor (POINT point) const
{
    DriveMoveTarget  target;
    int              row    = -1;
    LPCWSTR          cursor = nullptr;



    if (m_isDragging && m_tree != nullptr && !TryGetDropTarget (point, target, row))
    {
        cursor = IDC_NO;
    }

    return cursor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::CancelDrag
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::CancelDrag()
{
    m_isDragging = false;

    m_pressDriveId.clear();
    m_tree->SetDropRow (-1);
    m_window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::FinishDrag
//
//  The drive moves to the target under the point, if there is one.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestTreeEditor::FinishDrag (POINT point)
{
    DriveMoveTarget  target;
    std::string      driveId = m_pressDriveId;
    int              row     = -1;
    bool             isOver  = TryGetDropTarget (point, target, row);



    CancelDrag();

    if (isOver)
    {
        MoveDriveTo (driveId, target);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::HandleDragMouse
//
//  A press on a drive that is not built in arms a drag. Moving past the
//  drag distance starts it and selects the drive, and the row under the
//  pointer is marked while the drive can be dropped on it. The release drops.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::HandleDragMouse (const DxuiMouseEvent & ev)
{
    DriveTestSelection    selection;
    DriveMoveTarget       target;
    const DxuiTreeNode  * node      = nullptr;
    const Drive         * drive     = nullptr;
    POINT                 point     = ev.positionDip;
    int                   row       = -1;
    bool                  isLeft    = ev.button == DxuiMouseButton::Left;
    bool                  isHandled = false;
    bool                  isFar     = false;



    switch (ev.kind)
    {
        case DxuiMouseEventKind::Down:
            m_pressDriveId.clear();

            node = m_tree->GetNodeAt (m_tree->HitTestRow (point.x, point.y));

            if (isLeft && node != nullptr && DriveTestTreeModel::TryParseNodeId (node->id, selection) && selection.kind == DriveTestNodeKind::Drive)
            {
                drive = m_services.store->FindDrive (selection.driveId);

                if (drive != nullptr && !drive->isBuiltIn)
                {
                    m_pressDriveId = selection.driveId;
                    m_pressPoint   = point;
                }
            }

            break;

        case DxuiMouseEventKind::Move:
            isFar = std::abs (point.x - m_pressPoint.x) >= GetSystemMetrics (SM_CXDRAG)
                    || std::abs (point.y - m_pressPoint.y) >= GetSystemMetrics (SM_CYDRAG);

            if (!m_pressDriveId.empty() && !m_isDragging && isFar)
            {
                m_isDragging = true;

                m_selectNode (DriveTestTreeModel::MakeDriveNodeId (m_pressDriveId));
            }

            if (m_isDragging)
            {
                TryGetDropTarget (point, target, row);

                m_tree->SetDropRow (row);
                m_window.Invalidate();

                isHandled = true;
            }

            break;

        case DxuiMouseEventKind::Up:
            if (isLeft && m_isDragging)
            {
                FinishDrag (point);

                isHandled = true;
            }
            else if (isLeft)
            {
                m_pressDriveId.clear();
            }

            break;

        default:
            break;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeEditor::HandleMouse
//
//  While a rename is open, the box has the events over it, and a press or
//  the wheel elsewhere ends it. The right button opens the menu of the
//  node under it, and selects the node.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeEditor::HandleMouse (const DxuiMouseEvent & ev)
{
    RECT                  box       = {};
    const DxuiTreeNode  * node      = nullptr;
    bool                  isOver    = false;
    bool                  isHandled = false;
    bool                  isRight   = ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Right;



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

        return isOver;
    }

    if (isRight)
    {
        node = m_tree->GetNodeAt (m_tree->HitTestRow (ev.positionDip.x, ev.positionDip.y));

        if (node != nullptr)
        {
            m_selectNode (node->id);

            isHandled = ShowMenu (node->id, ev.positionDip.x, ev.positionDip.y);
        }

        return isHandled;
    }

    return HandleDragMouse (ev);
}
