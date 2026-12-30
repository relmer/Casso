#include "Pch.h"
#include "CassoExplorer/Window/Panes/ExplorerTreePane.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"

#include "CassoExplorer/Window/Managers/ExplorerTabManager.h"
#include "CassoExplorer/CassoExplorerShell.h"
#include "CassoExplorer/Model/SearchQuery.h"
#include "Core/PathResolver.h"
#include "CassoExplorer/Window/ExplorerMetrics.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Window/Managers/ExplorerLayout.h"
#include "CassoExplorer/Window/Managers/ExplorerFolderSync.h"
#include "Seams/Win32ShellItemVerbs.h"
#include "CassoExplorer/Window/Managers/ExplorerMenus.h"
#include "Seams/Win32ShellIcons.h"
#include "CassoExplorer/Window/Panes/ExplorerAddressBar.h"
#include "CassoExplorer/Window/Managers/ExplorerInput.h"
#include "CassoExplorer/Window/Panes/ExplorerPane.h"
#include "CassoExplorer/Window/Managers/ExplorerCommandManager.h"
#include "CassoExplorer/CassoExplorerCommands.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::ExplorerTabManager
//
////////////////////////////////////////////////////////////////////////////////

ExplorerTabManager::ExplorerTabManager (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::Create
//
//  The strip, as a child of the window, and its settings and handlers
//  once the window has its HWND.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::Create()
{
    m_tabs = m_context.window.CreateChild<DxuiTabStrip>();

    m_context.window.SetMouseHandler (m_tabs, [this] (const DxuiMouseEvent & ev) { return HandleTabsMouse (ev); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::Configure
//
//  The tabs are drawn as File Explorer's are, and the tab close glyph is
//  Segoe Fluent Icons', thinner than MDL2's.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::Configure()
{
    m_tabs->SetStyle         (DxuiTabStripStyle::Explorer);
    m_tabs->SetNewTabGapDip  (ExplorerMetrics::kNewTabGapDip);
    m_tabs->SetIconFace      (DxuiTextRenderer::IsFontFamilyInstalled (DxuiToolbar::kFluentIconFace)
                              ? DxuiToolbar::kFluentIconFace
                              : DxuiToolbar::kMdl2IconFace);

    m_tabs->SetOnChange ([this] (int index) { SwitchToTab ((size_t) index); });
    m_tabs->SetOnMove   ([this] (int from, int to)
    {
        bool  moved = m_context.browser.GetNavigator().MoveTab ((size_t) from, (size_t) to);

        IGNORE_RETURN_VALUE (moved, true);
        m_context.window.SaveSession();
    });
    m_tabs->SetOnDragMove ([this] (int index, POINT point, bool tornOff) { HandleTabDragMove (index, point, tornOff); });
    m_tabs->SetOnDragEnd  ([this] (int index, POINT point, bool tornOff) { HandleTabDragEnd  (index, point, tornOff); });
    m_tabs->SetOnNewTab   ([this]() { m_context.commandManager.Dispatch (CassoExplorerCommands::kNewTab); });
    m_tabs->SetOnClose    ([this] (int index) { CloseTabAt ((size_t) index); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::ApplyTheme
//
//  The tabs are on the caption's color, as Explorer's are, and the selected
//  one joins the row below it, the menu bar's strip.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::ApplyTheme (const DxuiTheme & theme)
{
    if (m_tabs == nullptr)
    {
        return;
    }

    m_tabs->SetStripFill    (theme.titleBarTop);
    m_tabs->SetSelectedFill (theme.navStrip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::Layout
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::Layout (const RECT & rect)
{
    m_tabs->Layout (rect, m_context.scaler);
    FillTabs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::HandleTabsMouse
//
//  The tabs' mouse handler. A drag whose button came up away from the
//  window is canceled; a right-click on a tab opens its menu as the button
//  comes up, as Explorer's does. The hover goes off as the pointer moves off
//  the strip.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerTabManager::HandleTabsMouse (const DxuiMouseEvent & ev)
{
    POINT           point   = ev.positionDip;
    bool            over    = ev.kind != DxuiMouseEventKind::Leave && ExplorerLayout::Contains (m_tabs->GetBounds(), point);
    bool            handled = false;
    DxuiMouseEvent  away    = ev;



    if (m_tabs->IsDragging() && ev.kind == DxuiMouseEventKind::Move && ev.button != DxuiMouseButton::Left)
    {
        CancelTabDrag();
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Right && over && m_tabs->HitTest (point.x, point.y) >= 0)
    {
        m_menuTab = m_tabs->HitTest (point.x, point.y);
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Leave)
    {
        m_menuTab = -1;
    }

    if (ev.kind == DxuiMouseEventKind::Up && ev.button == DxuiMouseButton::Right && m_menuTab >= 0)
    {
        int  tab = m_menuTab;

        m_menuTab = -1;

        if (over)
        {
            ShowTabContextMenu (point.x, point.y, tab);
        }

        return true;
    }

    if (!over && !m_tabs->IsInteracting())
    {
        if (m_tabs->GetHoverIndex() >= 0)
        {
            away.kind        = DxuiMouseEventKind::Move;
            away.positionDip = { -1, -1 };

            m_tabs->OnMouse (away);
            m_context.window.Invalidate();
        }

        return false;
    }

    handled = m_tabs->OnMouse (ev);

    if (handled)
    {
        m_context.window.Invalidate();
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::HandleEscapeKey
//
//  Escape cancels a tab drag, as in File Explorer: the card goes, the gap
//  closes and the tab is back where it was.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerTabManager::HandleEscapeKey (const DxuiKeyEvent & ev)
{
    if (ev.kind != DxuiKeyEventKind::Down || ev.vk != VK_ESCAPE || !m_tabs->IsDragging())
    {
        return false;
    }

    CancelTabDrag();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::HitTest
//
//  The tab under a point in the window's client area, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int ExplorerTabManager::HitTest (POINT client) const
{
    return m_tabs->HitTest (client.x, client.y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::OpenInNewWindow
//
//  Another window of the app on the path, stepped down and right from this
//  one, as File Explorer's opens.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::OpenInNewWindow (const std::wstring & path)
{
    CassoExplorerWindowRequest  request;
    CassoExplorerWindow       * opened  = nullptr;



    if (path.empty() || m_context.app.host == nullptr)
    {
        return;
    }

    request.openPath  = path;
    request.placement = m_context.window.GetPlacement();
    request.cascade   = true;

    opened = m_context.app.host->OpenWindow (std::move (request));

    if (opened == nullptr)
    {
        m_context.window.ShowMessage (L"A new window could not be opened.", MB_ICONERROR);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::SelectInFolder
//
//  The item's folder in the tab already on it, switched to, or in a new tab,
//  with the item selected once it is listed. A disk image, an archive or a
//  folder is selected in its parent as a file is, not opened. The preview
//  pane is turned on, so the selected item is previewed.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::SelectInFolder (const std::wstring & path)
{
    std::wstring  folder = BrowserRowPaths::GetParentFolder (path);
    std::wstring  name   = std::filesystem::path (path).filename().wstring();



    if (!m_context.prefs.previewVisible)
    {
        m_context.prefs.previewVisible = true;
        m_context.preview.SetPinned (true);
        m_context.layout.RecomputeLayout();
    }

    for (size_t tab = 0; tab < m_context.browser.GetBrowserModel().GetTabCount(); tab++)
    {
        const Location &  location = m_context.browser.GetBrowserModel().GetTab (tab).location;

        if (location.kind == Location::Kind::HostFolder && ExplorerFolderSync::IsSameFolder (location.path, folder))
        {
            SwitchToTab (tab);
            m_context.listPane.SelectWhenListed (folder, { name });
            return;
        }
    }

    m_context.browser.GetNavigator().OpenInNewTab (Location::MakeHostFolder (folder));
    m_context.listPane.FillList();
    m_context.listPane.SelectWhenListed (folder, { name });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::OpenPathInNewTab
//
//  Opens a folder, a disk image, or a file's folder in a new tab. A location
//  that a tab already shows is switched to instead of opened again.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::OpenPathInNewTab (const std::wstring & path)
{
    std::wstring  full       (MAX_PATH, L'\0');
    DWORD         length     = GetFullPathNameW (path.c_str(), (DWORD) full.size(), full.data(), nullptr);
    DWORD         attributes = INVALID_FILE_ATTRIBUTES;



    //  The Recycle Bin, by its name or the shell's.
    if (_wcsicmp (path.c_str(), TreeModel::GetRootLabel (Location::kRecycleBinId).c_str()) == 0 || _wcsicmp (path.c_str(), L"shell:RecycleBinFolder") == 0)
    {
        OpenOrSwitchToTab (Location::MakeRecycleBin());
        return;
    }

    //  Any other folder by the shell's name for it, such as shell:Libraries.
    if (Location::IsShellName (path))
    {
        Location  shellFolder = Location::MakeShellFolder (path, std::wstring());
        HRESULT   hr          = m_context.shellVerbs.GetShellItemName (path, shellFolder.label);

        IGNORE_RETURN_VALUE (hr, S_OK);
        OpenOrSwitchToTab (shellFolder);
        return;
    }

    if (length >= full.size())
    {
        full.resize (length);
        length = GetFullPathNameW (path.c_str(), (DWORD) full.size(), full.data(), nullptr);
    }

    if (length == 0 || length >= full.size())
    {
        return;
    }

    full.resize (length);

    //  A network path is not looked at, since an unreachable share would stop
    //  the window until the network times out: one that is not a disk image
    //  opens as a folder, and its list reports whatever its read finds.
    attributes = !PathResolver::IsNetworkPath (full) ? GetFileAttributesW (full.c_str())
               : HostFolderReader::IsSupportedImage (full)  ? FILE_ATTRIBUTE_NORMAL
               :                                       FILE_ATTRIBUTE_DIRECTORY;

    //  A directory inside a disk image is not on the host, so the path is
    //  parsed as a typed address.
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        (void) m_context.browser.GetNavigator().OpenAddressInNewTab (full);
        return;
    }

    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
    {
        OpenOrSwitchToTab (Location::MakeHostFolder (full));
    }
    else if (HostFolderReader::IsSupportedImage (full))
    {
        OpenOrSwitchToTab (Location::MakeDiskImage (full));
    }
    else if (m_context.browser.GetHostFolders().IsArchive (full))
    {
        OpenOrSwitchToTab (Location::MakeShellFolder (full, std::filesystem::path (full).filename().wstring()));
    }
    else
    {
        //  A file opens its folder with the file selected and previewed.
        std::wstring  folder = BrowserRowPaths::GetParentFolder (full);

        OpenOrSwitchToTab (Location::MakeHostFolder (folder));
        m_context.listPane.SelectWhenListed (folder, { std::filesystem::path (full).filename().wstring() });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::OpenOrSwitchToTab
//
//  Switches to the first tab that shows the location, or opens a new tab on
//  it when none does.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::OpenOrSwitchToTab (const Location & location)
{
    size_t  tabCount = m_context.browser.GetBrowserModel().GetTabCount();



    for (size_t tab = 0; tab < tabCount; tab++)
    {
        if (m_context.browser.GetBrowserModel().GetTab (tab).location == location)
        {
            SwitchToTab (tab);
            return;
        }
    }

    m_context.browser.GetNavigator().OpenInNewTab (location);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::ShowTabContextMenu
//
//  Explorer's tab menu. With one tab there are no others to close, and the
//  last tab has none to its right, so those rows are disabled rather than
//  doing nothing.
//
//  The tab strip's menu, and the pieces the menus share: one command row,
//  Copy as path over the selection, and Properties, which is Windows' own
//  sheet for a host item and the catalog details for an entry in an image.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::ShowTabContextMenu (int x, int y, int index)
{
    std::vector<DxuiPopupMenuItem>  items;
    size_t                          tab   = (size_t) index;
    size_t                          count = m_context.browser.GetBrowserModel().GetTabCount();



    m_context.menus.GetMenuCommands().clear();

    m_context.menus.AddMenuCommand (items, L"&Close tab", [this, tab]() { CloseTabAt (tab); }, L"Ctrl+W");

    m_context.menus.AddMenuCommand (items, L"Close &other tabs", [this, tab]()
    {
        if (m_context.browser.GetNavigator().CloseOtherTabs (tab))
        {
            m_context.listPane.FillList();
        }
    });

    m_context.menus.AddMenuCommand (items, L"Close tabs to the &right", [this, tab]()
    {
        if (m_context.browser.GetNavigator().CloseTabsToRight (tab))
        {
            m_context.listPane.FillList();
        }
    });

    m_context.menus.AddMenuCommand (items, L"&Duplicate tab", [this, tab]()
    {
        m_context.browser.GetNavigator().DuplicateTab (tab);
        m_context.listPane.FillList();
    });

    //  File Explorer's icons: an X on Close tab and two squares on Duplicate.
    m_context.menus.GetMenuCommands()[0]->menuSvg   = m_context.menus.GetMenuSvg (L"windows.close");
    m_context.menus.GetMenuCommands()[1]->isEnabled = [count]() { return count > 1; };
    m_context.menus.GetMenuCommands()[2]->isEnabled = [tab, count]() { return tab + 1 < count; };
    m_context.menus.GetMenuCommands()[3]->menuGlyph = s_kpszMdl2Copy;

    DxuiContextMenu::Show (*m_context.window.GetPopupHost(), x, y, std::move (items));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::ShowKeyboardMenu
//
//  The Menu key's and Shift+F10's menu: the selected tab's, under its left
//  edge.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerTabManager::ShowKeyboardMenu()
{
    int   selected = m_tabs->GetSelected();
    RECT  tab      = {};



    if (selected < 0)
    {
        return false;
    }

    tab = m_tabs->GetTabScreenRect (selected);
    ShowTabContextMenu (std::max (tab.left, m_tabs->GetBounds().left), tab.bottom, selected);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::FillTabs
//
//  Tabs from the left of the strip, labeled by where each tab is. They share
//  the strip's width less the + button, no wider than a full tab and no
//  narrower than the minimum; past that the strip scrolls.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::FillTabs()
{
    const BrowserModel              & model   = m_context.browser.GetBrowserModel();
    RECT                              strip   = m_tabs->GetBounds();
    int                               width   = m_context.scaler.ToPx (kTabWidthDip);
    int                               count   = (int) model.GetTabCount();
    int                               lead    = (int) std::lround (m_context.scaler.ToPxf (ExplorerMetrics::kTabLeadDip));
    int                               plus    = m_context.scaler.ToPx (DxuiTabStrip::kNewTabWidthDip) + (int) std::lround (m_context.scaler.ToPxf (ExplorerMetrics::kNewTabGapDip));
    std::vector<DxuiTabStrip::Tab>    tabs;
    size_t                            index   = 0;
    std::vector<size_t>               loading;



    if (count > 0)
    {
        width = std::clamp (((int) (strip.right - strip.left) - lead - plus) / count, m_context.scaler.ToPx (kTabMinWidthDip), width);
    }

    for (index = 0; index < model.GetTabCount(); index++)
    {
        DxuiTabStrip::Tab  tab;
        const Location &   location = model.GetTab (index).location;

        //  Tabs start below the strip's top, as Explorer's do, and reach its
        //  bottom, where the selected one joins the row below.
        tab.label = m_context.browser.GetCells().GetTabLabel (index);
        tab.rect  = RECT { strip.left + lead + (int) index * width, strip.top + m_context.scaler.ToPx (ExplorerMetrics::kTabTopDip), strip.left + lead + (int) (index + 1) * width, strip.bottom };

        switch (location.kind)
        {
            case Location::Kind::None:          tab.icon = m_context.shellIcons.GetForPath (IShellItemVerbs::kHomeTreeId, true); break;
            case Location::Kind::Root:
                tab.icon = m_context.shellIcons.GetForKind ((location.path == TreeModel::kCassoRootId)                ? IShellIcons::Kind::Casso
                                                          : (location.path == TreeModel::kDriveTestId)                ? IShellIcons::Kind::DiskReads
                                                          : (location.path == TreeModel::kCassoLinkRootId
                                                             || location.path.starts_with (TreeModel::kLinkRootTag)) ? IShellIcons::Kind::AppleMachine
                                                                                                                      : IShellIcons::Kind::ThisPc);
                break;

            case Location::Kind::RecycleBin:    tab.icon = m_context.shellIcons.GetForKind (IShellIcons::Kind::RecycleBin); break;
            case Location::Kind::DiskDirectory: tab.icon = m_context.shellIcons.GetForKind (IShellIcons::Kind::Folder); break;
            case Location::Kind::DiskImage:     tab.icon = m_context.shellIcons.GetForPath (location.path, false);     break;
            case Location::Kind::Partition:     tab.icon = m_context.shellIcons.GetForKind (IShellIcons::Kind::Partition); break;
            default:                            tab.icon = SearchQuery::IsId (location.path) ? m_context.shellIcons.GetForKind (IShellIcons::Kind::Search)
                                                                                         : m_context.shellIcons.GetForPath (location.path, true);
                                                break;
        }

        tabs.push_back (tab);
    }

    //  A search refills the tabs as its results come in. The spinner's frame
    //  goes into the new tabs, so the strip is never drawn with the search
    //  icon between frames.
    loading = GetLoadingTabs();

    if (!loading.empty() && m_spinnerFrame >= 0 && (size_t) m_spinnerFrame < m_spinnerFrames.size())
    {
        for (size_t at : loading)
        {
            tabs[at].icon = m_spinnerFrames[(size_t) m_spinnerFrame];
        }

        m_spinningTabs = loading;
    }
    else
    {
        m_spinnerFrame = -1;
        m_spinningTabs.clear();
    }

    m_tabs->SetTabs (std::move (tabs));
    m_tabs->SetSelected ((int) model.GetActiveIndex());
    m_context.folderSync.UpdateThumbnailFolders (false);

    if (!loading.empty())
    {
        TickSpinner (CassoExplorerWindow::GetNowMs());
        m_context.window.ArmTick();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::GetLoadingTabs
//
//  The tabs whose search is running, active or not, and the active tab while
//  its list loads, in tab order.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> ExplorerTabManager::GetLoadingTabs() const
{
    const BrowserModel   & model   = m_context.browser.GetBrowserModel();
    std::vector<size_t>    loading;



    for (size_t index = 0; index < model.GetTabCount(); index++)
    {
        bool  isActive = index == model.GetActiveIndex();



        if ((isActive && m_context.browser.IsListLoading()) || m_context.browser.IsSearchRunning (model.GetTab (index).location))
        {
            loading.push_back (index);
        }
    }

    return loading;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::TickSpinner
//
//  While a tab's search runs, or the active tab's list loads, a spinner
//  replaces its icon, as in Explorer. The icon comes back as soon as that ends.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerTabManager::TickSpinner (int64_t nowMs)
{
    static constexpr int  s_kFrames  = 240;
    static constexpr int  s_kCycleMs = 2000;
    int                   sizePx     = m_context.scaler.ToPx (16);
    uint32_t              rgb        = (m_context.theme != nullptr) ? m_context.theme->Accent() : 0xFF4CC2FF;
    int                   frame      = (int) ((nowMs % s_kCycleMs) * s_kFrames / s_kCycleMs);
    std::vector<size_t>   loading    = GetLoadingTabs();



    //  A tab that finished gets its icon back.
    if (!std::ranges::includes (loading, m_spinningTabs))
    {
        FillTabs();
        return true;
    }

    if (loading.empty() || m_tabs->GetTabs().empty() || (frame == m_spinnerFrame && loading == m_spinningTabs))
    {
        return false;
    }

    if (sizePx != m_spinnerPx || rgb != m_spinnerRgb || m_spinnerFrames.empty())
    {
        m_spinnerPx  = sizePx;
        m_spinnerRgb = rgb;
        m_spinnerFrames.assign (s_kFrames, nullptr);
    }

    //  Make each frame's image on first use.
    if (m_spinnerFrames[(size_t) frame] == nullptr)
    {
        m_spinnerFrames[(size_t) frame] = std::make_shared<const DxuiIconImage> (DxuiIconImage::MakeSpinnerFrame (frame, s_kFrames, sizePx, rgb));
    }

    m_spinnerFrame = frame;
    m_spinningTabs = loading;

    for (size_t at : loading)
    {
        m_tabs->SetTabIcon (at, m_spinnerFrames[(size_t) frame]);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::SwitchToTab
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::SwitchToTab (size_t index)
{
    //  An address being typed belongs to the tab it was typed in, so it is
    //  dropped, as in Explorer, and the new tab's address shows.
    if (m_context.addressBar.EndEdit())
    {
        if (m_context.input.GetFocusPane() == ExplorerPane::Address)
        {
            m_context.input.SetFocusPane (ExplorerPane::List);
        }
    }

    m_context.preview.SaveTabState();
    m_context.browser.SetTabTopRow (m_context.listPane.GetListView()->GetTopRow());
    m_context.browser.SetTabTreeRow (m_context.treePane.GetTopRow());

    //  A tab left on a folder deleted since moves up as it is shown.
    if (m_context.browser.GetNavigator().SwitchTab (index))
    {
        m_context.browser.GetLoader().LeaveMissingLocation();
        m_context.preview.RestoreTabState();
        m_context.listPane.FillList();

        //  A tab is as it was left, scrolled where it was.
        m_context.listPane.GetListView()->SetTopRow (m_context.browser.GetTabTopRow());

        if (m_context.browser.GetTabTreeRow() >= 0)
        {
            m_context.treePane.SetTopRow (m_context.browser.GetTabTreeRow());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::HandleTabDragMove
//
//  The card moves with the pointer from the first move of the drag. Torn
//  off, the tab may be over another window's strip, which opens a gap.
//
//  A tab dragged off the strip: the card that moves with the pointer, the
//  other window's strip it is over, and where it goes on the drop -- into
//  that window, or into a window of its own.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::HandleTabDragMove (int index, POINT client, bool tornOff)
{
    POINT  screen = client;
    POINT  grab   = m_tabs->GetDragGrab();
    BOOL   mapped = ClientToScreen (m_context.window.GetHwnd(), &screen);



    IGNORE_RETURN_VALUE (mapped, TRUE);

    if (m_tabDragVisual.IsShown())
    {
        m_tabDragVisual.MoveTo (POINT { screen.x - grab.x, screen.y - grab.y });
    }
    else
    {
        ShowTabDragVisual (index, screen);
    }

    SetTabDragTarget (tornOff ? FindTabStripAt (screen) : nullptr, screen);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::HandleTabDragEnd
//
//  A drop on this strip has already moved the tab. Torn off, it goes to the
//  strip of the window under the pointer, or into a window of its own.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::HandleTabDragEnd (int index, POINT client, bool tornOff)
{
    POINT                  screen = client;
    BOOL                   mapped = ClientToScreen (m_context.window.GetHwnd(), &screen);
    CassoExplorerWindow  * target = nullptr;



    IGNORE_RETURN_VALUE (mapped, TRUE);

    m_tabDragVisual.Hide();

    if (tornOff && m_context.app.host != nullptr && m_tabDragTarget != nullptr)
    {
        target = m_context.app.host->GetWindowFor (m_tabDragTarget);
    }

    m_tabDragTarget = nullptr;

    if (target != nullptr)
    {
        target->GetTabManager().AcceptTab (m_context.browser.GetBrowserModel().GetTab ((size_t) index));
        CloseTabAt ((size_t) index);
    }
    else if (tornOff)
    {
        TearOffTab (index, screen);
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::CancelTabDrag
//
//  The window the tab was over closes its gap too. The strip has no press
//  left, so the release that follows does nothing.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::CancelTabDrag()
{
    m_tabs->CancelDrag();
    m_tabDragVisual.Hide();
    SetTabDragTarget (nullptr, POINT {});
    m_context.window.ArmTick();
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::ShowTabDragVisual
//
//  The card is the tab as the strip draws the selected one, filled with the
//  row the selected tab joins. The Windows themes' row is a translucent wash
//  over Mica, and the card has no Mica behind it, so the wash is laid over
//  the theme's opaque background instead.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::ShowTabDragVisual (int index, POINT screen)
{
    HRESULT   hr   = S_OK;
    RECT      tab  = m_tabs->GetTabScreenRect (index);
    POINT     grab = m_tabs->GetDragGrab();
    uint32_t  text = m_context.theme->Foreground();
    uint32_t  wash = m_context.theme->navStrip;
    uint32_t  fill = DxuiColor::Mix (m_context.theme->Background() | 0xFF000000u, wash | 0xFF000000u, (float) (wash >> 24) / 255.0f);



    hr = m_tabDragVisual.Show (*m_context.window.GetPopupHost(),
                               SIZE { tab.right - tab.left, tab.bottom - tab.top },
                               POINT { screen.x - grab.x, screen.y - grab.y },
                               fill,
                               [this, index, text] (IDxuiPainter &, IDxuiTextRenderer & renderer, float width, float height)
                               {
                                   m_tabs->PaintFloatingTab (renderer, index, width, height, text);
                               });
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::FindTabStripAt
//
//  Another window of the app under the point, with the point over its tab
//  strip, or null. WindowFromPoint returns the card that moves with the
//  pointer, so when it does, the window under the card is found by walking
//  the z-order below it: the first one visible, not cloaked and not
//  click-through whose rectangle has the point.
//
////////////////////////////////////////////////////////////////////////////////

CassoExplorerWindow * ExplorerTabManager::FindTabStripAt (POINT screen) const
{
    HWND                   under  = WindowFromPoint (screen);
    HWND                   root   = (under != nullptr) ? GetAncestor (under, GA_ROOT) : nullptr;
    HWND                   card   = m_tabDragVisual.GetHwnd();
    CassoExplorerWindow  * window = nullptr;



    if (root != nullptr && root == card)
    {
        root = FindWindowBelow (card, screen);
    }

    if (root != nullptr && root != m_context.window.GetHwnd() && m_context.app.host != nullptr)
    {
        window = m_context.app.host->GetWindowFor (root);
    }

    return (window != nullptr && window->GetTabManager().IsOverTabStrip (screen)) ? window : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::FindWindowBelow
//
//  The first top-level window below `above` in the z-order that is visible,
//  not cloaked (a window on another virtual desktop, or a suspended app's),
//  not click-through, and whose rectangle has the point; or null.
//
////////////////////////////////////////////////////////////////////////////////

HWND ExplorerTabManager::FindWindowBelow (HWND above, POINT screen)
{
    HWND     next    = GetWindow (above, GW_HWNDNEXT);
    HWND     found   = nullptr;
    RECT     rect    = {};
    DWORD    cloaked = 0;
    HRESULT  hr      = S_OK;
    bool     passes  = false;



    for (; next != nullptr && found == nullptr; next = GetWindow (next, GW_HWNDNEXT))
    {
        cloaked = 0;
        hr      = DwmGetWindowAttribute (next, DWMWA_CLOAKED, &cloaked, sizeof (cloaked));
        passes  = !IsWindowVisible (next) || IsIconic (next) || (SUCCEEDED (hr) && cloaked != 0)
               || (GetWindowLongW (next, GWL_EXSTYLE) & WS_EX_TRANSPARENT) != 0;

        if (!passes && GetWindowRect (next, &rect) && PtInRect (&rect, screen))
        {
            found = next;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::SetTabDragTarget
//
//  The window the tab was over hears that it left; the one it is over hears
//  where it is, on every move. A window is stored by its handle and found
//  again each time, so one closed during the drag is passed over.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::SetTabDragTarget (CassoExplorerWindow * target, POINT screen)
{
    HWND                   hwnd     = (target != nullptr) ? target->GetHwnd() : nullptr;
    CassoExplorerWindow  * previous = nullptr;



    if (m_tabDragTarget != nullptr && m_tabDragTarget != hwnd && m_context.app.host != nullptr)
    {
        previous = m_context.app.host->GetWindowFor (m_tabDragTarget);
    }

    if (previous != nullptr)
    {
        previous->GetTabManager().HandleTabHover (false, screen);
    }

    m_tabDragTarget = hwnd;

    if (target != nullptr)
    {
        target->GetTabManager().HandleTabHover (true, screen);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::GetTearOffRect
//
//  A torn-off tab's window is as big as this one, placed so the tab sits
//  where it was let go: its first tab under the card, which is under the
//  pointer where the drag took it.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerTabManager::GetTearOffRect (POINT screen) const
{
    WINDOWPLACEMENT  place  = { sizeof (place) };
    RECT             window = {};
    RECT             strip  = m_tabs->GetBounds();
    POINT            client = {};
    POINT            grab   = m_tabs->GetDragGrab();
    int              width  = 0;
    int              height = 0;
    int              left   = 0;
    int              top    = 0;



    if (!GetWindowRect (m_context.window.GetHwnd(), &window) || !ClientToScreen (m_context.window.GetHwnd(), &client))
    {
        return RECT {};
    }

    width  = window.right  - window.left;
    height = window.bottom - window.top;

    //  A maximized window's new one takes the size it would restore to.
    if (GetWindowPlacement (m_context.window.GetHwnd(), &place) && IsZoomed (m_context.window.GetHwnd()))
    {
        width  = place.rcNormalPosition.right  - place.rcNormalPosition.left;
        height = place.rcNormalPosition.bottom - place.rcNormalPosition.top;
    }

    left = screen.x - grab.x - (strip.left + (int) std::lround (m_context.scaler.ToPxf (ExplorerMetrics::kTabLeadDip))) - (client.x - window.left);
    top  = screen.y - grab.y - (strip.top  + m_context.scaler.ToPx (ExplorerMetrics::kTabTopDip))                       - (client.y - window.top);

    return RECT { left, top, left + width, top + height };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::TearOffTab
//
//  Released away from every strip, the tab opens a window of its own. A
//  window's only tab takes the window with it instead.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::TearOffTab (int index, POINT screen)
{
    RECT                        rect    = GetTearOffRect (screen);
    BOOL                        moved   = FALSE;
    CassoExplorerWindowRequest  request;
    CassoExplorerWindow       * opened  = nullptr;



    if (rect.right <= rect.left || index < 0 || index >= (int) m_context.browser.GetBrowserModel().GetTabCount())
    {
        return;
    }

    if (m_context.browser.GetBrowserModel().GetTabCount() == 1)
    {
        if (IsZoomed (m_context.window.GetHwnd()))
        {
            moved = ShowWindow (m_context.window.GetHwnd(), SW_RESTORE);
            IGNORE_RETURN_VALUE (moved, TRUE);
        }

        moved = SetWindowPos (m_context.window.GetHwnd(), nullptr, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, SWP_NOZORDER | SWP_NOACTIVATE);
        IGNORE_RETURN_VALUE (moved, TRUE);
        m_context.window.SaveSession();
        return;
    }

    if (m_context.app.host == nullptr)
    {
        return;
    }

    request.tabs.push_back (m_context.browser.GetBrowserModel().GetTab ((size_t) index));
    request.screenRect    = rect;
    request.hasScreenRect = true;

    opened = m_context.app.host->OpenWindow (std::move (request));

    if (opened == nullptr)
    {
        m_context.window.ShowMessage (L"A new window could not be opened.", MB_ICONERROR);
        return;
    }

    CloseTabAt ((size_t) index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::CloseTabAt
//
//  A window left with no tabs closes. Its last tab stays in it until then,
//  since a window always has a location open.
//
//  A tab closed by its button, its menu or Ctrl+W, or moved to another
//  window. The last tab closes the window, as File Explorer's does.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::CloseTabAt (size_t index)
{
    if (m_context.browser.GetBrowserModel().GetTabCount() <= 1)
    {
        PostMessageW (m_context.window.GetHwnd(), WM_CLOSE, 0, 0);
        return;
    }

    if (m_context.browser.GetNavigator().CloseTab (index))
    {
        m_context.listPane.FillList();
        m_context.window.SaveSession();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::IsOverTabStrip
//
//  A tab dragged from another window of the app: whether the point is
//  over this window's tab strip, the gap it opens while it is, and the
//  tab arriving on the drop, at the gap.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerTabManager::IsOverTabStrip (POINT screen) const
{
    RECT   strip  = m_tabs->GetBounds();
    POINT  origin = {};



    if (m_context.window.GetHwnd() == nullptr || IsIconic (m_context.window.GetHwnd()) || !ClientToScreen (m_context.window.GetHwnd(), &origin))
    {
        return false;
    }

    OffsetRect (&strip, origin.x, origin.y);

    return PtInRect (&strip, screen) != FALSE;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::HandleTabHover
//
//  A tab from another window over this strip opens a gap as wide as this
//  window's own tabs, centered on the pointer.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::HandleTabHover (bool over, POINT screen)
{
    POINT  point  = screen;
    int    width  = m_context.scaler.ToPx (kTabWidthDip);
    BOOL   mapped = FALSE;



    if (!m_tabs->GetTabs().empty())
    {
        const RECT &  first = m_tabs->GetTabs().front().rect;

        width = first.right - first.left;
    }

    if (over)
    {
        mapped = ScreenToClient (m_context.window.GetHwnd(), &point);
        IGNORE_RETURN_VALUE (mapped, TRUE);

        m_tabs->SetIncomingDrag (point.x, width);
    }
    else
    {
        m_tabs->ClearIncomingDrag();
    }

    m_context.window.ArmTick();
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTabManager::AcceptTab
//
//  The tab goes in at the gap, or at the end with none, and the window comes
//  forward with it selected, as File Explorer's does.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerTabManager::AcceptTab (BrowserModel::Tab tab)
{
    int  index = m_tabs->GetIncomingIndex();



    m_tabs->ClearIncomingDrag();

    if (index < 0)
    {
        index = (int) m_context.browser.GetBrowserModel().GetTabCount();
    }

    m_context.browser.GetNavigator().InsertTab ((size_t) index, std::move (tab));
    m_context.browser.GetLoader().LeaveMissingLocation();
    m_context.listPane.FillList();
    CassoExplorerShell::FrontWindow (m_context.window.GetHwnd());
    m_context.window.SaveSession();
}
