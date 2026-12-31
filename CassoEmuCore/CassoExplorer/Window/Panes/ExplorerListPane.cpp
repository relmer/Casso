#include "Pch.h"
#include "Core/AppTimerIds.h"
#include "CassoExplorer/Window/Managers/ExplorerMenus.h"
#include "CassoExplorer/Window/Managers/ExplorerPickerMode.h"
#include "CassoExplorer/Window/Panes/ExplorerPickerBar.h"
#include "CassoExplorer/Window/Panes/ExplorerPickerSearch.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"

#include "CassoExplorer/Picker/StartupDiskPicker.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Window/Managers/ExplorerWalkthroughs.h"
#include "CassoExplorer/CassoExplorerNamedControl.h"
#include "CassoExplorer/CassoExplorerWindow.h"
#include "CassoExplorer/CassoExplorerShell.h"
#include "CassoExplorer/Model/SearchExpression.h"
#include "CassoExplorer/Model/SearchQuery.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "CassoExplorer/Window/ExplorerMetrics.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "CassoExplorer/Window/Managers/ExplorerLayout.h"
#include "CassoExplorer/Window/Managers/CassoLinkManager.h"
#include "CassoExplorer/Window/Managers/CassoLinkListActions.h"
#include "CassoExplorer/Window/Managers/ExplorerDragDrop.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Window/Managers/ExplorerScreenPopup.h"
#include "CassoExplorer/Window/Panes/ExplorerStatusBar.h"
#include "CassoExplorer/Window/Panes/ExplorerToolbars.h"
#include "CassoExplorer/Window/Panes/ExplorerTreePane.h"
#include "CassoExplorer/Window/Managers/ExplorerCommandManager.h"
#include "CassoExplorer/Window/Managers/ExplorerVerbs.h"
#include "CassoExplorer/Window/Managers/ExplorerClipboard.h"
#include "CassoExplorer/Window/Managers/ExplorerDeletion.h"
#include "CassoExplorer/Window/Managers/ExplorerRename.h"
#include "CassoExplorer/Window/Managers/ExplorerOpen.h"
#include "CassoExplorer/Window/Managers/ExplorerProperties.h"
#include "Seams/Win32ShellItemVerbs.h"
#include "Seams/IDiskPictures.h"
#include "CassoExplorer/Window/Managers/ExplorerInput.h"
#include "CassoExplorer/Window/Managers/ExplorerTips.h"
#include "Seams/Win32InfoTips.h"
#include "CassoExplorer/Window/Panes/ExplorerAddressBar.h"
#include "CassoExplorer/Window/Managers/ExplorerFolderSync.h"
#include "CassoExplorer/Window/Managers/ExplorerTabManager.h"
#include "Core/AppMessages.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::ExplorerListPane
//
////////////////////////////////////////////////////////////////////////////////

ExplorerListPane::ExplorerListPane (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::~ExplorerListPane
//
////////////////////////////////////////////////////////////////////////////////

ExplorerListPane::~ExplorerListPane()
{
    m_context.browser.GetBrowserModel().SetTopRowSource (nullptr);

    if (m_context.app.pictures != nullptr && m_picturesHwnd != nullptr)
    {
        m_context.app.pictures->RemoveTarget (m_picturesHwnd);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::Create
//
//  The list, and the message an empty folder or image has in its place.
//
//  The list and its message, as children of the window, and their
//  settings and handlers once the window has its HWND.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::Create()
{
    CassoExplorerNamedControl<DxuiListView>  * list = m_context.window.CreateChild<CassoExplorerNamedControl<DxuiListView>>();



    list->SetAccessibleName (L"Files");

    m_list        = list;
    m_listMessage = m_context.window.CreateChild<DxuiLabel> (L"", DxuiTextRole::Muted, DxuiTextHAlign::Center, DxuiTextVAlign::Center);

    m_context.window.SetMouseHandler (m_list, [this] (const DxuiMouseEvent & ev) { return HandleListMouse (ev); });

    m_linkEmpty.Create();
    m_driveTest.Create();

    //  The row the list is scrolled to is saved with a location left, for Back.
    m_context.browser.GetBrowserModel().SetTopRowSource ([this]() { return m_list->GetTopRow(); });

    m_bars.Create ([this]()
    {
        Layout (m_paneRect);
        m_context.window.Invalidate();
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::Configure()
{
    m_list->SetShowHeader (true);
    m_list->SetIconColumn (0);
    m_list->SetExplorerDetails (true);
    m_list->SetGdiTextMetrics  (true);
    m_list->SetExplorerCheckBoxes (true);
    ExplorerTextStyles::Apply (*m_list, ExplorerTextStyles::kProse);
    m_list->SetRowHeightPxFn (m_context.explorerOptions.compactView ? &ExplorerLayout::GetCompactRowPx : &ExplorerLayout::GetListRowHeightPx);
    m_columns.LoadPropertyColumns();
    m_columns.ChooseAll (m_columns.GetListColumns().size());

    //  A header dragged into a new place stays there for the next run.
    m_columns.ApplyColumnOrder();

    m_list->SetOnColumnsReordered ([this] (const std::vector<size_t> & order)
    {
        //  The Recycle Bin's order is its own, as Explorer's is.
        if (m_context.browser.GetLocation().kind == Location::Kind::RecycleBin)
        {
            m_context.window.Invalidate();
            return;
        }

        m_context.prefs.columnOrder = ExplorerListColumns::ToColumnIds (order);

        //  The folder keeps its own, and the latest is what others follow.
        m_columns.SetFolderOrder (m_context.prefs.columnOrder);
        m_columns.RememberFolderColumns();
        m_context.window.Invalidate();
    });
    m_list->SetPreciseAutoFit (true);

    //  Columns keep the widths they are given, and a pane too narrow for them
    //  scrolls, the way Explorer's details view does, rather than squeezing
    //  every column to fit.
    m_list->SetHorizontalScrollEnabled (true);
    m_list->SetMultiSelect (true);
    m_list->SetKeyboardColumnNav (true);
    m_list->SetActivateOnDoubleClick (true);
    m_list->SetAlwaysShowSelection (true);

    //  A page slides into view, as Explorer's does. The system tick count moves
    //  in 15.6 ms steps, which left the slide standing still on some frames,
    //  so the list reads the steady clock the window's own ticks read.
    m_list->SetPageSlideEnabled (true);
    m_list->SetClock (&CassoExplorerWindow::GetNowMs);

    m_list->SetOnSelectionChanged ([this] (int) { OnSelectionChanged(); });

    //  An item's check box adds it to the selection or takes it out.
    m_list->SetOnCheckToggled ([this] (int row, size_t, bool)
    {
        std::vector<int>  rows    = m_list->GetSelectedRows();
        auto              checked = std::find (rows.begin(), rows.end(), row);

        if (checked != rows.end())
        {
            rows.erase (checked);
        }
        else
        {
            rows.push_back (row);
        }

        SetListSelection (std::move (rows));
    });

    m_list->SetView (m_columns.GetView());
    m_context.toolbars.ShowViewOnButton();

    m_list->SetOnSortColumn ([this] (int column)
    {
        m_context.browser.GetRowOrder().SortByColumn (column);
        m_columns.RememberFolderSort();
        FillList();
    });

    //  A header's chevron opens its column's filter, under the chevron. The
    //  chevron stays drawn while the menu is open.
    m_list->SetOnHeaderFilter ([this] (int column, RECT chevron)
    {
        RECT  bounds = m_list->GetBounds();

        m_list->SetOpenFilterColumn (column);
        m_menus.ShowFilterMenu ((size_t) column, RECT { bounds.left + chevron.left, bounds.top + chevron.top, bounds.left + chevron.right, bounds.top + chevron.bottom },
                                [this] (bool) { m_list->SetOpenFilterColumn (-1); m_context.window.Invalidate(); });
    });

    //  A width the user set, by dragging a divider or by double-clicking one
    //  to fit it, is kept for the next run.
    m_list->SetOnColumnResized ([this] (int column, int widthPx)
    {
        int  widthDip = 0;

        if (column < 0)
        {
            return;
        }

        //  Rounded up, so the width read back is never narrower than the one
        //  the text was fitted to. The latest is the default for folders with
        //  none of their own, and this folder keeps its own, as Explorer's do.
        widthDip = (widthPx * (int) DxuiDpiScaler::kBaseDpi + (int) m_list->GetDpi() - 1) / (int) m_list->GetDpi();

        ExplorerListColumns::SetColumnWidth (m_context.prefs.columnWidthsDip, m_context.prefs.addedColumnWidthsDip, (size_t) column, widthDip);
        m_columns.RememberFolderColumnWidths (column, widthDip);
    });

    m_list->SetOnActivateRow     ([this] (int row) { ActivateRow (row); });
    m_list->SetOnCtrlActivateRow ([this] (int row) { ActivateRowInNewTab (row); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::ActivateRow
//
//  A double-click or Enter on a row.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::ActivateRow (int row)
{
    //  A picker confirms a file rather than opening it.
    if (m_context.pickerMode.HandleActivateRow (row))
    {
        return;
    }

    //  The double-clicked row is selected, so a stock disk is downloaded first.
    if (!FetchSelectedStockDisks())
    {
        return;
    }

    //  Home's folders open here, and its files as Explorer opens them.
    if (m_context.browser.IsHomeLocation() && row >= 0 && (size_t) row < m_context.browser.GetRows().size())
    {
        const CatalogRow  item = m_context.browser.GetRows()[(size_t) row];

        if (item.isDirectory && !item.hostPath.empty())
        {
            m_context.browser.GetNavigator().NavigateToLocation (Location::MakeHostFolder (item.hostPath));
            FillList();
        }
        else if (item.isDiskImage && !item.hostPath.empty())
        {
            //  A disk image opens here, as it does in a folder, rather than
            //  in whatever program Windows has for its extension.
            m_context.browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (item.hostPath));
            FillList();
        }
        else
        {
            HRESULT  hr = item.hostPath.empty() ? m_context.shellVerbs.OpenShellItem (m_context.window.GetHwnd(), item.shellId)
                                                : m_context.shellVerbs.Open (m_context.window.GetHwnd(), item.hostPath);

            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        return;
    }

    //  A deleted item opens its properties, as Explorer's does.
    if (m_context.browser.GetLocation().kind == Location::Kind::RecycleBin)
    {
        m_context.verbs.RunRecycleBinVerb (CassoExplorerActions::Verb::Open);
    }
    else if (row >= 0 && (size_t) row < m_context.browser.GetRows().size() && m_context.browser.GetRows()[(size_t) row].cassoLinkItem == CatalogRow::CassoLinkItem::AddMachine)
    {
        m_context.cassoLinkManager.EditConnection (std::string());
    }
    else if (m_context.browser.GetSelectedRows().size() > 1)
    {
        //  Enter on several opens each, as Explorer's does.
        m_context.opener.OpenEachSelected();
    }
    else if (m_context.browser.OpenRow (row))
    {
        FillList();
    }
    else if (m_context.browser.IsImageLocation())
    {
        //  A file in an image opens in its own program, from a copy.
        m_context.opener.OpenSelectedEntries();
    }
    else if (m_context.browser.GetLocation().kind == Location::Kind::ShellFolder && row >= 0 && (size_t) row < m_context.browser.GetRows().size())
    {
        //  Anything else a shell folder holds does what Explorer's
        //  double-click does with it.
        const CatalogRow &  item = m_context.browser.GetRows()[(size_t) row];
        HRESULT             hr   = item.hostPath.empty() ? m_context.shellVerbs.OpenShellItem (m_context.window.GetHwnd(), item.shellId)
                                                         : m_context.shellVerbs.Open (m_context.window.GetHwnd(), item.hostPath);

        IGNORE_RETURN_VALUE (hr, S_OK);
    }
    else
    {
        //  Any other file on the disk opens as Explorer opens it.
        std::wstring  path;
        HRESULT       hr = S_OK;

        if (BrowserRowPaths::TryGetRowPath (m_context.browser.GetRowListing(), row, path))
        {
            hr = m_context.shellVerbs.Open (m_context.window.GetHwnd(), path);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::ActivateRowInNewTab
//
//  Ctrl+double-click opens a folder or an image in a new tab. Anything else,
//  and any row in a picker, opens as a double-click opens it.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::ActivateRowInNewTab (int row)
{
    Location  location;
    bool      hasLocation = false;



    if (m_context.IsPicker() || !FetchSelectedStockDisks())
    {
        ActivateRow (row);
        return;
    }

    if (m_context.browser.IsHomeLocation())
    {
        hasLocation = row >= 0 && (size_t) row < m_context.browser.GetRows().size() &&
                      m_context.browser.GetRows()[(size_t) row].isDirectory && !m_context.browser.GetRows()[(size_t) row].hostPath.empty();

        if (hasLocation)
        {
            location = Location::MakeHostFolder (m_context.browser.GetRows()[(size_t) row].hostPath);
        }
    }
    else if (m_context.browser.GetLocation().kind != Location::Kind::RecycleBin)
    {
        hasLocation = BrowserRowPaths::TryGetRowLocation (m_context.browser.GetRowListing(), row, location);
    }

    if (!hasLocation)
    {
        ActivateRow (row);
        return;
    }

    m_context.browser.GetNavigator().OpenInNewTab (location);
    FillList();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::Layout
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::Layout (const RECT & rect)
{
    RECT  listRect = rect;



    m_paneRect = rect;

    //  The infobars take the top of the pane, then a picker's search box,
    //  and the list the rest.
    listRect = m_bars.Layout (rect);
    listRect = m_context.pickerSearch.Layout (listRect);

    m_list->Layout        (listRect, m_context.scaler);
    m_listMessage->Layout (GetListMessageRect(), m_context.scaler);
    m_linkEmpty.Layout    (listRect);
    m_driveTest.Layout    (listRect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::AlignMessage
//
//  The message is at the list's top for a search's results and in its middle
//  otherwise; the firewall's message ends at the middle, with the actions
//  below it.
//
//  The message aligned for a link's buttons below it, or for none.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::AlignMessage (bool aboveActions)
{
    m_listMessage->SetTextAlign (DxuiTextHAlign::Center, aboveActions ? DxuiTextVAlign::Bottom : m_listMessageTop ? DxuiTextVAlign::Top : DxuiTextVAlign::Center);
    m_listMessage->Layout       (GetListMessageRect(), m_context.scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::HandleListMouse
//
//  The list's mouse handler. A right press opens the menu on its release,
//  or drags the selection when it moves far enough first; a left press on a
//  row drags the selection once it moves. The list has the rest.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::HandleListMouse (const DxuiMouseEvent & ev)
{
    POINT           point   = ev.positionDip;
    bool            press   = ev.kind == DxuiMouseEventKind::Down;
    DxuiMouseEvent  local   = ExplorerLayout::ToLocal (ev, m_list->GetBounds());
    bool            handled = false;



    if (HandleRightPress (ev))
    {
        return true;
    }

    //  A press on a list row that moves past the drag distance drags the
    //  selection out. This comes ahead of the list's own handling, which would
    //  otherwise take the move as extending the selection. The list never sees
    //  the release, which the drag loop takes, so its drag ends here.
    if (m_dragArmed)
    {
        if (ev.kind == DxuiMouseEventKind::Up || ev.kind == DxuiMouseEventKind::Leave)
        {
            m_dragArmed = false;
        }
        else if (ev.kind == DxuiMouseEventKind::Move
              && (abs (point.x - m_dragStart.x) > GetSystemMetrics (SM_CXDRAG)
               || abs (point.y - m_dragStart.y) > GetSystemMetrics (SM_CYDRAG)))
        {
            m_dragArmed = false;
            m_list->EndDragSelect();
            m_context.dragDrop.BeginDragOut();
            m_context.window.Invalidate();
            return true;
        }
    }

    //  A click moves focus to the list without the row a Tab in would pick:
    //  on empty space it selects nothing, and on a row the press picks.
    if (press)
    {
        m_list->SetSeedRowOnFocus (false);
        m_context.input.SetFocusPane (ExplorerPane::List);
        m_list->SetSeedRowOnFocus (true);
    }

    //  The header's menu is for its columns.
    if (press && ev.button == DxuiMouseButton::Right && local.positionDip.y < m_list->GetHeaderHeightPx())
    {
        m_headerMenu = m_list->HitTestHeaderColumn (local.positionDip.x, local.positionDip.y);
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Up && ev.button == DxuiMouseButton::Right && m_headerMenu.has_value())
    {
        int  column = *m_headerMenu;

        m_headerMenu.reset();

        if (ExplorerLayout::Contains (m_list->GetBounds(), point) && local.positionDip.y < m_list->GetHeaderHeightPx())
        {
            m_menus.ShowListHeaderMenu (point.x, point.y, column);
        }

        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Leave)
    {
        m_headerMenu.reset();
    }

    if (press && ev.button == DxuiMouseButton::Right)
    {
        PressRight (local.positionDip, point);
        return true;
    }

    //  A press on a row may start a drag of the selection; one on the
    //  space between rows starts a rubber band instead, as in Explorer.
    if (press && ev.button == DxuiMouseButton::Left)
    {
        m_dragArmed = m_list->HitTestRow (local.positionDip.x, local.positionDip.y) >= 0;
        m_dragStart = point;
    }

    handled = m_list->AsControl().OnMouse (ev);

    return handled || ev.kind != DxuiMouseEventKind::Move;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::PressRight
//
//  A right press on the list, at `local` in the list and `point` in the
//  window. The menu opens as the button comes up, as Explorer's does; a
//  press on a row that moves first drags the selection instead.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::PressRight (POINT local, POINT point)
{
    int  row   = m_list->HitTestRow         (local.x, local.y);
    int  group = m_list->HitTestGroupHeader (local.x, local.y);



    //  A group's header selects its rows and adds the group's commands to
    //  the menu for them, as Explorer's does.
    if (group >= 0 && m_context.browser.GetRowOrder().IsHomeSectioned())
    {
        return;
    }

    if (group >= 0)
    {
        m_list->SelectGroup (group);
    }
    else if (row >= 0 && !m_list->IsRowSelected (row))
    {
        m_list->ClickRow (row, false, false);
    }
    else if (row >= 0)
    {
        //  On a row already selected, the selection is left as it is and
        //  the row is focused, so Rename acts on it, as in Explorer.
        m_list->SetFocusedRow (row);
    }
    else
    {
        //  The empty space's menu is the folder's, so nothing stays
        //  selected for it to act on.
        m_list->ClearSelection();
    }

    m_rightPress = RightPress { true, group < 0 && row >= 0, group, point };
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::HandleRightPress
//
//  A right press waits for its release to open the menu, or drags the
//  selection when it moves far enough first.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::HandleRightPress (const DxuiMouseEvent & ev)
{
    POINT  point = ev.positionDip;



    if (!m_rightPress.active)
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Up && ev.button == DxuiMouseButton::Right)
    {
        m_rightPress.active = false;

        if (ExplorerLayout::Contains (m_list->GetBounds(), point))
        {
            m_menus.ShowListContextMenu (point.x, point.y, m_rightPress.group);
        }

        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move && m_rightPress.canDrag
        && (abs (point.x - m_rightPress.start.x) > GetSystemMetrics (SM_CXDRAG)
         || abs (point.y - m_rightPress.start.y) > GetSystemMetrics (SM_CYDRAG)))
    {
        m_rightPress.active = false;
        m_context.dragDrop.BeginDragOut();
        m_context.window.Invalidate();
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::HandleMessageMouse
//
//  For an empty image or folder, a message is in the list's place; a
//  right-click there opens the menu of the list's empty space, as the
//  button comes up.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::HandleMessageMouse (const DxuiMouseEvent & ev)
{
    POINT  point = ev.positionDip;



    if (HandleRightPress (ev))
    {
        return true;
    }

    if (m_list->IsVisible() || !m_listMessage->IsVisible() || ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Right
        || !ExplorerLayout::Contains (m_list->GetBounds(), point))
    {
        return false;
    }

    m_context.input.SetFocusPane (ExplorerPane::List);
    m_list->ClearSelection();

    m_rightPress = RightPress { true, false, -1, point };
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::HandleCharKey
//
//  A character typed at the list jumps to a row.
//
//  Keys while the list has focus.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::HandleCharKey (const DxuiKeyEvent & ev)
{
    bool  handled = m_list->OnKey (ev);



    if (handled)
    {
        m_context.window.Invalidate();
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::HandleShortcutKey
//
//  The list's keys while it has focus: its menu, Explorer's keys for Copy as
//  path and Properties, the clipboard's, Rename and Delete.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::HandleShortcutKey (const DxuiKeyEvent & ev)
{
    if ((ev.vk == VK_APPS || (ev.vk == VK_F10 && ev.shift)) && m_context.input.GetFocusPane() == ExplorerPane::List)
    {
        POINT  at = m_list->GetKeyboardMenuPoint();

        m_context.window.Invalidate();
        m_menus.ShowListContextMenu (at.x, at.y);
        return true;
    }

    //  File Explorer's keys for Copy as path and Properties.
    if (m_context.input.GetFocusPane() == ExplorerPane::List && ev.kind == DxuiKeyEventKind::Down && !m_context.browser.GetSelectedRows().empty()
        && ((ev.ctrl && ev.shift && !ev.alt && ev.vk == 'C') || (ev.alt && !ev.ctrl && ev.vk == VK_RETURN)))
    {
        if (ev.vk == 'C')
        {
            m_context.clipboard.CopySelectedPaths();
        }
        else
        {
            m_context.properties.ShowRowProperties (m_context.browser.GetSelectedRows()[0]);
        }

        return true;
    }

    //  With nothing selected, Alt+Enter opens the current folder's Properties,
    //  as the background menu's Properties row does.
    if (m_context.input.GetFocusPane() == ExplorerPane::List && ev.kind == DxuiKeyEventKind::Down && ev.alt && !ev.ctrl && ev.vk == VK_RETURN
        && m_context.browser.GetSelectedRows().empty()
        && (m_context.browser.GetLocation().kind == Location::Kind::HostFolder || m_context.browser.IsImageLocation())
        && !SearchQuery::IsId (m_context.browser.GetLocation().path))
    {
        m_context.properties.ShowLocationProperties (m_context.browser.GetLocation());
        return true;
    }

    //  Copy in an image writes the files a paste would, as the context menu's
    //  Copy row does; cut is the host's alone.
    if (m_context.input.GetFocusPane() == ExplorerPane::List && ev.ctrl && !ev.alt && ev.vk == 'C'
        && m_context.browser.IsVolumeLocation() && !m_context.browser.GetSelectedRows().empty())
    {
        m_context.clipboard.CopyEntriesToClipboard (m_context.verbs.GetNamingStyle());
        return true;
    }

    //  Paste in an image or a linked Apple's drive puts the clipboard's files
    //  there, as the command bar's Paste does.
    if (m_context.input.GetFocusPane() == ExplorerPane::List && ev.ctrl && !ev.alt && ev.vk == 'V'
        && m_context.browser.IsVolumeLocation())
    {
        if (m_context.commandManager.IsEnabled (CassoExplorerCommands::kPasteItems))
        {
            m_context.commandManager.Dispatch (CassoExplorerCommands::kPasteItems);
        }

        return true;
    }

    if (m_context.input.GetFocusPane() == ExplorerPane::List && ev.ctrl && !ev.alt && !m_context.browser.IsImageLocation()
        && m_context.browser.GetLocation().kind == Location::Kind::HostFolder
        && (ev.vk == 'X' || ev.vk == 'C' || ev.vk == 'V'))
    {
        if (ev.vk == 'V')
        {
            m_context.verbs.RunVerb (CassoExplorerActions::Verb::Paste);
        }
        else if (!m_context.browser.GetSelectedRows().empty())
        {
            m_context.verbs.RunVerb (ev.vk == 'X' ? CassoExplorerActions::Verb::Cut : CassoExplorerActions::Verb::Copy);
        }

        return true;
    }

    if (ev.vk == VK_F2 && m_context.input.GetFocusPane() == ExplorerPane::List && m_menus.IsListVerbOffered (CassoExplorerActions::Verb::Rename))
    {
        m_context.verbs.RunVerb (CassoExplorerActions::Verb::Rename);
        return true;
    }

    if (ev.vk == VK_DELETE && m_context.input.GetFocusPane() == ExplorerPane::List && !m_context.browser.GetSelectedRows().empty())
    {
        //  Shift+Delete deletes host files for good, as in File Explorer;
        //  inside a disk image or an Apple's drive every deletion is for good
        //  and confirmed first.
        if (ev.shift && (m_context.browser.GetLocation().kind == Location::Kind::HostFolder || m_context.browser.GetLocation().kind == Location::Kind::ShellFolder))
        {
            m_context.deletion.DeleteSelectionPermanently();
        }
        else
        {
            m_context.verbs.RunVerb (CassoExplorerActions::Verb::Delete);
        }

        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::GetScrollbarMenu
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> ExplorerListPane::GetScrollbarMenu (const DxuiMouseEvent & ev) const
{
    if (!m_list->IsVisible() || !ExplorerLayout::Contains (m_list->GetBounds(), ev.positionDip))
    {
        return {};
    }

    return m_list->GetScrollbarMenu (ExplorerLayout::ToLocal (ev, m_list->GetBounds()).positionDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::UpdateTip
//
//  An item view's name cut short with an ellipsis shows whole in a tip, as
//  Explorer's do.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::UpdateTip (const DxuiMouseEvent & ev, POINT point)
{
    m_listTipPoint  = point;
    m_listTipActive = ev.kind == DxuiMouseEventKind::Move;

    RefreshTip();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::IsStockDiskToFetchSelected
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::IsStockDiskToFetchSelected() const
{
    const std::vector<CatalogRow> &  rows = m_context.browser.GetRows();



    for (int row : m_context.browser.GetSelectedRows())
    {
        if (row >= 0 && (size_t) row < rows.size() && rows[(size_t) row].isStockDisk && !rows[(size_t) row].stockDownloaded)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::FetchSelectedStockDisks
//
//  Each selected stock disk not yet on the PC is downloaded before it is
//  copied or dragged, under the wait cursor. False when one fails, which is
//  reported. The list is then read again, and the same rows are selected.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::FetchSelectedStockDisks()
{
    HRESULT                    hr       = S_OK;
    std::vector<std::wstring>  paths;
    std::wstring               error;
    bool                       fetched  = true;
    HCURSOR                    previous = nullptr;



    if (m_context.IsPicker() || !IsStockDiskToFetchSelected())
    {
        return true;
    }

    for (int row : m_context.browser.GetSelectedRows())
    {
        const CatalogRow &  item = m_context.browser.GetRows()[(size_t) row];

        if (item.isStockDisk && !item.stockDownloaded)
        {
            paths.push_back (item.hostPath);
        }
    }

    previous = SetCursor (LoadCursorW (nullptr, IDC_WAIT));

    for (size_t each = 0; fetched && each < paths.size(); each++)
    {
        fetched = StartupDiskPicker::FetchStockDisk (paths[each], error);
    }

    SetCursor (previous);

    m_context.browser.SetStockDisks (StartupDiskPicker::GetEveryStockDisk());
    hr = m_context.browser.Refresh();
    IGNORE_RETURN_VALUE (hr, S_OK);
    FillList();

    if (!fetched)
    {
        m_context.window.ShowMessage (error.empty() ? std::wstring (L"The stock disk could not be downloaded.") : error, MB_ICONWARNING);
    }

    return fetched;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::IsHostFileRow
//
//  A row for a file on this computer, wherever it is listed: the Casso
//  node's images and the stock and demo disks on the disk have the same tip
//  as the file in its folder.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::IsHostFileRow (const CatalogRow & row, std::wstring & outPath)
{
    if (row.hostPath.empty() || row.isDirectory || (row.isStockDisk && !row.stockDownloaded))
    {
        return false;
    }

    outPath = row.hostPath;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::RefreshTip
//
//  Explorer's tip for the item under the pointer: what the shell says of a
//  real file or folder, read in the background, or the type, size and date of
//  an entry inside an image; with the whole name first when the view cut it
//  short. Over the whole row in Details, the icon alone in Content, and the
//  icon and its name in the other views.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::RefreshTip()
{
    RECT          list     = m_list->GetBounds();
    POINT         point    = m_listTipPoint;
    RECT          anchor   = {};
    RECT          text     = {};
    int           row      = -1;
    std::wstring  path;
    std::wstring  details;
    std::wstring  tip;
    bool          overItem = false;



    //  None while a menu is open over the list: the pointer is on the menu.
    if (m_listTipActive && m_list->IsVisible() && ExplorerLayout::Contains (list, point) && !m_context.window.GetPopupHost()->GetContextMenu().IsVisible())
    {
        row = m_list->HitTestRow (point.x - list.left, point.y - list.top);
    }

    //  Home's buttons have their names below them; a cut line has its whole
    //  text, and a row's location is otherwise its tip, as in File Explorer.
    if (row >= 0 && m_context.browser.IsHomeLocation() && row < (int) m_context.browser.GetRows().size())
    {
        static constexpr const wchar_t *  s_kActionTips[] = { L"Open file location", L"Ask Copilot", L"See more actions" };

        const CatalogRow &  home   = m_context.browser.GetRows()[(size_t) row];
        int                 action = m_list->HitTestHomeAction (row, point.x - list.left, point.y - list.top);
        int                 line   = m_list->HitTestHomeLine (row, point.y - list.top);

        if (action >= 0 && m_list->GetHomeActionRect (row, action, anchor))
        {
            OffsetRect (&anchor, list.left, list.top);
            m_context.tips.ShowHoverTipBelow (ExplorerTips::TipOwner::List, anchor, s_kActionTips[action]);
            return;
        }

        tip = (line == 0 && m_list->IsHomeLineCut (row, 0)) ? home.name
            : (line == 1 && m_list->IsHomeLineCut (row, 1)) ? home.folderDisplay
            : home.isDirectory                              ? std::wstring()
                                                            : L"Path: " + home.folderDisplay;

        if (tip.empty())
        {
            m_context.tips.HideHoverTip (ExplorerTips::TipOwner::List);
            return;
        }

        anchor = RECT { point.x, point.y, point.x + 1, point.y + 1 };
        m_context.tips.ShowHoverTip (ExplorerTips::TipOwner::List, anchor, tip);
        return;
    }

    if (row >= 0 && row < (int) m_context.browser.GetRows().size() && m_list->GetCellTextRectPx (row, 0, text))
    {
        OffsetRect (&text, list.left, list.top);

        //  Content shows its tip over the icon only, left of the text.
        overItem = m_columns.GetView() != DxuiListView::View::Content || point.x < text.left;
    }

    //  The Folder column's cell shows its whole path in a tip.
    if (overItem && m_columns.GetView() == DxuiListView::View::Details && !m_context.browser.GetRows()[(size_t) row].folderPath.empty()
        && m_list->GetCellRectPx (row, (size_t) CatalogModel::Column::Folder, anchor))
    {
        OffsetRect (&anchor, list.left, list.top);

        if (ExplorerLayout::Contains (anchor, point))
        {
            m_context.tips.ShowHoverTip (ExplorerTips::TipOwner::List, anchor, m_context.browser.GetRows()[(size_t) row].folderPath);
            return;
        }
    }

    if (!overItem)
    {
        m_context.tips.HideHoverTip (ExplorerTips::TipOwner::List);
        return;
    }


    {
        const CatalogRow &  row0 = m_context.browser.GetRows()[(size_t) row];

        if (m_context.browser.GetLocation().kind == Location::Kind::HostFolder && (size_t) row < m_rowProblems.size() && !m_rowProblems[(size_t) row].empty())
        {
            //  A broken image's tip says why it is broken.
            details = m_rowProblems[(size_t) row];
        }
        else if ((m_context.browser.GetLocation().kind == Location::Kind::HostFolder && BrowserRowPaths::TryGetRowPath (m_context.browser.GetRowListing(), row, path))
                 || IsHostFileRow (row0, path))
        {
            //  Not yet read: the tip comes when it is, by a posted message.
            if (!m_context.infoTips.TryGet (path, details) && !m_list->IsItemNameCut (row))
            {
                m_context.tips.HideHoverTip (ExplorerTips::TipOwner::List);
                return;
            }
        }
        else if (row0.isStockDisk && !row0.stockNote.empty())
        {
            //  A stock disk's tip has the models it boots on.
            details = row0.stockNote;
        }
        else if (!row0.isDirectory || m_context.browser.GetLocation().kind == Location::Kind::RecycleBin)
        {
            details = L"Type: " + row0.typeText;

            if (!row0.isDirectory)
            {
                details += L"\nSize: " + BrowserCells::FormatSize (row0.sizeBytes);
            }

            if (row0.hasModified)
            {
                details += L"\nDate modified: " + BrowserCells::FormatModified (row0.modifiedUnix, row0.modifiedIsWallClock);
            }
        }

        tip = m_list->IsItemNameCut (row) ? row0.name : std::wstring();
        tip += (!tip.empty() && !details.empty()) ? L"\n" + details : details;
    }

    if (tip.empty())
    {
        m_context.tips.HideHoverTip (ExplorerTips::TipOwner::List);
        return;
    }

    //  Details: the whole row; other views: the item's cell.
    anchor = text;

    if (m_columns.GetView() == DxuiListView::View::Details)
    {
        anchor.left  = list.left;
        anchor.right = list.right;
    }

    m_context.tips.ShowHoverTip (ExplorerTips::TipOwner::List, anchor, tip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::OnSelectionChanged
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::OnSelectionChanged()
{
    m_context.preview.HandleSelectionChanged();
    m_context.browser.GetSelection().SetSelectedRows (m_list->GetSelectedRows());

    //  A double-click that opens a folder, disk image or archive leaves
    //  nothing selected, which hides the pane again.
    m_context.preview.FillPreview();
    m_context.screenPopup.Refresh();

    //  An image selected on an A2Pico card may be offered as a drive.
    if (m_bars.Fill())
    {
        Layout (m_paneRect);
    }

    m_context.statusBar.Fill();
    m_context.toolbars.UpdateCommandBar();
    m_context.folderSync.UpdateThumbnailFolders (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::SetListSelection
//
//  The rows selected from a menu, as a click in the list selects them.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::SetListSelection (std::vector<int> rows)
{
    int  anchor = rows.empty() ? -1 : rows.front();



    m_list->SetSelectedRows (std::move (rows), anchor);
    OnSelectionChanged();
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::SetDarkSurface
//
//  The rows' icons are fetched for the surface as each row's cells are
//  built, so a change of surface builds them again.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::SetDarkSurface (bool isDark)
{
    m_listIcons.SetDarkSurface (isDark);
    std::fill (m_rowBuilt.begin(), m_rowBuilt.end(), false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::FillList
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::FillList()
{
    const BrowserModel  & model       = m_context.browser.GetBrowserModel();
    std::wstring          message     = m_context.browser.GetListError();
    size_t                count       = m_context.browser.GetRows().size();
    bool                  changed     = false;
    bool                  linkEmpty   = false;
    bool                  isDriveTest = false;



    m_menus.InvalidateOfferedVerbs();

    //  A picker's search applies to the folder it was typed in. Going
    //  anywhere else, from the tree, a row or Back, empties it.
    if (m_listLocation.kind != Location::Kind::None && m_context.browser.GetLocation() != m_listLocation)
    {
        m_context.pickerSearch.Clear();
        count = m_context.browser.GetRows().size();
    }

    m_context.cassoLinkManager.ReleaseIdleConnections();
    m_context.cassoLinkManager.NoteListFilled();

    //  The rows are about to change under it.
    if (m_context.rename.GetRenameRow() >= 0)
    {
        m_context.rename.EndRename (false);
    }

    //  Before the cells are built, since their icons are fetched at the
    //  view's size.
    m_columns.ApplyFolderView();
    SizeListIcons();
    m_list->SetItemCheckBoxes (m_context.browser.GetFolderOptions().checkBoxes);

    //  The shell's properties are read only when a property column is visible.
    m_propertiesShown = false;

    for (size_t column = CatalogModel::kColumnCount; column < m_columns.GetChosen().size(); column++)
    {
        m_propertiesShown |= ExplorerListColumns::IsListColumnShown (column, m_columns.GetChosen()[column], m_context.browser.GetLocation().kind);
    }

    m_context.toolbars.UpdateCommandBar();

    //  A file's size or date may have changed with the listing.
    m_context.infoTips.Clear();
    m_contentDetails.Clear();

    //  The rows' cells are built as the list first asks for each, so a folder
    //  of thousands shows as fast as one of ten.
    m_rowCells.assign    (count, {});
    m_rowBuilt.assign    (count, false);
    m_rowProblems.assign (count, std::wstring());
    m_rowLocation = m_context.browser.GetLocation();
    m_rowDark     = DxuiColor::ComputeRelativeLuminance (m_context.theme->Background()) < 0.5f;

    m_list->SetRowSource ((int) count, [this] (int row) -> const std::vector<DxuiListView::Cell> & { return GetListRowCells (row); });

    //  Small icons and List measure every name; this reads them without
    //  building the rows' cells.
    m_list->SetRowNameSource ([this] (int row)
    {
        return (row >= 0 && (size_t) row < m_context.browser.GetRows().size()) ? m_context.browser.GetRows()[(size_t) row].name : std::wstring();
    });
    m_list->SetGroups    (m_context.browser.GetRowOrder().GetListGroups());

    //  A new tab's location is the list's first, so nothing below names Home
    //  in the search box.
    if (m_context.browser.IsHomeLocation() && !m_homeShown)
    {
        m_context.addressBar.HandleLocationChanged (m_context.browser.GetLocation());
    }

    m_homeShown = m_context.browser.IsHomeLocation();

    m_context.folderSync.CheckOpenedCard();
    m_context.folderSync.UpdateThumbnailFolders (true);

    if (m_context.browser.GetRowOrder().IsHomeSectioned())
    {
        static constexpr int  s_kSharedTab = 2;

        DxuiListViewTypes::HomeHeader  header;
        bool                           shared = m_context.browser.GetRowOrder().GetHomeTab() == s_kSharedTab;

        header.tabs     = { L"Recent", L"Favorites", L"Shared" };
        header.glyphs   = { L"\xE823", L"\xE734", L"\xE716" };
        header.active   = m_context.browser.GetRowOrder().GetHomeTab();
        header.columns  = shared ? std::vector<std::wstring> { L"Date shared", L"Shared by", L"Activity" } : std::vector<std::wstring> { L"Date accessed", L"Activity" };
        header.columnAt = shared ? std::vector<float> { 0.41f, 0.60f, 0.80f } : std::vector<float> { 0.495f, 0.755f };
        header.onTab    = [this] (int tab)
        {
            m_context.browser.SetHomeTab (tab);
            FillList();
            m_context.window.Invalidate();
        };

        header.actionSvgs[0] = m_context.menus.GetMenuSvg (L"windows.shortcut.opencontaining");
        header.actionSvgs[1] = m_context.menus.GetMenuSvg (L"windows.askchat");
        header.actionHotSvgs[1] = m_context.menus.GetMenuSvg (L"windows.askchat.colored");

        header.onRowAction = [this] (int row, int action, POINT)
        {
            HandleHomeRowAction (row, action);
        };

        m_list->SetHomeHeader (std::move (header));
    }

    //  A new location opens at its top-left corner, as Explorer's does, rather
    //  than wherever the list was scrolled for the last one; Back or Forward
    //  opens at the row the list was scrolled to when it was left. THE
    //  COLUMNS STAY AS THEY ARE: their widths are the view's rather than the
    //  folder's, so they neither twitch from one folder to the next nor cost
    //  a re-measure of every cell of every row on each navigation.
    if (m_context.browser.GetLocation() != m_listLocation)
    {
        m_listLocation = m_context.browser.GetLocation();
        m_context.addressBar.HandleLocationChanged (m_listLocation);
        m_context.walkthroughs.HandleLocationChanged();
        m_context.toolbars.SetCommandBarDropDowns();

        m_list->SetTopRow (m_context.browser.GetTabTopRow());
        m_list->SetLeftPx (0);

        if (m_context.treePane.IsNavOptionOn (&CassoExplorerPrefs::navExpandToCurrent))
        {
            m_context.treePane.RevealLocationInTree();
        }

        m_context.folderSync.UpdateWatchedFolders();
        m_propertyValues.Clear();
        m_columnsToFit.clear();
        changed = true;
    }

    //  A new location or a new tab is saved as the list is filled for it, so a
    //  process that ends without closing reopens on it.
    if (changed || model.GetTabCount() != m_listTabCount)
    {
        m_listTabCount = model.GetTabCount();
        m_context.window.SaveSession();
    }

    //  Address and Locked are a disk catalog's; a host folder has neither, so
    //  its list shows only Explorer's four columns. The Recycle Bin adds its
    //  own two.
    m_columns.ApplyColumnOrder();

    //  Explorer's Recycle Bin titles the type column Item type.
    m_list->SetColumnTitle ((size_t) CatalogModel::Column::Type, (m_context.browser.GetLocation().kind == Location::Kind::RecycleBin) ? L"Item type" : L"Type");

    m_columns.ShowChosenColumns();

    //  A search's columns are fitted to its results as they arrive, as File
    //  Explorer's are, since its folders and names are longer than any one
    //  folder's.
    if (SearchQuery::IsId (m_listLocation.path) && m_columns.GetView() == DxuiListView::View::Details && count > 0
        && (m_fittedSearch != m_listLocation.path || m_fittedRows != count))
    {
        m_fittedSearch  = m_listLocation.path;
        m_fittedRows    = count;

        //  The folder the search left is fitted again when the search closes.
        m_grownLocation = Location();

        for (size_t column = 0; column < m_columns.GetChosen().size(); column++)
        {
            if (ExplorerListColumns::IsListColumnShown (column, m_columns.GetChosen()[column], m_listLocation.kind, true))
            {
                m_list->FitColumnToVisibleContent (column);
            }
        }
    }
    else if ((m_grownLocation != m_listLocation || m_context.IsPicker()) && m_columns.GetView() == DxuiListView::View::Details && count > 0 && !m_context.browser.IsListLoading())
    {
        m_grownLocation = m_listLocation;

        //  Elsewhere a folder with widths the user set opens with them. In any
        //  other, each column fits its rows, so its values are not cut short
        //  and no column is wider than its widest value. A large folder is
        //  measured a screenful at a time. The name's width doesn't change, as a
        //  long name is cut short in File Explorer too, except in a picker,
        //  whose list is of images that are picked by name. A picker's columns
        //  are fitted again each time its list is filled or filtered.
        size_t  first = (size_t) CatalogModel::Column::Name + (m_context.IsPicker() ? 0 : 1);

        //  A picker's Folder column fits each folder's name, and has room past
        //  it to show that a path follows, which a hover shows in full.
        m_list->SetColumnFitStop ((size_t) CatalogModel::Column::Folder, m_context.IsPicker() ? L" (" : L"", s_kFolderPathPeekDip);

        for (size_t column = first; column < m_columns.GetChosen().size() && !m_columns.HasFolderColumnWidths(); column++)
        {
            //  The list skips a column it hides.
            if (count <= s_kFitAllRowsMax)
            {
                m_list->AutoFitColumnToContent (column);
            }
            else
            {
                m_list->FitColumnToVisibleContent (column);
            }
        }
    }

    m_list->UpdateAutoFitFromRows();

    m_list->SetSelectedRows (m_context.browser.GetSelectedRows(), m_context.browser.GetSelectedRows().empty() ? -1 : m_context.browser.GetSelectedRows()[0]);

    SelectArrivals();

    if (model.HasTabs())
    {
        m_list->SetSortIndicator ((int) model.GetActiveTab().sortColumn, model.GetActiveTab().sortDescending);
    }

    if (m_bars.Fill())
    {
        Layout (m_paneRect);
    }

    isDriveTest = message.empty() && DriveTestHomePage::IsDriveTest (m_context.browser.GetLocation());

    //  An empty search's message is File Explorer's, at the top of the list;
    //  any other empty location's is centered in the pane. Until a search
    //  finds its first match or ends, the message is that it is searching.
    m_listMessageTop = false;

    if (message.empty() && !isDriveTest && m_context.browser.GetRows().empty() && m_context.browser.GetLocation().kind != Location::Kind::None)
    {
        m_listMessageTop = SearchQuery::IsId (m_context.browser.GetLocation().path);
        message                   = m_listMessageTop ? std::wstring (m_context.browser.IsSearchRunning() ? kSearching : kNoSearchMatches) : GetEmptyLocationMessage (m_context.browser.GetLocation().kind);
    }

    m_listMessage->SetTextAlign (DxuiTextHAlign::Center, m_listMessageTop ? DxuiTextVAlign::Top : DxuiTextVAlign::Center);
    m_listMessage->Layout       (GetListMessageRect(), m_context.scaler);

    //  The CassoLink folder with no connections has its help in the list's place.
    linkEmpty = message.empty() && CassoLinkEmptyState::IsEmptyCassoLink (m_context.browser.GetLocation(), m_context.browser.GetRows());

    m_listMessage->SetText (message);
    m_listMessage->SetVisible (!message.empty());
    m_list->SetVisible (message.empty() && !linkEmpty && !isDriveTest);
    m_linkEmpty.SetVisible (linkEmpty);
    m_driveTest.SetVisible (isDriveTest);

    m_context.linkListActions.FillListAction (!message.empty());

    m_context.tabManager.FillTabs();
    m_context.addressBar.FillAddress();
    m_context.addressBar.FillNavTips();
    m_context.preview.FillPreview();
    m_context.statusBar.Fill();
    m_context.dragDrop.RefreshDropTarget();
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::GetListRowCells
//
//  A row's cells, built the first time the list asks for them.
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<DxuiListView::Cell> & ExplorerListPane::GetListRowCells (int row)
{
    static const std::vector<DxuiListView::Cell>  s_kNone;
    const std::vector<CatalogRow>               & rows = m_context.browser.GetRows();
    std::wstring                                  path;



    if (row < 0 || (size_t) row >= m_rowCells.size() || (size_t) row >= rows.size())
    {
        return s_kNone;
    }

    if (!m_rowBuilt[(size_t) row])
    {
        std::vector<DxuiListView::Cell> & cells = m_rowCells[(size_t) row];

        cells         = BrowserCells::ToCells (rows[(size_t) row], m_rowLocation, &m_listIcons);

        //  With extensions hidden, a host file's known extension is left off.
        if (!m_context.browser.GetFolderOptions().showExtensions && !rows[(size_t) row].isDirectory && !rows[(size_t) row].hostPath.empty() && rows[(size_t) row].label.empty())
        {
            cells[0].text = FolderOptions::HideKnownExtension (cells[0].text);
        }

        cells[0].argb = BrowserCells::GetNameArgb (rows[(size_t) row], m_context.browser.GetFolderOptions(), m_rowDark);

        //  A picker's search marks the words typed in each name.
        if (!m_context.browser.GetNameFilter().GetText().empty())
        {
            cells[0].matches = SearchQuery::FindNameMatches (cells[0].text, BrowserNameFilter::SplitFilterWords (m_context.browser.GetNameFilter().GetText()));
        }

        ApplyPropertyCells (row, cells);

        //  Cut and not yet pasted, it draws dimmed, as Explorer's does.
        if (!m_cutPaths.empty() && BrowserRowPaths::TryGetRowPath (m_context.browser.GetRowListing(), row, path) &&
            std::any_of (m_cutPaths.begin(), m_cutPaths.end(), [&] (const std::wstring & cut) { return ExplorerFolderSync::IsSameFolder (cut, path); }))
        {
            cells[0].iconGhosted = true;
        }

        //  A disk image that is not one says so on its icon, once the image
        //  is read in the background.
        if (rows[(size_t) row].isDiskImage && m_rowLocation.kind == Location::Kind::HostFolder)
        {
            m_rowProblems[(size_t) row] = rows[(size_t) row].imageProblem;
            cells[0].iconBroken         = !m_rowProblems[(size_t) row].empty();
        }

        //  A file that arrived in a receiving folder since its last listing.
        if (m_rowLocation.kind == Location::Kind::HostFolder && BrowserRowPaths::TryGetRowPath (m_context.browser.GetRowListing(), row, path))
        {
            cells[0].iconNew = m_context.cassoLinkManager.IsNewFile (path);
        }

        //  In Content view a host item has the lines the shell lists for its
        //  kind, once read; until then, its date and size.
        TryApplyContentDetails (row, cells[0]);

        m_rowBuilt[(size_t) row] = true;
    }

    //  Item check boxes, as File Explorer draws them in every view: a checked
    //  box on a selected item, an empty one on the item under the pointer,
    //  and none on the rest.
    m_rowCells[(size_t) row][0].check = !m_context.browser.GetFolderOptions().checkBoxes ? DxuiListView::Cell::Check::None
                                      : m_list->IsRowSelected (row)                       ? DxuiListView::Cell::Check::On
                                      : (row == m_list->GetHoveredRow())                  ? DxuiListView::Cell::Check::Off
                                                                                          : DxuiListView::Cell::Check::None;

    return m_rowCells[(size_t) row];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::TryApplyContentDetails
//
//  A host item's Content lines from the shell, when read: true then. A
//  search result has its folder and type, and a drive its type, as in
//  File Explorer's Content view.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::TryApplyContentDetails (int row, DxuiListView::Cell & name)
{
    const std::vector<CatalogRow> &  rows = m_context.browser.GetRows();
    Win32ContentDetails::Slots       slots;
    std::wstring                     path;
    bool                             host = false;



    if (m_columns.GetView() != DxuiListView::View::Content || row < 0 || (size_t) row >= rows.size())
    {
        return false;
    }

    host = rows[(size_t) row].folderPath.empty() && !rows[(size_t) row].isDrive
        && (m_rowLocation.kind == Location::Kind::HostFolder || !rows[(size_t) row].hostPath.empty());

    if (!host || !BrowserRowPaths::TryGetRowPath (m_context.browser.GetRowListing(), row, path) || !m_contentDetails.TryGet (path, slots))
    {
        return false;
    }

    name.contentLeft   = { BrowserCells::MakeContentLine (slots[0].label, slots[0].value) };
    name.contentMiddle = { BrowserCells::MakeContentLine (slots[1].label, slots[1].value),
                           BrowserCells::MakeContentLine (slots[2].label, slots[2].value) };
    name.contentRight  = { BrowserCells::MakeContentLine (slots[3].label, slots[3].value),
                           BrowserCells::MakeContentLine (slots[4].label, slots[4].value) };

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::RefreshContentDetails
//
//  The built rows' Content lines again, now that more have been read.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::RefreshContentDetails()
{
    for (size_t at = 0; at < m_rowCells.size(); at++)
    {
        if (m_rowBuilt[at] && !m_rowCells[at].empty())
        {
            TryApplyContentDetails ((int) at, m_rowCells[at][0]);
        }
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::RefreshVolumeCells
//
//  The built rows' File system and Volume name cells again, now that more
//  images have been read.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::RefreshVolumeCells()
{
    const std::vector<CatalogRow> & rows       = m_context.browser.GetRows();
    size_t                          fileSystem = (size_t) CatalogModel::Column::FileSystem;
    size_t                          volumeName = (size_t) CatalogModel::Column::VolumeName;



    for (size_t at = 0; at < m_rowCells.size() && at < rows.size(); at++)
    {
        if (m_rowBuilt[at] && m_rowCells[at].size() > volumeName)
        {
            m_rowCells[at][fileSystem].text = rows[at].collection.fileSystem;
            m_rowCells[at][volumeName].text = rows[at].collection.volumeName;
        }

        if (m_rowBuilt[at] && !m_rowCells[at].empty() && at < m_rowProblems.size() && rows[at].isDiskImage && m_rowLocation.kind == Location::Kind::HostFolder)
        {
            m_rowProblems[at]           = rows[at].imageProblem;
            m_rowCells[at][0].iconBroken = !m_rowProblems[at].empty();
        }
    }

    //  A picker's columns are fitted when it opens, before these values are
    //  read, so the two columns are fitted again to the values.
    if (m_context.IsPicker() && m_columns.GetView() == DxuiListView::View::Details && !m_columns.HasFolderColumnWidths() && rows.size() <= s_kFitAllRowsMax)
    {
        m_list->AutoFitColumnToContent (fileSystem);
        m_list->AutoFitColumnToContent (volumeName);
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::RefreshListIcons
//
//  The rows' icons again, now that more have loaded; nothing else about the
//  rows changes, so a rename in progress carries on.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::RefreshListIcons()
{
    const std::vector<CatalogRow> & rows = m_context.browser.GetRows();



    for (size_t at = 0; at < m_rowCells.size() && at < rows.size(); at++)
    {
        if (m_rowBuilt[at] && !m_rowCells[at].empty())
        {
            m_rowCells[at][0].icon = BrowserCells::GetRowIcon (rows[at], m_rowLocation, m_listIcons);
        }
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::GetListMessageRect
//
//  The list's message, over the list; a search's sits a line below the top
//  of the list, as File Explorer's does.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerListPane::GetListMessageRect() const
{
    RECT  rect = m_context.layout.GetMessageRect (m_list->GetBounds());



    if (m_listMessageTop)
    {
        rect.top += m_context.scaler.ToPx (ExplorerMetrics::kSearchMessageTopDip);
    }

    //  The firewall's message runs to several lines, so it ends at the
    //  pane's middle, with the actions below it, as does a message with the
    //  virtual drives' links below it.
    if (m_context.linkListActions.IsMessageAboveActions())
    {
        rect.bottom = (rect.top + rect.bottom) / 2;
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::SizeListIcons
//
//  The list's icons are drawn at its view's size, so they are fetched at that
//  size rather than scaled up from the tree's. A drag's image follows the
//  same DPI.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::SizeListIcons()
{
    UINT  dpi = GetDpiForWindow (m_context.window.GetHwnd());



    m_listIcons.SetDpi    (dpi);
    m_listIcons.SetSizePx ((m_columns.GetView() == DxuiListView::View::Details) ? MulDiv (DxuiTreeView::s_kIconDip, (int) dpi, (int) DxuiDpiScaler::kBaseDpi)
                           : (m_columns.GetIconDip() > 0)                       ? GetIconBucketPx (m_list->GetViewIconPx())
                                                                                : m_list->GetViewIconPx());

    //  File Explorer draws thumbnails where a name goes under the icon.
    m_listIcons.SetThumbnails (DxuiListItemLayout::GetItemMetrics (m_columns.GetView()).labelBelow || m_columns.GetView() == DxuiListView::View::Home);

    m_listIcons.SetPlainFolders (m_columns.GetView() == DxuiListView::View::Home);

    m_context.dragDrop.SetIconDpi (dpi);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::HandleHomeRowAction
//
//  A local file's location opens here with the file selected; a cloud file's
//  is its own command's. Copilot has no command on the item, so it opens by
//  its address. More actions are the shell's menu for the item.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::HandleHomeRowAction (int row, int action)
{
    static constexpr int  s_kOpenLocation = 0;
    static constexpr int  s_kAskCopilot   = 1;



    CatalogRow  item;
    POINT       screen = {};
    HRESULT     hr     = S_OK;



    if (row < 0 || (size_t) row >= m_context.browser.GetRows().size())
    {
        return;
    }

    item = m_context.browser.GetRows()[(size_t) row];

    if (action == s_kOpenLocation && !item.hostPath.empty())
    {
        std::wstring  folder = BrowserRowPaths::GetParentFolder (item.hostPath);

        m_context.browser.GetNavigator().NavigateToLocation (Location::MakeHostFolder (folder));
        FillList();
        SelectWhenListed (folder, { item.name });
    }
    else if (action == s_kOpenLocation)
    {
        hr = m_context.shellVerbs.RunItemVerb (m_context.window.GetHwnd(), { item.shellId }, "opencontaining");
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
    else if (action == s_kAskCopilot)
    {
        //  Copilot's own command has the file passed to it.
        hr = m_context.menus.RunAskCopilot (item.hostPath.empty() ? item.shellId : item.hostPath);

        if (FAILED (hr))
        {
            ShellExecuteW (m_context.window.GetHwnd(), L"open", L"ms-copilot:", nullptr, nullptr, SW_SHOWNORMAL);
        }
    }
    else
    {
        //  The menu opens at the pointer.
        BOOL  got = GetCursorPos (&screen);

        IGNORE_RETURN_VALUE (got, TRUE);
        got = ScreenToClient (m_context.window.GetHwnd(), &screen);
        IGNORE_RETURN_VALUE (got, TRUE);

        m_list->SetSelectedRow (row);
        m_context.browser.GetSelection().SetSelectedRows (m_list->GetSelectedRows());
        m_context.preview.FillPreview();
        m_menus.ShowListContextMenu (screen.x, screen.y, -1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::GetIconBucketPx
//
//  The size an icon sized with Ctrl and the wheel is read at, then scaled to as
//  it is drawn, so that moving between sizes reads few icons from the shell.
//
////////////////////////////////////////////////////////////////////////////////

int ExplorerListPane::GetIconBucketPx (int iconPx)
{
    static constexpr int  s_kBucketsPx[] = { 16, 20, 24, 32, 40, 48, 64, 96, 128, 192, 256 };



    for (int bucket : s_kBucketsPx)
    {
        if (bucket >= iconPx)
        {
            return bucket;
        }
    }

    return iconPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::SelectWhenListed
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::SelectWhenListed (const std::wstring & folder, std::vector<std::wstring> names)
{
    m_arrivalFolder  = folder;
    m_arrivalNames   = std::move (names);
    m_arrivalUntilMs = GetTickCount64() + s_kArrivalWaitMs;

    SelectArrivals();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::SelectArrivals
//
//  Once every awaited name is listed, those rows are selected, the first
//  focused and scrolled to, and the names are no longer awaited.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::SelectArrivals()
{
    const std::vector<CatalogRow> &  rows     = m_context.browser.GetRows();
    const Location &                 location = m_context.browser.GetLocation();
    std::vector<int>                 found;
    bool                             listed   = (location.kind == Location::Kind::HostFolder && ExplorerFolderSync::IsSameFolder (location.path, m_arrivalFolder))
                                             || (location.kind == Location::Kind::DiskImage && _wcsicmp (location.path.c_str(), m_arrivalFolder.c_str()) == 0);



    if (m_arrivalNames.empty())
    {
        return;
    }

    if (GetTickCount64() > m_arrivalUntilMs || !listed)
    {
        m_arrivalNames.clear();
        return;
    }

    for (size_t i = 0; i < rows.size(); i++)
    {
        for (const std::wstring & name : m_arrivalNames)
        {
            if (_wcsicmp (rows[i].name.c_str(), name.c_str()) == 0)
            {
                found.push_back ((int) i);
                break;
            }
        }
    }

    if (found.size() < m_arrivalNames.size())
    {
        return;
    }

    m_arrivalNames.clear();

    m_context.browser.GetSelection().SetSelectedRows (found);
    m_list->SetSelectedRows (found, found[0]);
    m_list->EnsureVisible (found[0]);

    m_context.preview.FillPreview();
    m_context.statusBar.Fill();
    m_context.toolbars.UpdateCommandBar();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::SelectRowNamed
//
//  False when no row has the name, as when the item was not made.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::SelectRowNamed (const std::wstring & name)
{
    const std::vector<CatalogRow> &  rows = m_context.browser.GetRows();



    for (size_t i = 0; i < rows.size(); i++)
    {
        if (_wcsicmp (rows[i].name.c_str(), name.c_str()) == 0)
        {
            m_context.browser.GetSelection().SetSelectedRows ({ (int) i });
            m_list->SetSelectedRows ({ (int) i }, (int) i);
            m_list->EnsureVisible ((int) i);

            //  As a click on the row would: the preview, the status bar's
            //  count and the command bar follow the new selection.
            m_context.preview.FillPreview();
            m_context.statusBar.Fill();
            m_context.toolbars.UpdateCommandBar();
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::HandleShellListed
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::HandleShellListed (const std::wstring & key)
{
    std::wstring               listKey  = CassoExplorerBrowser::s_kListKey;
    std::wstring               treeKey  = CassoExplorerBrowser::s_kTreeKey;
    std::wstring               hostKey  = CassoExplorerBrowser::s_kHostListKey;
    std::wstring               hostTree = CassoExplorerBrowser::s_kHostTreeKey;
    std::wstring               nodeId;
    HRESULT                    hr       = S_OK;
    std::vector<std::wstring>  paths;



    if (key.starts_with (hostTree))
    {
        for (bool underCasso : { true, false })
        {
            nodeId = TreeModel::MakeFolderId (underCasso, key.substr (hostTree.size()));

            if (m_context.treePane.HasNode (nodeId))
            {
                m_context.browser.GetTreeModel().Invalidate (nodeId);
                m_context.treePane.ReloadChildren (nodeId);
            }
        }
    }
    else if (key.starts_with (BrowserLoader::s_kCassoImagesKey))
    {
        if (m_context.browser.GetLocation().kind == Location::Kind::Root && m_context.browser.GetLocation().path == TreeModel::kCassoRootId
            && m_context.browser.GetLoader().GetCassoImages().IsReadOrReading (key))
        {
            //  A row the user picked while the list was being read stays
            //  picked.
            hr = m_context.browser.RefreshKeepingSelection();
            IGNORE_RETURN_VALUE (hr, S_OK);
            FillList();
        }
    }
    else if (key.starts_with (hostKey))
    {
        if (m_context.browser.GetLocation().kind == Location::Kind::HostFolder && m_context.browser.GetLocation().path == key.substr (hostKey.size()))
        {
            hr = m_context.browser.RefreshKeepingSelection();
            IGNORE_RETURN_VALUE (hr, S_OK);
            FillList();
        }
    }
    else if (key.starts_with (CassoExplorerBrowser::s_kPreviewKey))
    {
        //  An archive's contents, read on a network, for the preview of the
        //  archive selected, if it is the selection.
        m_context.browser.GetSelection().GetSelectedHostPaths (paths);

        if (paths.size() == 1 && paths[0] == key.substr (wcslen (CassoExplorerBrowser::s_kPreviewKey)))
        {
            m_context.browser.GetPreviewer().UpdatePreview();
            m_context.preview.FillPreview();
        }
    }
    else if (key.starts_with (listKey))
    {
        if (m_context.browser.GetShellListings().IsReadOrReading (key)
            && ((m_context.browser.GetLocation().kind == Location::Kind::ShellFolder && m_context.browser.GetLocation().path == key.substr (listKey.size()))
                || (m_context.browser.IsHomeLocation() && key.substr (listKey.size()) == IShellItemVerbs::kHomeId)))
        {
            //  Home reads again while it is shown, so its selection stays.
            hr = m_context.browser.IsHomeLocation() ? m_context.browser.Reload (true) : m_context.browser.RefreshKeepingSelection();
            IGNORE_RETURN_VALUE (hr, S_OK);
            FillList();
        }
    }
    else if (key.starts_with (treeKey))
    {
        nodeId = std::wstring (TreeModel::kShellRootTag) + key.substr (treeKey.size());

        if (m_context.treePane.HasNode (nodeId))
        {
            m_context.browser.GetTreeModel().Invalidate (nodeId);
            m_context.treePane.ReloadChildren (nodeId);
        }
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::GetEmptyLocationMessage
//
//  What an empty list says, in the words the holding file system uses. ProDOS
//  calls them directories, which is what the command line's mkdir and rmdir
//  make, and Windows calls them folders. An empty disk image is worth telling
//  apart from either: it holds nothing at all, where an empty folder says
//  nothing about the rest of the disk.
//
//  What an empty list says, for the kind of thing being looked at.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ExplorerListPane::GetEmptyLocationMessage (Location::Kind kind)
{
    switch (kind)
    {
        case Location::Kind::HostFolder:    return L"This folder is empty.";
        case Location::Kind::DiskDirectory: return L"This directory is empty.";
        case Location::Kind::DiskImage:     return L"This disk image is empty.";
        default:                            return L"This location is empty.";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR ExplorerListPane::GetCursorForPoint (POINT clientPx) const
{
    if (!m_list->IsVisible() || !ExplorerLayout::Contains (m_list->GetBounds(), clientPx))
    {
        return nullptr;
    }

    return m_list->AsControl().GetCursorForPoint (clientPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::Tick
//
//  Returns whether a scrollbar, the header or a group is moving, or the
//  CassoLink empty state is animating, or the Drive Test page is being measured.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::Tick (int64_t nowMs)
{
    int  moved = (int) m_list->TickScrollbars (nowMs)
               | (int) m_list->IsHeaderSliding (nowMs)
               | (int) m_list->IsGroupSliding()
               | (int) m_linkEmpty.Tick (nowMs)
               | (int) m_driveTest.Tick (nowMs);



    return moved != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::HitTestRow
//
//  The row under a point in the window's client area; the list tests points
//  relative to its bounds.
//
////////////////////////////////////////////////////////////////////////////////

int ExplorerListPane::HitTestRow (POINT client) const
{
    RECT  bounds = m_list->GetBounds();



    return m_list->HitTestRow (client.x - bounds.left, client.y - bounds.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::ReleasePress
//
//  The list's press ends before a drag of the selection; the drag loop has
//  the release, and the list would otherwise extend the selection on the
//  next move.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::ReleasePress()
{
    DxuiMouseEvent  release;
    RECT            bounds = m_list->GetBounds();



    release.kind        = DxuiMouseEventKind::Up;
    release.button      = DxuiMouseButton::Left;
    release.positionDip = POINT { bounds.left, bounds.top };
    m_list->AsControl().OnMouse (release);
    m_context.input.ReleasePressed();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::TryGetRenameRect
//
//  The row's name cell, in the window's client area, scrolled into view
//  first; in Details, inside the row, as the selection box is, not over the
//  whole of it.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::TryGetRenameRect (int row, RECT & outRect)
{
    RECT  bounds = m_list->GetBounds();



    m_list->EnsureVisible (row);

    if (!m_list->GetCellTextRectPx (row, 0, outRect))
    {
        return false;
    }

    OffsetRect (&outRect, bounds.left, bounds.top);

    if (m_columns.GetView() == DxuiListView::View::Details)
    {
        InflateRect (&outRect, 0, -m_context.scaler.ToPx (DxuiListView::s_kRowBoxInsetYDip));
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::CaptureView
//
//  Where the list is looking and what it has selected, ahead of a re-read.
//  The focused item counts only as part of the selection it belongs to.
//
//  The anchor counts rows, and the list's top is a line, with a group's
//  header a line of its own. The top is the first row at or after the top
//  line, and the capacity is the rows on screen, headers left out. A view at
//  its end then reads as one at its end.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::CaptureView (RefreshAnchor::Before & outBefore) const
{
    int  topLine  = m_list->GetTopRow();
    int  lines    = m_list->GetLineCount();
    int  shown    = (std::min) (topLine + m_list->GetVisibleRowCapacity(), lines);
    int  topRow   = -1;
    int  capacity = 0;



    for (int line = (std::max) (topLine, 0); line < shown; line++)
    {
        int  row = m_list->GetRowOfLine (line);

        if (row < 0)
        {
            continue;
        }

        topRow = (topRow < 0) ? row : topRow;
        capacity++;
    }

    m_isTopAtStart     = topLine <= 0;
    m_isTopOnHeader    = topLine >= 0 && topLine < lines && m_list->GetRowOfLine (topLine) < 0;
    outBefore.topRow   = (topRow < 0) ? 0 : topRow;
    outBefore.capacity = capacity;
    outBefore.selected = m_list->GetSelectedRows();
    outBefore.focused  = m_list->IsRowSelected (m_list->GetSelectedRow()) ? m_list->GetSelectedRow() : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::RestoreView
//
//  The top row last, since restoring the selection scrolls it into view. By
//  whole rows, so an unmoved top leaves the view as it was, and rows a page
//  down or the list's end lifted stay lifted.
//
//  The anchor's top is a row; the list's is a line, so a group's header
//  above the row stays in view.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::RestoreView (const RefreshAnchor::After & after)
{
    int  topLine = m_list->GetLineOfRow (after.topRow);



    //  A view at the start stays there, and one whose top was a group's
    //  header keeps the header on top.
    if (m_isTopAtStart)
    {
        topLine = 0;
    }
    else if (m_isTopOnHeader && topLine > 0 && m_list->GetRowOfLine (topLine - 1) < 0)
    {
        topLine--;
    }

    m_list->SetSelectedRows (after.selected, after.focused);
    m_list->MoveTopRow      ((topLine < 0) ? after.topRow : topLine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::StartLoaders
//
//  The icons and the Content view's details, read on background threads;
//  each thread posts to the window when some are in.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::StartLoaders()
{
    if (m_context.app.pictures != nullptr)
    {
        m_picturesHwnd = m_context.window.GetHwnd();

        m_listIcons.SetPictures (m_context.app.pictures);
        m_context.app.pictures->AddTarget (m_picturesHwnd, (UINT) AppMessage::ExplorerPicturesReady);
    }

    m_listIcons.LoadInBackground (m_context.window.GetHwnd(), (UINT) AppMessage::ExplorerIconsLoaded);
    m_contentDetails.Start (m_context.window.GetHwnd(), (UINT) AppMessage::ExplorerContentDetails);
    m_propertyValues.Start (m_context.window.GetHwnd(), (UINT) AppMessage::ExplorerContentDetails);

    m_context.browser.SetVolumeFactsNotify ([hwnd = m_context.window.GetHwnd()] () { PostMessageW (hwnd, (UINT) AppMessage::ExplorerVolumeFacts, 0, 0); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::HandleCardRead
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::HandleCardRead()
{
    if (m_bars.TakeCardRead())
    {
        Layout (m_paneRect);
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::HandleIconsLoaded
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::HandleIconsLoaded()
{
    if (m_listIcons.TakeLoaded())
    {
        RefreshListIcons();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::HandlePicturesReady
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::HandlePicturesReady (WPARAM wParam)
{
    if (wParam == IDiskPictures::kPicturesChanged)
    {
        m_listIcons.ForgetPictures();
        RefreshListIcons();
    }
    else if (m_listIcons.ForgetMissingPictures())
    {
        RefreshListIcons();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::HandleContentDetailsArrived
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::HandleContentDetailsArrived()
{
    if (m_contentDetails.TakeArrived())
    {
        RefreshContentDetails();
    }

    if (m_propertyValues.TakeArrived())
    {
        const BrowserModel &  model = m_context.browser.GetBrowserModel();

        static constexpr ULONGLONG  s_kRearrangeMs = 1000;

        ULONGLONG  now      = GetTickCount64();
        bool       property = model.HasTabs() && (RowGrouping::IsPropertyField (model.GetActiveTab().groupBy) || m_context.browser.GetRowOrder().IsPropertyColumn ((int) model.GetActiveTab().sortColumn));

        //  Rows sorted or grouped by a property move as its values arrive: at
        //  most once a second, so a large folder stays usable, and when the
        //  last have arrived.
        if (property && (m_propertyValues.IsQueueEmpty() || now - m_lastRearrangeMs >= s_kRearrangeMs))
        {
            m_lastRearrangeMs = now;
            m_context.browser.GetRowOrder().SetGroupBy (model.GetActiveTab().groupBy, model.GetActiveTab().groupDescending);
            FillList();
        }

        RefreshPropertyCells();
        FitColumnsRead();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::FitColumnOnceRead
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::FitColumnOnceRead (size_t column)
{
    if (std::find (m_columnsToFit.begin(), m_columnsToFit.end(), column) == m_columnsToFit.end())
    {
        m_columnsToFit.push_back (column);
    }

    FitColumnsRead();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::GetPropertyPath
//
//  An item with no file, as a device in Network or a file in a zip, goes by
//  the shell's id for it.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListPane::GetPropertyPath (int row, std::wstring & outPath) const
{
    if (BrowserRowPaths::TryGetRowPath (m_context.browser.GetRowListing(), row, outPath))
    {
        return true;
    }

    outPath = m_context.browser.GetRows()[(size_t) row].shellId;

    return !outPath.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::FitColumnsRead
//
//  Each column waiting for its values is fitted to the rows on screen, which
//  costs a screenful however large the folder. It stops waiting once every
//  row on screen has its values.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::FitColumnsRead()
{
    const std::vector<CatalogRow> &  rows    = m_context.browser.GetRows();
    int                              top     = m_list->GetTopRow();
    int                              end     = (std::min) ((int) rows.size(), top + m_list->GetVisibleRowCapacity() + 1);
    bool                             allRead = true;
    Win32PropertyColumns::Values     values;
    std::wstring                     path;



    if (m_columnsToFit.empty())
    {
        return;
    }

    for (int row = top; row < end && allRead; row++)
    {
        allRead = !GetPropertyPath (row, path) || m_propertyValues.TryGet (path, GetPropertyStamp (rows[(size_t) row]), values);
    }

    for (size_t column : m_columnsToFit)
    {
        m_list->FitColumnToVisibleContent (column);
    }

    if (allRead)
    {
        m_columnsToFit.clear();
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::ApplyPropertyCells
//
//  A row's cells for the shell property columns, once the values are read;
//  until then, and for an item with no file, the cells are blank.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::ApplyPropertyCells (int row, std::vector<DxuiListView::Cell> & cells)
{
    const std::vector<CatalogRow> &  rows  = m_context.browser.GetRows();
    size_t                           count = m_context.prefs.propertyColumns.size();
    Win32PropertyColumns::Values     values;
    std::wstring                     path;



    if (count == 0 || row < 0 || (size_t) row >= rows.size())
    {
        return;
    }

    cells.resize (CatalogModel::kColumnCount + count);

    if (!m_propertiesShown || !GetPropertyPath (row, path) || !m_propertyValues.TryGet (path, GetPropertyStamp (rows[(size_t) row]), values))
    {
        return;
    }

    for (size_t property = 0; property < count && property < values.size(); property++)
    {
        cells[CatalogModel::kColumnCount + property].text = values[property].text;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListPane::RefreshPropertyCells
//
//  The built rows' property cells again, now that more have been read.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListPane::RefreshPropertyCells()
{
    for (size_t at = 0; at < m_rowCells.size(); at++)
    {
        if (m_rowBuilt[at] && !m_rowCells[at].empty())
        {
            ApplyPropertyCells ((int) at, m_rowCells[at]);
        }
    }

    m_context.window.Invalidate();
}
