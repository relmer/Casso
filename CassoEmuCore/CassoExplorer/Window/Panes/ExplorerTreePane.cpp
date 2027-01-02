#include "Pch.h"

#include "CassoExplorer/Window/Panes/ExplorerTreePane.h"
#include "CassoExplorer/InspectorWindowSet.h"
#include "CassoExplorer/CassoExplorerNamedControl.h"
#include "CassoExplorer/CassoExplorerWindow.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "CassoExplorer/Window/ExplorerMetrics.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Window/Managers/ExplorerFolderSync.h"
#include "CassoExplorer/Model/FolderWatchPause.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Picker/PickerRequest.h"
#include "CassoExplorer/Window/Managers/CassoLinkDriveManager.h"
#include "CassoExplorer/Window/Managers/ExplorerDragDrop.h"
#include "CassoExplorer/Window/Managers/ExplorerLayout.h"
#include "CassoExplorer/Window/Managers/ExplorerInput.h"
#include "CassoExplorer/Window/Managers/ExplorerClipboard.h"
#include "CassoExplorer/Window/Managers/ExplorerRename.h"
#include "CassoExplorer/Window/Managers/ExplorerCassoTarget.h"
#include "CassoExplorer/Window/Managers/ExplorerProperties.h"
#include "CassoExplorer/Window/Managers/ExplorerMenus.h"
#include "CassoExplorer/CassoExplorerActions.h"
#include "CassoExplorer/Actions/ActionsPartition.h"
#include "CassoExplorer/Model/FilesystemChoices.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "CassoExplorer/Window/Managers/CassoLinkManager.h"
#include "CassoExplorer/Window/Managers/FullSendWindowManager.h"
#include "Seams/Win32ShellItemVerbs.h"
#include "CassoExplorer/Window/Managers/ExplorerTips.h"
#include "CassoExplorer/Window/Managers/ExplorerCommandManager.h"
#include "CassoExplorer/Window/Managers/ExplorerVerbs.h"
#include "CassoExplorer/Window/Managers/ExplorerImageTools.h"
#include "CassoExplorer/Window/Panes/ExplorerAddressBar.h"
#include "CassoExplorer/WozPropertiesDialog.h"
#include "CassoExplorer/Window/Managers/ExplorerOpen.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"
#include "Seams/IDiskPictures.h"
#include "Seams/IShellIcons.h"
#include "CassoExplorer/Window/Managers/ExplorerListMenus.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::ExplorerTreePane
//
////////////////////////////////////////////////////////////////////////////////

ExplorerTreePane::ExplorerTreePane (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::Create
//
//  The tree, as a child of the window, and its settings, handlers and
//  roots once the window has its HWND.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::Create()
{
    CassoExplorerNamedControl<DxuiTreeView>  * tree = m_context.window.CreateChild<CassoExplorerNamedControl<DxuiTreeView>>();



    tree->SetAccessibleName (L"Folders and disk images");
    m_tree = tree;

    m_context.window.SetMouseHandler (m_tree, [this] (const DxuiMouseEvent & ev) { return HandleTreeMouse (ev); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::Configure()
{
    std::vector<DxuiTreeNode>  roots;
    bool                       opened  = false;
    std::wstring               topLink = std::wstring (TreeModel::kLinkCopyTag) + TreeModel::kCassoLinkRootId;



    m_labelTip.SetPopupHost (m_context.window.GetPopupHost());
    m_context.browser.GetTreeRoots (roots);

    m_tree->SetShowCheckboxes (false);
    ExplorerTextStyles::Apply (*m_tree, ExplorerTextStyles::kProse);
    m_tree->SetIndentDip (ExplorerMetrics::kTreeIndentDip);
    m_tree->SetIconLeadDip (ExplorerMetrics::kTreeIconLeadDip);
    m_tree->SetIconGapDip  (ExplorerMetrics::kTreeIconGapDip);
    m_tree->SetLeftPadDip  (ExplorerMetrics::kTreeLeftPadDip);
    m_tree->SetHorizontalScrollEnabled (false);
    m_tree->SetNodes (std::move (roots));
    m_tree->SetChildProvider ([this] (const std::wstring & id) { return m_context.browser.GetTreeChildren (id); });

    //  A known folder whose drive is away has nothing to show, so selecting
    //  it opens nothing; it stays in the tree to be removed.
    m_tree->SetOnSelect ([this] (const std::wstring & id)
    {
        HRESULT               hr   = S_OK;
        const DxuiTreeNode *  node = m_tree->GetNodeAt (m_tree->FindRowById (id));



        if (node != nullptr && node->dimmed)
        {
            return;
        }

        //  Add a CassoLink connection opens its dialog, and the tree goes back
        //  to where the list is.
        if (TreeModel::StripLinkCopy (id) == TreeModel::kAddLinkId)
        {
            m_context.cassoLinkManager.EditConnection (std::string());
            RevealLocationInTree();
            m_context.window.Invalidate();
            return;
        }

        hr = m_context.browser.SelectTreeNode (id);
        IGNORE_RETURN_VALUE (hr, S_OK);
        UpdateReadNode (id);
        m_context.listPane.FillList();
    });

    //  Ctrl+click opens a folder or an image in a new tab. A node with no
    //  location, such as Add a CassoLink connection, is selected instead.
    m_tree->SetOnCtrlClick ([this] (const std::wstring & id)
    {
        int                   row      = m_tree->FindRowById (id);
        const DxuiTreeNode *  node     = m_tree->GetNodeAt (row);
        Location              location;



        if (node == nullptr || node->dimmed)
        {
            return;
        }

        if (TreeModel::StripLinkCopy (id) != TreeModel::kAddLinkId && m_context.browser.TryGetNodeLocation (id, location))
        {
            m_context.browser.GetNavigator().OpenInNewTab (location);
            m_context.listPane.FillList();
            return;
        }

        m_tree->SelectRow (row);
    });

    //  Opening or closing a folder changes which folders are on screen. The
    //  states of Casso and of CassoLink at the top of the pane, not its copy
    //  under This PC, are saved in the preferences.
    m_tree->SetOnExpand ([this, topLink] (const std::wstring & id, bool expanded)
    {
        if (id == TreeModel::kCassoRootId)
        {
            m_context.prefs.treeCassoOpen = expanded;
        }
        else if (id == topLink)
        {
            m_context.prefs.treeCassoLinkOpen = expanded;
        }

        m_context.folderSync.UpdateWatchedFolders();
    });

    //  This PC opens on its first level, and the Casso and CassoLink nodes
    //  as they were last left; the shell's other roots stay closed, as
    //  Explorer's do. Network in particular takes as long as the network
    //  takes to answer.
    for (const auto & [id, open] : { std::pair { std::wstring (TreeModel::kCassoRootId),  m_context.prefs.treeCassoOpen },
                                     std::pair { topLink,                                 m_context.prefs.treeCassoLinkOpen },
                                     std::pair { std::wstring (TreeModel::kThisPcRootId), true } })
    {
        if (open)
        {
            opened = m_tree->SetRowExpanded (m_tree->FindRowById (id), true);
            IGNORE_RETURN_VALUE (opened, true);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::Layout
//
//  The tree has no height until its first layout, so the node revealed at
//  startup is scrolled into view here: to the middle, since the layouts that
//  follow as the window settles can make the tree shorter. A highlighted row
//  on screen stays on screen when the tree gets shorter.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::Layout (const RECT & rect)
{
    int   highlight = m_tree->GetHighlight();
    bool  onScreen  = highlight >= m_tree->GetTopRow() && highlight < m_tree->GetTopRow() + m_tree->GetRowCap();



    m_tree->Layout (rect, m_context.scaler);

    if (m_revealPending && m_tree->GetRowCap() > 0)
    {
        m_tree->SetTopRow (m_tree->GetHighlight() - m_tree->GetRowCap() / 2);
        m_revealPending = false;
    }
    else if (onScreen)
    {
        m_tree->EnsureRowVisible (highlight);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::UpdateLabelTip
//
//  A tree name cut off by the splitter is drawn whole while the pointer is
//  over it, and hidden on any other event.
//
//  Pointer events. The label tip follows every move; a drag armed on a
//  node or one under way, and the hover's end, are ahead of the list's
//  hit test; a press over the tree is after it.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::UpdateLabelTip (const DxuiMouseEvent & ev)
{
    if (ev.kind != DxuiMouseEventKind::Move)
    {
        m_labelTip.Hide();
        return;
    }

    ShowLabelTipAt (ev.positionDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::HandleTreeMouse
//
//  The tree's mouse handler. A press on a drive's, a folder's or an image's
//  node drags it once the pointer has moved far enough, as a list row's
//  press drags the list's selection. The hover is cleared as the pointer
//  moves off the tree, as in Explorer.
//
//  A right-click neither selects nor moves focus, as in Explorer: the hover
//  stays on the node under the pointer, and the menu is the node's. Below
//  the last node, the menu has the pane's options, as Explorer's has.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerTreePane::HandleTreeMouse (const DxuiMouseEvent & ev)
{
    POINT                 point = ev.positionDip;
    bool                  press = ev.kind == DxuiMouseEventKind::Down;
    int                   row   = -1;
    const DxuiTreeNode  * node  = nullptr;
    Location              at;



    if (m_drag.armed)
    {
        if (ev.kind == DxuiMouseEventKind::Up || ev.kind == DxuiMouseEventKind::Leave)
        {
            m_drag.armed = false;
        }
        else if (ev.kind == DxuiMouseEventKind::Move
              && (abs (point.x - m_drag.start.x) > GetSystemMetrics (SM_CXDRAG)
               || abs (point.y - m_drag.start.y) > GetSystemMetrics (SM_CYDRAG)))
        {
            m_drag.armed = false;
            m_context.dragDrop.BeginTreeDrag (m_drag.location);
            m_context.window.Invalidate();
            return true;
        }
    }

    if (ev.kind == DxuiMouseEventKind::Leave || (ev.kind == DxuiMouseEventKind::Move && !ExplorerLayout::Contains (m_tree->GetBounds(), point)))
    {
        if (m_tree->GetHoverRow() >= 0 && !m_tree->IsInteracting())
        {
            m_tree->SetHoverRow (-1);
            m_context.window.Invalidate();
        }

        return m_tree->IsInteracting() && m_tree->OnMouse (ev);
    }

    if (press)
    {
        row  = m_tree->HitTestRow (point.x, point.y);
        node = m_tree->GetNodeAt (row);
    }

    if (press && ev.button != DxuiMouseButton::Right)
    {
        m_context.input.SetFocusPane (ExplorerPane::Tree);
    }

    if (m_menuPress.armed && ev.kind == DxuiMouseEventKind::Up && ev.button == DxuiMouseButton::Right)
    {
        m_menuPress.armed = false;

        if (!ExplorerLayout::Contains (m_tree->GetBounds(), point))
        {
            return true;
        }

        if (m_menuPress.id.empty())
        {
            ShowTreeEmptyMenu (point.x, point.y);
        }
        else
        {
            ShowTreeContextMenu (point.x, point.y, m_menuPress.id);
        }

        return true;
    }

    if (press && ev.button == DxuiMouseButton::Right)
    {
        m_menuPress = MenuPress { row < 0 || node != nullptr, node != nullptr ? node->id : std::wstring() };

        if (node != nullptr)
        {
            m_tree->SetHoverRow (row);
            m_context.window.Invalidate();
        }

        return true;
    }

    if (press && ev.button == DxuiMouseButton::Left && node != nullptr && !node->dimmed && m_context.browser.TryGetNodeLocation (node->id, at)
        && ((at.kind == Location::Kind::AppleDrive && at.innerPath.empty()) || at.kind == Location::Kind::HostFolder || at.kind == Location::Kind::DiskImage))
    {
        m_drag.armed    = true;
        m_drag.start    = point;
        m_drag.location = at;
    }

    return m_tree->OnMouse (ev) || ev.kind != DxuiMouseEventKind::Move;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::TryShortcutKey
//
//  The Menu key and Shift+F10, and File Explorer's keys for Copy as path and
//  Properties, on the selected node. Returns whether the keys are one of
//  those; outHandled is whether the node had a menu or a path to act on.
//
//  Keys, and focus.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerTreePane::TryShortcutKey (const DxuiKeyEvent & ev, bool & outHandled)
{
    const DxuiTreeNode  * node     = nullptr;
    Location              location;
    bool                  copyable = false;
    POINT                 at       = {};



    //  The Menu key and Shift+F10 open the selected node's menu below its
    //  label.
    if (ev.kind == DxuiKeyEventKind::Down && (ev.vk == VK_APPS || (ev.vk == VK_F10 && ev.shift && !ev.ctrl && !ev.alt)))
    {
        node       = m_tree->GetNodeAt (m_tree->GetHighlight());
        outHandled = node != nullptr && m_tree->GetKeyboardMenuPoint (at);

        if (outHandled)
        {
            m_context.window.Invalidate();
            ShowTreeContextMenu (at.x, at.y, node->id);
        }

        return true;
    }

    if (ev.kind != DxuiKeyEventKind::Down || !((ev.ctrl && ev.shift && !ev.alt && ev.vk == 'C') || (ev.alt && !ev.ctrl && ev.vk == VK_RETURN)))
    {
        return false;
    }

    node     = m_tree->GetNodeAt (m_tree->GetHighlight());
    copyable = node != nullptr && m_context.browser.TryGetNodeLocation (node->id, location)
               && location.kind != Location::Kind::Root && location.kind != Location::Kind::RecycleBin;

    if (copyable && ev.vk == 'C')
    {
        DxuiClipboard::SetText (m_context.window.GetHwnd(), L"\"" + BrowserModel::FormatAddress (location) + L"\"");
    }
    else if (copyable)
    {
        m_context.properties.ShowLocationProperties (location);
    }

    outHandled = copyable;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::GetScrollbarMenu
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> ExplorerTreePane::GetScrollbarMenu (POINT point) const
{
    if (!m_tree->IsVisible() || !ExplorerLayout::Contains (m_tree->GetBounds(), point))
    {
        return {};
    }

    return m_tree->GetScrollbarMenu (point);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::ReloadChildren
//
//  The children of a node on display read again; a node not in the tree is
//  read when it is next opened.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::ReloadChildren (const std::wstring & id)
{
    if (m_tree->FindRowById (id) < 0)
    {
        return;
    }

    m_tree->ReplaceChildren (id, m_context.browser.GetTreeChildren (id));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::MoveNodes
//
//  The nodes of a renamed folder take their new ids in place, so the folders
//  open in it stay open.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::MoveNodes (const HostPathMove & move)
{
    m_tree->MapIds ([&move] (const std::wstring & id)
    {
        std::wstring          mapped = id;
        HostPathMove::Effect  effect = TreeModel::MoveId (move, mapped);

        return (effect == HostPathMove::Effect::Replaced) ? std::wstring() : mapped;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::ExpandRowForDrop
//
//  A collapsed node a drag has rested on opens, as in File Explorer's
//  navigation pane, so the drop can go into one of its folders.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::ExpandRowForDrop (int row)
{
    const DxuiTreeNode  * node = m_tree->GetNodeAt (row);



    if (node != nullptr && !node->expanded && (!node->childrenLoaded || !node->children.empty()) && m_tree->SetRowExpanded (row, true))
    {
        m_context.window.Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::ClearDropTarget
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::ClearDropTarget()
{
    m_tree->SetDropRow  (-1);
    m_tree->SetHoverRow (-1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::ReleasePress
//
//  The tree's press is ended before a drag of its node; otherwise the tree
//  would handle the first move after the drag as part of the press.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::ReleasePress()
{
    DxuiMouseEvent  release;



    release.kind   = DxuiMouseEventKind::Up;
    release.button = DxuiMouseButton::Left;
    m_tree->OnMouse (release);
    m_context.input.ReleasePressed();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::TryGetRenameRect
//
//  Over the node's label, to the tree's edge, as File Explorer renames a
//  folder in its navigation pane. The node is scrolled into view first.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerTreePane::TryGetRenameRect (const std::wstring & id, RECT & outRect)
{
    int   row  = m_tree->FindRowById (id);
    RECT  tree = m_tree->GetBounds();



    if (row < 0)
    {
        return false;
    }

    m_tree->EnsureRowVisible (row);

    if (!m_tree->GetLabelTextRect (row, outRect))
    {
        return false;
    }

    outRect.right = (std::max) (outRect.right, (LONG) tree.right - m_context.scaler.ToPx (kRenameEdgeDip));

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::GetNodeRowRect
//
//  A node's row across the tree, scrolled into view first; empty when the
//  node isn't listed.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerTreePane::GetNodeRowRect (const std::wstring & id)
{
    int   row    = m_tree->FindRowById (id);
    int   height = m_tree->GetRowHeight();
    RECT  tree   = m_tree->GetBounds();
    int   top    = 0;



    if (row < 0 || height <= 0)
    {
        return RECT {};
    }

    top = tree.top + (row - m_tree->GetTopRow()) * height;

    if (row < m_tree->GetTopRow() || top + height > tree.bottom)
    {
        m_tree->EnsureRowVisible (row);
        top = tree.top + (row - m_tree->GetTopRow()) * height;
    }

    return RECT { tree.left, top, tree.right, top + height };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::GetNodeBlockRect
//
//  A node's row and the rows of its expanded children, across the tree and
//  clipped to it; empty when the node is not in view.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerTreePane::GetNodeBlockRect (const std::wstring & id) const
{
    int   row    = m_tree->FindRowById (id);
    int   last   = row;
    int   parent = -1;
    int   height = m_tree->GetRowHeight();
    RECT  tree   = m_tree->GetBounds();
    int   top    = tree.top + (row - m_tree->GetTopRow()) * height;
    RECT  block  = {};



    if (row < m_tree->GetTopRow() || top + height > tree.bottom)
    {
        return block;
    }

    for (int next = row + 1; next < m_tree->GetVisibleCount(); next++)
    {
        parent = m_tree->GetParentRow (next);

        while (parent > row)
        {
            parent = m_tree->GetParentRow (parent);
        }

        if (parent != row)
        {
            break;
        }

        last = next;
    }

    block = RECT { tree.left, top, tree.right, (std::min) (tree.bottom, static_cast<LONG> (top + (last - row + 1) * height)) };

    return block;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::RevealLocationInTree
//
//  Expands This PC, or with the all-folders option on the desktop, down to the
//  current location's folder, highlights it and expands it, as File Explorer's
//  navigation pane does when a window opens on a folder.
//  Each path component is matched against the child labels without regard to
//  case, since a restored path need not match the case on disk.
//
//  The location's node revealed: opened to, highlighted and scrolled into
//  view. RefreshTree re-reads the tree, keeping what was open,
//  highlighted and on screen; ReloadChildren re-reads one node's.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::RevealLocationInTree()
{
    Location              location = m_context.browser.GetLocation();
    std::wstring          path     = location.path;
    std::wstring          current  = m_tree->GetHighlightedId();
    int                   casso    = m_tree->FindRowById (TreeModel::kCassoRootId);
    int                   desktop  = m_tree->FindRowById (TreeModel::kDesktopRootId);
    size_t                prefix   = wcslen (TreeModel::kCassoRootId);
    size_t                pcPrefix = wcslen (TreeModel::kThisPcRootId);
    const DxuiTreeNode *  root     = nullptr;
    bool                  wasOpen  = false;
    size_t                known    = 0;
    std::wstring          knownId;
    int                   row      = -1;
    std::wstring          link;
    int                   slot     = 0;
    int                   drive    = 0;
    Location              highlighted;



    //  Home has a node of its own, however the location was reached.
    if (m_context.browser.IsHomeLocation())
    {
        row = m_tree->FindRowById (std::wstring (TreeModel::kShellRootTag) + IShellItemVerbs::kHomeTreeId);

        if (row >= 0)
        {
            m_tree->HighlightRow (row);
            ScrollTreeToRow (row);
        }

        return;
    }

    //  A root has a node. A CassoLink connection, one of its drives, or Drive
    //  Test is under CassoLink at the top of the tree, which is opened down to
    //  it, or else under This PC. A node at the location that is on screen
    //  stays highlighted, as one just clicked is; one off screen, as one
    //  restored with the window can be, gives way to the top's.
    if (location.kind == Location::Kind::Root)
    {
        std::wstring  top     = std::wstring (TreeModel::kLinkCopyTag) + location.path;
        bool          isLink  = TreeModel::TryParseLinkId (location.path, link, slot, drive) || location.path == TreeModel::kDriveTestId;
        int           shown   = m_tree->GetHighlight();
        bool          keep    = TreeModel::StripLinkCopy (current) == location.path && shown >= m_tree->GetTopRow() && shown < m_tree->GetTopRow() + m_tree->GetRowCap();

        if (isLink && !keep)
        {
            for (const std::wstring & tag : { std::wstring (TreeModel::kLinkCopyTag), std::wstring() })
            {
                m_tree->SetRowExpanded (m_tree->FindRowById (tag + TreeModel::kCassoLinkRootId), true);

                if (drive != 0)
                {
                    m_tree->SetRowExpanded (m_tree->FindRowById (tag + TreeModel::MakeLinkId (link)), true);
                }

                if (m_tree->FindRowById (tag + location.path) >= 0)
                {
                    break;
                }
            }
        }

        row = keep ? shown : m_tree->FindRowById (top);
        row = (row >= 0) ? row : m_tree->FindRowById (location.path);

        if (row >= 0)
        {
            m_tree->HighlightRow (row);
            ScrollTreeToRow (row);
        }

        return;
    }

    //  A node the user clicked that is at the location, a directory inside an
    //  image among them, stays highlighted.
    if (m_context.browser.TryGetNodeLocation (current, highlighted) && highlighted == location)
    {
        ScrollTreeToRow (m_tree->GetHighlight());
        return;
    }

    //  A storage card is its node under This PC, and a partition on it the
    //  partition's node under the card, which is opened down to it.
    if (PhysicalCards::IsOnCard (path))
    {
        std::wstring  cardPath = path.substr (0, path.find (L'|'));
        std::wstring  cardId   = std::wstring (TreeModel::kStorageCardTag) + cardPath;
        std::wstring  target   = cardPath == path ? cardId : TreeModel::MakeImageId (false, path);

        if (target != cardId)
        {
            m_tree->SetRowExpanded (m_tree->FindRowById (TreeModel::kThisPcRootId), true);
            m_tree->SetRowExpanded (m_tree->FindRowById (cardId), true);
        }

        if (m_tree->FindRowById (target) < 0)
        {
            target = cardId;
        }

        row = m_tree->FindRowById (target);

        if (row >= 0 && current != target)
        {
            m_tree->HighlightRow (row);
            ScrollTreeToRow (row);
        }

        return;
    }

    if (location.kind == Location::Kind::None || path.size() < 2 || path[1] != L':')
    {
        return;
    }

    //  A node the user clicked already shows the location, possibly under the
    //  Casso root rather than This PC, so it stays highlighted and in view. It
    //  isn't expanded; its arrow expands it.
    if (current.size() >= path.size() && _wcsicmp (current.c_str() + current.size() - path.size(), path.c_str()) == 0)
    {
        ScrollTreeToRow (m_tree->GetHighlight());
        return;
    }

    //  A click on an ADTPro server's folder node, under its connection,
    //  highlights that node, so no other is searched for.
    if (TreeModel::StripLinkCopy (current) == TreeModel::kAdtProId + path)
    {
        ScrollTreeToRow (m_tree->GetHighlight());
        return;
    }

    //  Casso's known folders come first: the deepest one that holds the
    //  location is where the walk starts. The Casso root is closed again when
    //  none does and it was closed before.
    if (casso >= 0)
    {
        root    = m_tree->GetNodeAt (casso);
        wasOpen = (root != nullptr) && root->expanded;

        m_tree->SetRowExpanded (casso, true);
        root = m_tree->GetNodeAt (m_tree->FindRowById (TreeModel::kCassoRootId));

        for (size_t i = 0; root != nullptr && i < root->children.size(); i++)
        {
            const std::wstring &  id     = root->children[i].id;
            std::wstring          folder = (id.size() > prefix) ? id.substr (prefix) : std::wstring();
            bool                  within = !folder.empty() && folder.size() > known
                                        && _wcsnicmp (path.c_str(), folder.c_str(), folder.size()) == 0
                                        && (path.size() == folder.size() || path[folder.size()] == L'\\' || folder.back() == L'\\');

            if (within)
            {
                known   = folder.size();
                knownId = id;
            }
        }

        if (knownId.empty() && !wasOpen)
        {
            m_tree->SetRowExpanded (m_tree->FindRowById (TreeModel::kCassoRootId), false);
        }
    }

    //  With the all-folders option on, This PC is under the desktop, beside the
    //  desktop's own folders, as the user's and OneDrive's; the deepest of
    //  those that contains the location is where the walk starts.
    if (knownId.empty() && desktop >= 0)
    {
        m_tree->SetRowExpanded (desktop, true);
        root = m_tree->GetNodeAt (m_tree->FindRowById (TreeModel::kDesktopRootId));

        for (size_t i = 0; root != nullptr && i < root->children.size(); i++)
        {
            const std::wstring &  id     = root->children[i].id;
            std::wstring          folder = (id.size() > pcPrefix && id.starts_with (TreeModel::kThisPcRootId)) ? id.substr (pcPrefix) : std::wstring();
            bool                  within = !folder.empty() && folder.size() > known
                                        && _wcsnicmp (path.c_str(), folder.c_str(), folder.size()) == 0
                                        && (path.size() == folder.size() || path[folder.size()] == L'\\' || folder.back() == L'\\');

            if (within)
            {
                known   = folder.size();
                knownId = id;
            }
        }
    }

    //  The walk ends at the image file, and a partition of it or the volume
    //  in one is found below by its node's id.
    row = knownId.empty() ? WalkTreeLabels (m_tree->FindRowById (TreeModel::kThisPcRootId), path.substr (0, path.find (L'|')))
                          : WalkTreeLabels (m_tree->FindRowById (knownId), path.substr (known, path.find (L'|') - known));

    if (row < 0)
    {
        return;
    }

    row = RevealPartitionSteps (row, path, !knownId.empty(), location.kind == Location::Kind::Partition);

    //  The open folder's row is highlighted, and only its parents expand.
    m_tree->HighlightRow (row);
    ScrollTreeToRow (row);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::UpdateReadNode
//
//  An image is read when it is selected. Its node is marked when the image
//  doesn't open, and its expander is removed when it has no children.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::UpdateReadNode (const std::wstring & id)
{
    DxuiTreeNode    fresh;
    DxuiTreeNode  * node = m_tree->GetNodeAtMutable (m_tree->FindRowById (id));



    if (node == nullptr || !m_context.browser.TryGetTreeNode (id, fresh))
    {
        return;
    }

    node->iconBroken = fresh.iconBroken;

    if (fresh.childrenLoaded && !node->childrenLoaded)
    {
        m_tree->ReplaceChildren (id, {});
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::ApplyChildChecks
//
//  A folder whose subfolder check finished is drawn with an expander or
//  without one. A folder already opened isn't changed.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::ApplyChildChecks()
{
    bool  changed = false;



    for (const auto & [id, expands] : m_context.browser.ApplyChildChecks())
    {
        DxuiTreeNode  * node = m_tree->GetNodeAtMutable (m_tree->FindRowById (id));

        if (node == nullptr || !node->children.empty() || node->childrenLoaded == !expands)
        {
            continue;
        }

        node->childrenLoaded = !expands;
        changed              = true;
    }

    if (changed)
    {
        m_context.window.Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::ScrollTreeToRow
//
//  Into view now, or at the first layout when the tree has no height yet.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::ScrollTreeToRow (int row)
{

    if (m_tree->GetRowCap() > 0)
    {
        m_tree->EnsureRowVisible (row);
    }
    else
    {
        m_revealPending = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::RevealPartitionSteps
//
//  From the image file's row, each partition step of the path in turn: its
//  group's node, when it has one, its partition's node and the volume in it
//  are opened, and the row returned is
//  the last partition's for a partition's location, or else its volume's.
//
////////////////////////////////////////////////////////////////////////////////

int ExplorerTreePane::RevealPartitionSteps (int row, const std::wstring & path, bool underCasso, bool isPartition)
{
    size_t  bar       = path.find (L'|');
    int     group     = -1;
    int     partition = -1;
    int     volume    = -1;



    while (bar != std::wstring::npos)
    {
        size_t        next   = path.find (L'|', bar + 1);
        std::wstring  prefix = path.substr (0, next);

        m_tree->SetRowExpanded (row, true);

        group = m_tree->FindRowById (m_context.browser.GetTreeModel().GetImageNodes().GetPartitionGroupId (underCasso, prefix));

        if (group >= 0)
        {
            m_tree->SetRowExpanded (group, true);
        }

        partition = m_tree->FindRowById (TreeModel::MakePartitionId (underCasso, prefix));

        if (partition >= 0)
        {
            m_tree->SetRowExpanded (partition, true);
        }

        volume = m_tree->FindRowById (TreeModel::MakeImageId (underCasso, prefix));

        if (next == std::wstring::npos)
        {
            return (isPartition && partition >= 0) ? partition : (volume >= 0) ? volume : row;
        }

        row = (volume >= 0) ? volume : (partition >= 0) ? partition : row;
        bar = next;
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::WalkTreeLabels
//
//  Expands down from a row one path component at a time, matching each against
//  the child labels without regard to case, and returns the deepest row
//  reached. A drive's label is its volume name, so a drive is matched by the
//  letter its id ends with instead.
//
////////////////////////////////////////////////////////////////////////////////

int ExplorerTreePane::WalkTreeLabels (int row, const std::wstring & path)
{
    size_t  start = 0;



    if (row < 0)
    {
        return -1;
    }

    while (start < path.size())
    {
        size_t                slash = path.find (L'\\', start);
        std::wstring          label = path.substr (start, (slash == std::wstring::npos) ? std::wstring::npos : slash - start);
        const DxuiTreeNode *  node  = nullptr;
        int                   next  = -1;

        start = (slash == std::wstring::npos) ? path.size() : slash + 1;

        if (label.empty())
        {
            continue;
        }

        //  A folder whose subfolder check hasn't finished has no expander yet,
        //  so its children are read here.
        if (DxuiTreeNode * pending = m_tree->GetNodeAtMutable (row); pending != nullptr && pending->childrenLoaded && pending->children.empty())
        {
            pending->childrenLoaded = false;
        }

        m_tree->SetRowExpanded (row, true);
        node = m_tree->GetNodeAt (row);

        for (size_t i = 0; node != nullptr && i < node->children.size() && next < 0; i++)
        {
            const std::wstring &  childLabel = node->children[i].label;
            bool                  isDrive    = label.size() == 2 && label[1] == L':';

            if (isDrive ? (_wcsnicmp (node->children[i].id.c_str() + wcslen (TreeModel::kThisPcRootId), label.c_str(), 2) == 0)
                        : (_wcsicmp (childLabel.c_str(), label.c_str()) == 0))
            {
                next = m_tree->FindRowById (node->children[i].id);
            }
        }

        if (next < 0)
        {
            break;
        }

        row = next;
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::RefreshTree
//
//  Reads the whole tree again in place, as Explorer's F5 does: the roots, then
//  each open node in row order, which puts every parent ahead of its children.
//  What is open, highlighted and on screen stays, by the tree's own merge.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::RefreshTree()
{
    std::vector<std::wstring>  open;
    std::vector<DxuiTreeNode>  roots;
    int                        row = 0;



    for (row = 0; row < m_tree->GetVisibleCount(); row++)
    {
        const DxuiTreeNode *  node = m_tree->GetNodeAt (row);

        if (node != nullptr && node->expanded)
        {
            open.push_back (node->id);
        }
    }

    m_context.browser.GetTreeModel().InvalidateAll();
    m_context.browser.GetTreeRoots (roots);
    m_tree->ReplaceRoots (std::move (roots));

    for (const std::wstring & id : open)
    {
        if (m_tree->FindRowById (id) >= 0)
        {
            m_tree->ReplaceChildren (id, m_context.browser.GetTreeChildren (id));
        }
    }

    m_context.folderSync.UpdateWatchedFolders();
    m_context.dragDrop.RefreshDropTarget();
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::RefreshTreeIcons
//
//  A folder's icon is read in the background; until then its row draws a
//  plain folder.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::RefreshTreeIcons()
{
    DxuiTreeNode  fresh;
    int           row = 0;



    for (row = 0; row < m_tree->GetVisibleCount(); row++)
    {
        DxuiTreeNode *  node = m_tree->GetNodeAtMutable (row);

        if (node != nullptr && m_context.browser.TryGetTreeNode (node->id, fresh))
        {
            node->icon = fresh.icon;
        }
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::ShowTreeContextMenu
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::ShowTreeContextMenu (int x, int y, const std::wstring & id)
{
    std::vector<DxuiPopupMenuItem>  items;
    std::wstring                    folder;
    Location                        location;
    bool                            hasFolder   = m_context.browser.TryGetNodePath (id, folder);
    bool                            hasLocation = m_context.browser.TryGetNodeLocation (id, location);
    bool                            isCard      = hasLocation && PhysicalCards::IsCardPath (location.path);
    const DxuiTreeNode            * node        = m_tree->GetNodeAt (m_tree->FindRowById (id));



    //  A picker has its own menu, with the commands of a file dialog.
    if (m_context.IsPicker())
    {
        m_context.listPane.GetMenus().GetPickerMenus().ShowTreeMenu (x, y, id);
        return;
    }

    m_context.menus.GetMenuCommands().clear();

    //  A known folder that is not there offers only its removal; every other
    //  command acts on a folder that cannot be opened.
    if (node != nullptr && node->dimmed)
    {
        hasLocation = false;
    }

    //  A folder on the disk has Explorer's row of Cut, Copy, Paste, Rename and
    //  Delete, and a drive Copy and Paste.
    if (hasLocation && location.kind == Location::Kind::AppleDrive && location.innerPath.empty())
    {
        AddAppleDriveIconRow (items, location);
    }

    if (hasLocation && !isCard && (location.kind == Location::Kind::HostFolder || location.kind == Location::Kind::DiskImage))
    {
        AddTreeIconRow (items, location.path, id, location.kind == Location::Kind::HostFolder && location.path.size() <= 3);
    }

    //  Explorer's first command expands or collapses the node, in a group
    //  of its own.
    if (node != nullptr && (!node->childrenLoaded || !node->children.empty()))
    {
        m_context.menus.AddMenuCommand (items, node->expanded ? L"&Collapse" : L"&Expand", [this, id, expand = !node->expanded]()
        {
            int   row     = m_tree->FindRowById (id);
            bool  changed = (row >= 0) && m_tree->SetRowExpanded (row, expand);

            if (changed)
            {
                m_context.window.Invalidate();
            }
        });
        m_context.menus.GetMenuCommands().back()->menuSvg = m_context.menus.GetMenuSvg (node->expanded ? L"windows.collapse" : L"windows.expand");
    }

    //  The open rows follow Collapse in its group, with no Open, as in File
    //  Explorer's navigation pane.
    if (hasLocation)
    {
        m_context.menus.AddOpenRows (items, location, false);
    }

    //  The Full Send folder's row under CassoLink opens the Full Send window.
    if (hasLocation && TreeModel::StripLinkCopy (id).starts_with (TreeModel::kAdtProId) && _wcsicmp (location.path.c_str(), m_context.fullSendWindows.GetFullSendFolder().c_str()) == 0)
    {
        m_context.menus.AddMenuCommand (items, L"Full Send &status", [this]() { m_context.fullSendWindows.ShowFullSendWindow (true); });
    }

    //  A storage card is erased and given an Apple layout. It doesn't have a
    //  disk image's commands.
    //  A drive letter on a storage card can be initialized too, as a card
    //  with only Windows volumes has no storage card node.
    if (!isCard && hasLocation && location.kind == Location::Kind::HostFolder)
    {
        m_context.opener.AddInitializeRow (items, location.path);
    }

    if (isCard)
    {
        std::wstring  card = location.path;

        items.push_back (DxuiPopupMenuItem::ForSeparator());
        AddOpenRow (items, location);

        if (InspectorWindowSet::CanInspect (card))
        {
            m_context.menus.AddMenuCommand (items, ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::InspectDiskImage), [this, card]() { m_context.imageTools.InspectDiskImages ({ card }); });
        }

        items.push_back (DxuiPopupMenuItem::ForSeparator());
        m_context.menus.AddMenuCommand (items, L"&Initialize card for Apple...", [this, card]() { m_context.opener.InitializeCard (card); });
        m_context.menus.GetMenuCommands().back()->menuImage = m_context.shellIcons.GetForKind (IShellIcons::Kind::AppleMachine);
        items.push_back (DxuiPopupMenuItem::ForSeparator());
    }

    //  A disk image's Casso commands, as its row in the list has them.
    if (hasLocation && !isCard && location.kind == Location::Kind::DiskImage)
    {
        std::wstring                image     = location.path;
        bool                        partition = ActionsPartition::IsPartitionPath (image);
        bool                        inspect   = InspectorWindowSet::CanInspect (image);
        CassoExplorerActions::Verb  labelVerb = CassoExplorerActions::Verb::Separator;

        items.push_back (DxuiPopupMenuItem::ForSeparator());

        //  A partition has Open, Inspect / repair and the partition commands,
        //  as its row in the list has.
        if (partition)
        {
            AddOpenRow (items, location);
        }
        else
        {
            AddCassoSubmenu (items, image);
    m_context.linkDrives.AddWriteToFloppyMenu (items, items.size(), image);
        }

        if (inspect)
        {
            m_context.menus.AddMenuCommand (items, ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::InspectDiskImage), [this, image]() { m_context.imageTools.InspectDiskImages ({ image }); });
        }

        if (inspect && !partition)
        {
            AddCompareRows (items, image);
        }

        items.push_back (DxuiPopupMenuItem::ForSeparator());

        //  Format and Krunch act on the image the list shows, so the image is
        //  opened first.
        if (partition)
        {
            AddPartitionRows (items, image);
        }
        else
        {
            m_context.menus.AddMenuCommand (items, ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::ExtractFiles), [this, image]() { m_context.imageTools.ExtractImageFiles (image); });
            m_context.menus.GetMenuCommands().back()->menuSvg = m_context.menus.GetMenuSvg (L"windows.compressedfile.extract");
        }

        if (!partition && m_context.actions.IsImagePascal (image, true))
        {
            m_context.menus.AddMenuCommand (items, ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::Krunch), [this, location]()
            {
                m_context.addressBar.GoToLocation (location);
                m_context.verbs.RunVerb (CassoExplorerActions::Verb::Krunch);
            }, L"", ExplorerMenus::GetVerbMenuGlyph (CassoExplorerActions::Verb::Krunch));
        }

        if (!partition && CassoExplorerActions::TryGetVolumeLabelVerb (m_context.actions.GetImageKind (image, true), labelVerb))
        {
            m_context.menus.AddMenuCommand (items, ExplorerMenus::GetVerbLabel (labelVerb), [this, location, labelVerb]()
            {
                m_context.addressBar.GoToLocation (location);
                m_context.verbs.RunVerb (labelVerb);
            });
        }

        if (!partition)
        {
            m_context.menus.AddMenuCommand (items, ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::Format), [this, location]()
            {
                m_context.addressBar.GoToLocation (location);
                m_context.verbs.RunVerb (CassoExplorerActions::Verb::Format);
            }, L"", ExplorerMenus::GetVerbMenuGlyph (CassoExplorerActions::Verb::Format));
            m_context.menus.GetMenuCommands().back()->menuSvg = m_context.menus.GetMenuSvg (ExplorerMenus::GetVerbMenuSvgName (CassoExplorerActions::Verb::Format));
        }

        items.push_back (DxuiPopupMenuItem::ForSeparator());

        if (ExplorerProperties::IsWozImage (image))
        {
            m_context.menus.AddMenuCommand (items, L"&Disk properties", [this, image]() { m_context.properties.ShowWozProperties (image, WozPropertiesDialog::kInfoTab); });
            m_context.menus.GetMenuCommands().back()->menuImage = m_context.shellIcons.GetForKind (IShellIcons::Kind::DiskImage);
        }

        if (ExplorerProperties::IsTrackstarImage (image))
        {
            m_context.menus.AddMenuCommand (items, L"&Disk properties", [this, image]() { m_context.properties.ShowTrackstarProperties (image); });
            m_context.menus.GetMenuCommands().back()->menuImage = m_context.shellIcons.GetForKind (IShellIcons::Kind::DiskImage);
        }

        if (m_context.app.pictures != nullptr && m_context.app.pictures->HasThumbnail (image))
        {
            m_context.menus.AddMenuCommand (items, L"Remove thum&bnail", [this, image]()
            {
                HRESULT  removed = m_context.app.pictures->RemoveThumbnail (image);

                IGNORE_RETURN_VALUE (removed, S_OK);
            });
        }
    }

    //  A partition with no volume to open has the partition commands too.
    if (hasLocation && location.kind == Location::Kind::Partition && ActionsPartition::IsPartitionPath (location.path))
    {
        std::wstring  partition = location.path;

        items.push_back (DxuiPopupMenuItem::ForSeparator());
        AddOpenRow (items, location);

        if (InspectorWindowSet::CanInspect (partition))
        {
            m_context.menus.AddMenuCommand (items, ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::InspectDiskImage), [this, partition]() { m_context.imageTools.InspectDiskImages ({ partition }); });
        }

        items.push_back (DxuiPopupMenuItem::ForSeparator());
        AddPartitionRows (items, partition);
        items.push_back (DxuiPopupMenuItem::ForSeparator());
    }

    if (hasFolder && m_context.browser.CanRemoveFromCasso (id))
    {
        m_context.menus.AddMenuCommand (items, L"&Remove from Casso", [this, folder]() { m_context.folderSync.ChangeKnownFolder (folder, false); });
        m_context.menus.GetMenuCommands().back()->menuSvg = m_context.menus.GetMenuSvg (L"casso.cassowary.remove");
    }
    else if (hasFolder && m_context.browser.CanAddToCasso (id))
    {
        m_context.menus.AddMenuCommand (items, L"&Add to Casso", [this, folder]() { m_context.folderSync.ChangeKnownFolder (folder, true); });
        m_context.menus.GetMenuCommands().back()->menuSvg = m_context.menus.GetMenuSvg (L"casso.cassowary");
    }

    m_context.cassoLinkManager.AddConnectionRows (items, hasLocation, location);

    if (hasLocation && location.kind == Location::Kind::Root)
    {
        AddRootRows (items, location, x, y);
    }

    //  The Recycle Bin's node empties it, as Explorer's does.
    if (hasLocation && location.kind == Location::Kind::RecycleBin)
    {
        m_context.menus.AddMenuCommand (items, ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::EmptyRecycleBin), [this]()
        {
            HRESULT  hr = m_context.shellVerbs.EmptyRecycleBin (m_context.window.GetHwnd());

            IGNORE_RETURN_VALUE (hr, S_OK);
            m_context.folderSync.RefreshAfterHostChange();
        });
        m_context.menus.GetMenuCommands().back()->menuSvg = m_context.menus.GetMenuSvg (ExplorerMenus::GetVerbMenuSvgName (CassoExplorerActions::Verb::EmptyRecycleBin));
    }
    else if (hasLocation && location.kind != Location::Kind::Root && location.kind != Location::Kind::AppleDrive)
    {
        //  One group, as in File Explorer: Windows' commands, Copy as path,
        //  New and Properties follow the open and pin rows.
        if (location.kind == Location::Kind::HostFolder && location.path.size() > 3)
        {
            m_context.menus.AddWindowsCommands (items, { location.path }, Win32ExplorerCommandEntries::ItemKind::Folder);
        }

        if (location.kind == Location::Kind::HostFolder)
        {
            m_context.menus.AddShellMenuCommands (items, { location.path });
        }

        //  File Explorer's drive has no Copy as path.
        if (location.kind != Location::Kind::HostFolder || location.path.size() > 3)
        {
            m_context.menus.AddMenuCommand (items, L"Copy as &path", [this, location]()
            {
                DxuiClipboard::SetText (m_context.window.GetHwnd(), L"\"" + BrowserModel::FormatAddress (location) + L"\"");
            }, L"Ctrl+Shift+C", s_kpszMdl2CopyPath);
            m_context.menus.GetMenuCommands().back()->menuSvg = m_context.menus.GetMenuSvg (L"windows.copyaspath");
        }

        if (location.kind == Location::Kind::HostFolder)
        {
            std::shared_ptr<DxuiCommand>    parent    = std::make_shared<DxuiCommand>();
            std::shared_ptr<DxuiCommand>    newFolder = std::make_shared<DxuiCommand>();
            std::shared_ptr<DxuiCommand>    newDisk   = std::make_shared<DxuiCommand>();
            std::vector<DxuiPopupMenuItem>  choices;

            newFolder->label    = ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::NewFolder);
            newFolder->menuSvg  = m_context.menus.GetMenuSvg (L"newfolder");
            newFolder->dispatch = [this, location]() { m_context.addressBar.GoToLocation (location); m_context.verbs.RunVerb (CassoExplorerActions::Verb::NewFolder); };
            newDisk->label      = ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::NewDisk);
            newDisk->menuSvg    = m_context.menus.GetMenuSvg (L"casso.floppy525");
            newDisk->dispatch   = [this, location]() { m_context.addressBar.GoToLocation (location); m_context.verbs.RunVerb (CassoExplorerActions::Verb::NewDisk); };

            m_context.menus.AddNewChoices (choices, location, newFolder, newDisk);

            parent->label     = L"Ne&w";
            parent->menuGlyph = s_kpszMdl2Add;
            parent->menuSvg   = m_context.menus.GetMenuSvg (L"windows.newitem");
            items.push_back (DxuiPopupMenuItem::ForSubmenu (parent, std::move (choices)));

            m_context.menus.GetMenuCommands().push_back (std::move (parent));
            m_context.menus.GetMenuCommands().push_back (std::move (newFolder));
            m_context.menus.GetMenuCommands().push_back (std::move (newDisk));
        }

        m_context.menus.AddMenuCommand (items, L"P&roperties", [this, location]() { m_context.properties.ShowLocationProperties (location); }, L"Alt+Enter");
        m_context.menus.GetMenuCommands().back()->menuGlyph = s_kpszMdl2Repair;
        m_context.menus.GetMenuCommands().back()->menuSvg   = m_context.menus.GetMenuSvg (L"windows.properties");
    }

    //  A folder on the disk has the commands installed apps add, then the
    //  shell's own menu, as in Explorer's.
    if (hasLocation && location.kind == Location::Kind::HostFolder)
    {
        POINT  screen = { x, y };

        ClientToScreen (m_context.window.GetHwnd(), &screen);

        m_context.menus.AddPackagedCommandsFor (items, { location.path }, (location.path.size() <= 3) ? Win32ExplorerCommandEntries::ItemKind::Drive : Win32ExplorerCommandEntries::ItemKind::Folder);

        m_context.menus.AddMenuEnd (items, [this, location, screen]()
        {
            HRESULT           hr    = S_OK;
            FolderWatchPause  pause;

            //  The menu has Delete.
            pause.Start ({ location.path });

            hr = m_context.shellVerbs.ShowShellMenu (m_context.window.GetHwnd(), { location.path }, screen, {});

            IGNORE_RETURN_VALUE (hr, S_OK);
        });
    }

    ExplorerListMenus::RemoveExtraSeparators (items);

    if (!items.empty())
    {
        DxuiContextMenu::Show (*m_context.window.GetPopupHost(), x, y, std::move (items));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::AddOpenRow
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::AddOpenRow (std::vector<DxuiPopupMenuItem> & items, const Location & location)
{
    m_context.menus.AddMenuCommand (items, ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::Open), [this, location]() { m_context.addressBar.GoToLocation (location); }, L"Enter");
    m_context.menus.GetMenuCommands().back()->menuGlyph = ExplorerMenus::GetVerbMenuGlyph (CassoExplorerActions::Verb::Open);
    m_context.menus.GetMenuCommands().back()->menuSvg   = m_context.menus.GetMenuSvg (ExplorerMenus::GetVerbMenuSvgName (CassoExplorerActions::Verb::Open));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::AddCassoSubmenu
//
//  Casso's drive commands for an image, in a submenu as the list has them.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::AddCassoSubmenu (std::vector<DxuiPopupMenuItem> & items, const std::wstring & image)
{
    std::vector<DxuiPopupMenuItem>  choices;
    std::shared_ptr<DxuiCommand>    parent  = std::make_shared<DxuiCommand>();



    m_context.menus.AddMenuCommand (choices, m_context.cassoTarget.GetOpenLabel().c_str(), [this, image]() { m_context.cassoTarget.OpenInNewCasso (image); });
    m_context.menus.GetMenuCommands().back()->menuImage = m_context.shellIcons.GetForKind (IShellIcons::Kind::Casso);
    m_context.menus.AddChooseMachine (choices, [image]() { return image; });
    choices.push_back (DxuiPopupMenuItem::ForSeparator());
    m_context.menus.AddMenuCommand (choices, ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::InsertDrive1),   [this, image]() { m_context.cassoTarget.InsertIntoDrive (image, 1); });
    m_context.menus.GetMenuCommands().back()->menuSvg   = m_context.menus.GetMenuSvg (L"casso.floppy525");
    m_context.menus.AddMenuCommand (choices, ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::InsertDrive2),   [this, image]() { m_context.cassoTarget.InsertIntoDrive (image, 2); });
    m_context.menus.GetMenuCommands().back()->menuSvg   = m_context.menus.GetMenuSvg (L"casso.floppy525");

    parent->label     = L"Open in C&asso";
    parent->menuImage = m_context.shellIcons.GetForKind (IShellIcons::Kind::Casso);

    items.push_back (DxuiPopupMenuItem::ForSubmenu (parent, std::move (choices)));
    m_context.menus.GetMenuCommands().push_back (std::move (parent));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::AddCompareRows
//
//  Select for compare stores the image. Compare to opens the stored image
//  against this one, once a different image is stored.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::AddCompareRows (std::vector<DxuiPopupMenuItem> & items, const std::wstring & image)
{
    std::wstring  label;



    m_context.menus.AddMenuCommand (items, ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::SelectForCompare), [this, image]() { m_context.actions.SetComparePick (image); });

    if (m_context.actions.CanCompareToPick (image))
    {
        label = std::format (L"Co&mpare to \"{}\"", std::filesystem::path (m_context.actions.GetComparePick()).filename().wstring());

        m_context.menus.AddMenuCommand (items, label.c_str(), [this, image]() { m_context.imageTools.CompareToPick (image); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::AddPartitionRows
//
//  The list's partition verbs, run on the node's partition rather than on
//  the list's location.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::AddPartitionRows (std::vector<DxuiPopupMenuItem> & items, const std::wstring & partition)
{
    std::vector<CassoExplorerActions::Verb>  verbs;



    ActionsPartition::AddVerbs (true, verbs);

    for (CassoExplorerActions::Verb verb : verbs)
    {
        m_context.menus.AddMenuCommand (items, ExplorerMenus::GetVerbLabel (verb), [this, verb, partition]()
        {
            if (verb == CassoExplorerActions::Verb::CopyPartitionToImage)
            {
                m_context.imageTools.CopyPartitionToImage (partition);
            }
            else
            {
                m_context.imageTools.ReplacePartition (partition);
            }
        }, L"", ExplorerMenus::GetVerbMenuGlyph (verb));
        m_context.menus.GetMenuCommands().back()->menuSvg = m_context.menus.GetMenuSvg (ExplorerMenus::GetVerbMenuSvgName (verb));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::AddRootRows
//
//  File Explorer's rows for This PC's node: the network commands and
//  Properties; and for This PC and Home, Customize menu and, when Settings
//  turns it on, Show more options.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::AddRootRows (std::vector<DxuiPopupMenuItem> & items, const Location & location, int x, int y)
{
    static constexpr const wchar_t *  s_kThisPcId = L"::{20D04FE0-3AEA-1069-A2D8-08002B30309D}";
    bool                              thisPc      = location.path == TreeModel::kThisPcRootId;
    bool                              home        = location.path.empty() || location.path == IShellItemVerbs::kHomeId;
    std::wstring                      shellId     = thisPc ? std::wstring (s_kThisPcId) : std::wstring (IShellItemVerbs::kHomeId);
    HWND                              owner       = m_context.window.GetHwnd();
    POINT                             screen      = { x, y };



    if (!thisPc && !home)
    {
        return;
    }

    ClientToScreen (owner, &screen);

    if (thisPc)
    {
        m_context.menus.AddMenuCommand (items, L"Add a &network location", []()
        {
            ShellExecuteW (nullptr, L"open", L"rundll32.exe", L"shwebsvc.dll,AddNetPlaceRunDll", nullptr, SW_SHOWNORMAL);
        });
        m_context.menus.GetMenuCommands().back()->menuSvg = m_context.menus.GetMenuSvg (L"windows.addnetworklocation");

        m_context.menus.AddMenuCommand (items, L"&Map network drive...", []()
        {
            ShellExecuteW (nullptr, L"open", L"rundll32.exe", L"shell32.dll,SHHelpShortcuts_RunDLL Connect", nullptr, SW_SHOWNORMAL);
        });
        m_context.menus.GetMenuCommands().back()->menuSvg = m_context.menus.GetMenuSvg (L"windows.mapnetworkdrive");

        m_context.menus.AddMenuCommand (items, L"Dis&connect network drive...", []()
        {
            ShellExecuteW (nullptr, L"open", L"rundll32.exe", L"shell32.dll,SHHelpShortcuts_RunDLL Disconnect", nullptr, SW_SHOWNORMAL);
        });
        m_context.menus.GetMenuCommands().back()->menuSvg = m_context.menus.GetMenuSvg (L"windows.disconnectnetworkdrive");

        m_context.menus.AddMenuCommand (items, L"P&roperties", [owner, shellId]()
        {
            SHELLEXECUTEINFOW  info = { sizeof (info) };
            std::wstring       file = L"shell:" + shellId;
            BOOL               ran  = FALSE;

            info.fMask  = SEE_MASK_INVOKEIDLIST;
            info.hwnd   = owner;
            info.lpVerb = L"properties";
            info.lpFile = file.c_str();
            info.nShow  = SW_SHOWNORMAL;
            ran         = ShellExecuteExW (&info);

            IGNORE_RETURN_VALUE (ran, TRUE);
        }, L"Alt+Enter");
        m_context.menus.GetMenuCommands().back()->menuSvg = m_context.menus.GetMenuSvg (L"windows.properties");
    }

    m_context.menus.AddMenuEnd (items, [this, owner, shellId, screen]()
    {
        HRESULT  hr = m_context.shellVerbs.ShowShellMenu (owner, { shellId }, screen, {});

        IGNORE_RETURN_VALUE (hr, S_OK);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::AddAppleDriveIconRow
//
//  A linked Apple's drive has Paste atop its menu, as a drop on the drive:
//  an image is written to the disk, or files copied onto it. It is grayed
//  with no files to paste, as in File Explorer.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::AddAppleDriveIconRow (std::vector<DxuiPopupMenuItem> & items, const Location & drive)
{
    std::shared_ptr<DxuiCommand>                     command = std::make_shared<DxuiCommand>();
    std::vector<std::shared_ptr<const DxuiCommand>>  iconCommands;



    command->id        = (int) CassoExplorerActions::Verb::Paste;
    command->label     = ExplorerMenus::GetVerbLabel (CassoExplorerActions::Verb::Paste);
    command->glyph     = ExplorerMenus::GetVerbGlyph (CassoExplorerActions::Verb::Paste);
    command->menuSvg   = m_context.menus.GetMenuSvg (ExplorerMenus::GetVerbMenuSvgName (CassoExplorerActions::Verb::Paste));
    command->isEnabled = [this]() { return m_context.shellVerbs.ClipboardHasFiles(); };
    command->dispatch  = [this, drive]() { m_context.dragDrop.PasteOnAppleDrive (drive); };

    iconCommands.push_back (command);
    m_context.menus.GetMenuCommands().push_back (std::move (command));

    for (DxuiPopupMenuItem & item : m_context.menus.GetPrimaryItems (std::move (iconCommands)))
    {
        items.push_back (std::move (item));
    }

    items.push_back (DxuiPopupMenuItem::ForSeparator());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::AddTreeIconRow
//
//  Add a folder's Cut, Copy, Paste, Rename and Delete as buttons atop the
//  menu, as File Explorer does for a node, or a drive's Copy and Paste. Cut and Copy place the folder on
//  the clipboard as a file, Paste goes into it while the clipboard has
//  files, Rename edits the node's label, and Delete moves the folder to the
//  Recycle Bin.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::AddTreeIconRow (std::vector<DxuiPopupMenuItem> & items, const std::wstring & folder, const std::wstring & id, bool drive)
{
    static constexpr CassoExplorerActions::Verb  kIconVerbs[] =
    {
        CassoExplorerActions::Verb::Cut,
        CassoExplorerActions::Verb::Copy,
        CassoExplorerActions::Verb::Paste,
        CassoExplorerActions::Verb::Rename,
        CassoExplorerActions::Verb::Delete,
    };
    std::vector<std::shared_ptr<const DxuiCommand>>  iconCommands;



    for (CassoExplorerActions::Verb verb : kIconVerbs)
    {
        std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();

        //  A drive has only Copy and Paste of these. Paste is grayed with no
        //  files to paste, as in File Explorer.
        if (drive && verb != CassoExplorerActions::Verb::Copy && verb != CassoExplorerActions::Verb::Paste)
        {
            continue;
        }

        if (verb == CassoExplorerActions::Verb::Paste)
        {
            command->isEnabled = [this]() { return m_context.shellVerbs.ClipboardHasFiles(); };
        }

        command->id        = (int) verb;
        command->label     = ExplorerMenus::GetVerbLabel (verb);
        command->glyph     = ExplorerMenus::GetVerbGlyph (verb);
        command->menuSvg   = m_context.menus.GetMenuSvg (ExplorerMenus::GetVerbMenuSvgName (verb));
        command->menuImage = m_context.menus.GetVerbMenuImage (verb);
        command->dispatch  = [this, verb, folder, id]()
        {
            HRESULT           hr    = S_OK;
            FolderWatchPause  pause;

            if (verb == CassoExplorerActions::Verb::Paste)
            {
                m_context.clipboard.PasteHere (folder);
                return;
            }

            if (verb == CassoExplorerActions::Verb::Rename)
            {
                m_context.rename.BeginTreeRename (id);
                return;
            }

            if (verb == CassoExplorerActions::Verb::Delete)
            {
                pause.Start ({ folder });

                hr = m_context.shellVerbs.Recycle (m_context.window.GetHwnd(), { folder });

                pause.Stop();

                if (FAILED (hr) && hr != HRESULT_FROM_WIN32 (ERROR_CANCELLED))
                {
                    m_context.window.ShowMessage (L"The selected items could not be deleted.", MB_ICONWARNING);
                }

                m_context.folderSync.RefreshAfterHostChange();
            }
            else
            {
                hr = m_context.shellVerbs.PlaceOnClipboard (m_context.window.GetHwnd(), { folder }, verb == CassoExplorerActions::Verb::Cut);
            }

            IGNORE_RETURN_VALUE (hr, S_OK);
        };
        iconCommands.push_back (command);
        m_context.menus.GetMenuCommands().push_back (std::move (command));
    }

    for (DxuiPopupMenuItem & item : m_context.menus.GetPrimaryItems (std::move (iconCommands)))
    {
        items.push_back (std::move (item));
    }

    items.push_back (DxuiPopupMenuItem::ForSeparator());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::ShowTreeEmptyMenu
//
//  The pane's own options, as Explorer's menu below its last node has them,
//  each kept across runs.
//
//  The menu below the tree's last node, and the pane options it sets.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::ShowTreeEmptyMenu (int x, int y)
{
    std::vector<DxuiPopupMenuItem>  items;



    //  A picker changes no file and opens no menu of file commands.
    if (m_context.IsPicker())
    {
        return;
    }

    m_context.menus.GetMenuCommands().clear();

    AddNavPaneToggle (items, L"Show This &PC",          &CassoExplorerPrefs::navShowThisPc);
    AddNavPaneToggle (items, L"Show &Network",          &CassoExplorerPrefs::navShowNetwork);
    AddNavPaneToggle (items, L"Show &libraries",        &CassoExplorerPrefs::navShowLibraries);
    AddNavPaneToggle (items, L"Show &all folders",      &CassoExplorerPrefs::navShowAllFolders);
    AddNavPaneToggle (items, L"&Expand to open folder", &CassoExplorerPrefs::navExpandToCurrent);

    if (m_context.app.links != nullptr)
    {
        items.push_back (DxuiPopupMenuItem::ForSeparator());
        m_context.menus.AddMenuCommand (items, L"Add a &CassoLink machine...", [this]() { m_context.cassoLinkManager.EditConnection (std::string()); });
    }

    DxuiContextMenu::Show (*m_context.window.GetPopupHost(), x, y, std::move (items));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::AddNavPaneToggle
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::AddNavPaneToggle (std::vector<DxuiPopupMenuItem> & items, const wchar_t * label, CassoExplorerPrefs::NavOption option)
{
    //  The first change parts this option from File Explorer's for good.
    m_context.menus.AddMenuCommand (items, label, [this, option]()
    {
        m_context.prefs.*option = !IsNavOptionOn (option);
        ApplyNavPaneOptions();
        RefreshTree();

        if (IsNavOptionOn (&CassoExplorerPrefs::navExpandToCurrent))
        {
            RevealLocationInTree();
        }
    });
    m_context.menus.GetMenuCommands().back()->isChecked = [this, option]() { return IsNavOptionOn (option); };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::IsNavOptionOn
//
//  Casso Explorer's own value where the user set one; otherwise File
//  Explorer's, read from the shell for the roots and from its settings for
//  the other two.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerTreePane::IsNavOptionOn (CassoExplorerPrefs::NavOption option) const
{
    const TreeModel &  tree = m_context.browser.GetTreeModel();



    if (option == &CassoExplorerPrefs::navShowThisPc)
    {
        return tree.IsNavRootShown (TreeModel::NavRoot::ThisPc);
    }

    if (option == &CassoExplorerPrefs::navShowNetwork)
    {
        return tree.IsNavRootShown (TreeModel::NavRoot::Network);
    }

    if (option == &CassoExplorerPrefs::navShowLibraries)
    {
        return tree.IsNavRootShown (TreeModel::NavRoot::Libraries);
    }

    if (option == &CassoExplorerPrefs::navShowAllFolders)
    {
        return m_context.prefs.navShowAllFolders.value_or (m_context.explorerOptions.paneShowsAllFolders);
    }

    return m_context.prefs.navExpandToCurrent.value_or (m_context.explorerOptions.paneExpandsToCurrent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::ApplyNavPaneOptions
//
//  The pane options, from the preferences.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::ApplyNavPaneOptions()
{
    TreeModel::NavPaneOptions  options;



    options.showThisPc     = m_context.prefs.navShowThisPc;
    options.showNetwork    = m_context.prefs.navShowNetwork;
    options.showLibraries  = m_context.prefs.navShowLibraries;
    options.showAllFolders = IsNavOptionOn (&CassoExplorerPrefs::navShowAllFolders);

    m_context.browser.GetTreeModel().SetNavPaneOptions (options);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::ShowLabelTipAt
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::ShowLabelTipAt (POINT point)
{
    int   row = -1;
    RECT  box = {};



    if (m_tree->IsVisible() && ExplorerLayout::Contains (m_tree->GetBounds(), point))
    {
        row = m_tree->HitTestRow (point.x, point.y);
    }

    if (row < 0 || m_context.theme == nullptr || !m_tree->GetClippedLabelRect (row, box))
    {
        m_labelTip.Hide();
        return;
    }

    m_labelTip.Show (box, m_tree->GetLabelFill (row, *m_context.theme), [this, row] (IDxuiPainter & painter, IDxuiTextRenderer & text)
    {
        m_tree->PaintLabel (row, painter, text, *m_context.theme);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::UpdateTip
//
//  The Casso node's tip lists what the folders under it are, since nothing
//  else on screen does. A known folder that is not there gets a tip on why,
//  and so does an image that is not a disk, with the same reason as in the list.
//  That reason is read from the file once per node the pointer enters.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTreePane::UpdateTip (const DxuiMouseEvent & ev, POINT point)
{
    int                   row  = -1;
    const DxuiTreeNode *  node = nullptr;
    RECT                  tree = m_tree->GetBounds();
    RECT                  anchor;
    Location              location;



    if (ev.kind == DxuiMouseEventKind::Move && ExplorerLayout::Contains (tree, point))
    {
        row  = m_tree->HitTestRow (point.x, point.y);
        node = m_tree->GetNodeAt (row);
    }

    bool  adtPro  = node != nullptr && TreeModel::StripLinkCopy (node->id).starts_with (TreeModel::kAdtProId);
    bool  broken  = node != nullptr && node->iconBroken;
    bool  warning = node != nullptr && node->iconWarning;



    if (broken && node->id != m_treeTipId)
    {
        m_treeTipId   = node->id;
        m_treeTipText = m_context.browser.TryGetNodeLocation (node->id, location) ? m_context.browser.GetLoader().GetImageProblem (location.path) : std::wstring();
    }

    //  A connection the firewall blocks has the cause as its tip.
    if (warning)
    {
        std::wstring   link;
        int            slot  = 0;
        int            drive = 0;
        LinkTreeEntry  entry;

        m_treeTipId   = node->id;
        m_treeTipText = TreeModel::TryParseLinkId (TreeModel::StripLinkCopy (node->id), link, slot, drive) && m_context.cassoLinkManager.TryGetConnectionEntry (link, entry)
                      ? entry.firewall : std::wstring();
    }

    bool                  problem  = (broken || warning) && !m_treeTipText.empty();
    std::wstring          fullPath = (node != nullptr && !problem) ? GetFullPathTip (*node) : std::wstring();
    LinkTreeEntry::Drive  linkDrive;



    //  A linked Apple's drive has where it is on the Apple as its tip.
    if (fullPath.empty() && node != nullptr && !problem && m_context.browser.GetTreeModel().TryGetLinkDrive (TreeModel::StripLinkCopy (node->id), linkDrive))
    {
        fullPath = TreeModel::GetLinkDriveTip (linkDrive);
    }

    if (node == nullptr || (node->id != TreeModel::kCassoRootId && !node->dimmed && !adtPro && !problem && fullPath.empty()))
    {
        m_context.tips.HideHoverTip (ExplorerTips::TipOwner::Tree);
        return;
    }

    anchor.left   = tree.left;
    anchor.right  = tree.right;
    anchor.top    = tree.top + (row - m_tree->GetTopRow()) * m_tree->GetRowHeight();
    anchor.bottom = anchor.top + m_tree->GetRowHeight();

    m_context.tips.ShowHoverTip (ExplorerTips::TipOwner::Tree, anchor, adtPro       ? TreeModel::StripLinkCopy (node->id).substr (wcslen (TreeModel::kAdtProId)).c_str()
                                        : problem      ? m_treeTipText.c_str()
                                        : node->dimmed ? kMissingNodeTip
                                        : !fullPath.empty() ? fullPath.c_str() : GetCassoNodeTip (m_context.app.picker));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::GetCassoNodeTip
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * ExplorerTreePane::GetCassoNodeTip (const PickerRequest * picker)
{
    if (picker == nullptr || !picker->IsForDrive())
    {
        return kCassoNodeTip;
    }

    return (picker->receivingDrive->kind == ReceivingDriveKind::Recorder) ? kCassoNodeTapeTip : kCassoNodeDiskTip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTreePane::GetFullPathTip
//
//  A folder directly under Casso whose label is its name gets its full path
//  as its tip. A folder labeled with its path doesn't get one, and neither
//  does anything below one, which sits under it in the tree.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ExplorerTreePane::GetFullPathTip (const DxuiTreeNode & node) const
{
    HRESULT       hr         = S_OK;
    std::wstring  result;
    Location      location;
    bool          underCasso = TreeModel::IsUnderCasso (node.id);



    BAIL_OUT_IF (!underCasso || !m_context.browser.TryGetNodeLocation (node.id, location), S_OK);
    BAIL_OUT_IF (location.kind != Location::Kind::HostFolder || !m_context.browser.GetTreeModel().IsKnownFolder (location.path), S_OK);
    BAIL_OUT_IF (_wcsicmp (location.path.c_str(), node.label.c_str()) == 0, S_OK);

    result = location.path;

Error:
    return result;
}
