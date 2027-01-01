#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerWalkthroughs.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/BrowserModel.h"
#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "CassoExplorer/Model/SearchQuery.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/Window/Managers/CassoLinkDriveManager.h"
#include "CassoExplorer/Window/Managers/CassoLinkManager.h"
#include "CassoExplorer/Window/Managers/ExplorerFolderSync.h"
#include "CassoExplorer/Window/Managers/ExplorerLayout.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Window/Managers/ExplorerTabManager.h"
#include "CassoExplorer/Window/Managers/ExplorerTips.h"
#include "CassoExplorer/Window/Panes/ExplorerAddressBar.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Window/Panes/ExplorerToolbars.h"
#include "CassoExplorer/Window/Panes/ExplorerTreePane.h"
#include "resource.h"





static constexpr const wchar_t *  s_kpszSampleDisk    = L"Disk Inspector Sampler.woz";
static constexpr const wchar_t *  s_kpszSampleLink    = L"Example computer";
static constexpr const wchar_t *  s_kpszSampleFileDisk = L"DOS 3.3 Sampler.dsk";
static constexpr const wchar_t *  s_kpszSampleFile    = L"HELLO";
static constexpr float            s_kMenuOutlineGapDip = 6.0f;

//  The demonstration's pacing: a move, the press of a click, the pause
//  after it, and how long a target may take to come on screen.
static constexpr int64_t          s_kMoveMs            = 550;
static constexpr int64_t          s_kPressMs           = 180;
static constexpr int64_t          s_kSettleMs          = 450;
static constexpr int64_t          s_kTargetWaitMs      = 3000;

//  The drawn pointer's outline in DIPs, its tip at the origin.
static constexpr DxuiPointF       s_kArrow[]           = { { 0, 0 }, { 0, 17 }, { 4, 13 }, { 7, 20 }, { 9.5f, 19 }, { 6.5f, 12 }, { 12, 12 } };





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::ExplorerWalkthroughs
//
////////////////////////////////////////////////////////////////////////////////

ExplorerWalkthroughs::ExplorerWalkthroughs (ExplorerContext & context)
    : m_context (context)
{
    m_walkthrough.SetAreaSource ([this] (int area) { return GetAreaRect (area); });
    m_walkthrough.SetOnClosed   ([this] (bool)     { OnClosed(); });
    m_walkthrough.SetOnLater    ([this] ()         { OnLater();  });
    m_walkthrough.SetTipSource  ([this] (int area) { return GetTipRect (area); });
    m_walkthrough.SetOnStep     ([this] (int area) { OnStep (area); });

    m_stepMenu.SetGrabsCapture     (false);
    m_stepMenu.SetRevealSuppressed (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::OnWindowShown
//
//  The general walkthrough, the first time a window is shown.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::OnWindowShown()
{
    NoteReached (ExplorerTopic::General);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::NoteReached
//
//  A topic's walkthrough opens the first time the user reaches its feature,
//  except in a picker. Only the general walkthrough opens with walkthroughs turned
//  off. A topic waits in the queue while another is open, while the window
//  is not in front, and until the general walkthrough has opened. A topic put
//  off with Show later doesn't open by itself again in this window.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::NoteReached (ExplorerTopic topic)
{
    if (m_context.IsPicker() || IsSeen (topic) || IsQueued (topic) || !IsAllowed (topic) || m_later.contains (topic))
    {
        return;
    }

    //  A place the walkthrough itself navigated to doesn't count as reached.
    if (IsOpen() && (m_topic == topic || !m_stepPath.empty() || !m_demo.empty()))
    {
        return;
    }

    m_queue.push_back (topic);
    OpenQueued();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::HandleLocationChanged
//
//  The topic of the list's location, if it has one: search results,
//  CassoLink or an Apple's drive, a storage card, or the inside of a disk
//  image or archive.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::HandleLocationChanged()
{
    const Location  & location = m_context.browser.GetLocation();
    std::wstring      address  = BrowserModel::FormatAddress (location);



    //  Where a walkthrough's demonstration left the window isn't reached
    //  until the user goes somewhere else.
    if (address == m_demoLeftAt)
    {
        return;
    }

    m_demoLeftAt.clear();

    if (SearchQuery::IsId (location.path))
    {
        NoteReached (ExplorerTopic::Search);
    }
    else if (m_context.browser.IsAppleDriveLocation() || m_context.linkDrives.IsOnLinkedMachine() || location.path.starts_with (TreeModel::kCassoLinkRootId))
    {
        NoteReached (ExplorerTopic::CassoLink);
    }
    else if (location.kind == Location::Kind::Partition || m_context.browser.IsPartitionListLocation())
    {
        NoteReached (ExplorerTopic::StorageCards);
    }
    else if (m_context.browser.IsImageLocation() || !m_context.browser.GetArchives().GetExtractTarget().empty())
    {
        NoteReached (ExplorerTopic::DiskImage);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::OpenQueued
//
//  The first queued topic that can open, once no walkthrough is open and the
//  window is in front. A topic seen, turned off, or put off in the meantime
//  is dropped, and any other topic stays queued until the general walkthrough
//  is seen or put off.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::OpenQueued()
{
    auto  entry = m_queue.begin();



    if (IsOpen() || !m_context.window.IsInFront())
    {
        return;
    }

    while (entry != m_queue.end())
    {
        ExplorerTopic  topic = *entry;

        if (IsSeen (topic) || !IsAllowed (topic) || m_later.contains (topic))
        {
            entry = m_queue.erase (entry);
        }
        else if (topic != ExplorerTopic::General && !IsSeen (ExplorerTopic::General) && !m_later.contains (ExplorerTopic::General))
        {
            ++entry;
        }
        else
        {
            m_queue.erase (entry);
            Start (topic, topic == ExplorerTopic::General);
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::GetAppIcon
//
//  Casso Explorer's icon, large, for the welcome card; null where the
//  module has no icon, as in a unit test.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DxuiIconImage> ExplorerWalkthroughs::GetAppIcon() const
{
    HRESULT                         hr     = S_OK;
    int                             sizePx = static_cast<int> (m_context.scaler.ToPxf (96.0f));
    HICON                           icon   = (HICON) LoadImageW (GetModuleHandleW (nullptr), MAKEINTRESOURCEW (IDI_CASSO_EXPLORER), IMAGE_ICON, sizePx, sizePx, LR_DEFAULTCOLOR);
    std::shared_ptr<DxuiIconImage>  image;



    if (icon != nullptr)
    {
        image = std::make_shared<DxuiIconImage>();
        hr    = DxuiIconImage::FromHicon (icon, sizePx, *image);
        DestroyIcon (icon);

        if (FAILED (hr))
        {
            image.reset();
        }
    }

    return image;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::Start
//
//  A topic's walkthrough from its first step, after the welcome card if
//  withIntro is set. An open one is replaced, and its topic is seen. Drive
//  Test's opens in the drive test window when there is one.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::Start (ExplorerTopic topic, bool withIntro)
{
    std::vector<DxuiWalkthroughStep>  steps = ExplorerWalkthroughTopics::BuildSteps (topic);



    if (topic == ExplorerTopic::DriveTest && m_context.cassoLinkManager.TryStartDriveTestTour())
    {
        return;
    }

    if (withIntro)
    {
        steps.insert (steps.begin(), ExplorerWalkthroughTopics::BuildIntro());
        steps.front().icon = GetAppIcon();
    }

    if (IsOpen())
    {
        MarkSeen();
    }

    m_topic     = topic;
    m_hasIntro  = withIntro;
    m_isOnIntro = withIntro;
    m_walkthrough.Open (std::move (steps));
    m_context.tips.HideImmediate();
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::OnWindowClosing
//
//  An open walkthrough's topic is seen when its window closes, before the
//  window saves the session.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::OnWindowClosing()
{
    if (IsOpen())
    {
        m_context.prefs.walkthroughsSeen.insert (ExplorerWalkthroughTopics::GetTopic (m_topic).key);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::ResetTopics
//
//  Every topic but the general one unseen, so each opens again the next time
//  the user reaches its feature.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::ResetTopics()
{
    std::string  general = ExplorerWalkthroughTopics::GetTopic (ExplorerTopic::General).key;
    bool         isSeen  = IsSeen (ExplorerTopic::General);



    m_context.prefs.walkthroughsSeen.clear();

    if (isSeen)
    {
        m_context.prefs.walkthroughsSeen.insert (general);
    }

    m_context.window.SaveSession();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::IsSeen
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWalkthroughs::IsSeen (ExplorerTopic topic) const
{
    return m_context.prefs.walkthroughsSeen.contains (ExplorerWalkthroughTopics::GetTopic (topic).key);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::IsAllowed
//
//  Whether a topic opens by itself: none with WalkthroughOptOut set.
//  Otherwise the general one always, the others with walkthroughs turned on.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWalkthroughs::IsAllowed (ExplorerTopic topic) const
{
    return !m_context.app.walkthroughsOff && (topic == ExplorerTopic::General || m_context.prefs.autoWalkthroughs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::IsQueued
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWalkthroughs::IsQueued (ExplorerTopic topic) const
{
    return std::ranges::find (m_queue, topic) != m_queue.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::GetAreaRect
//
//  The rectangle of a step's area, an ExplorerArea, in the window's pixels.
//  A node not in view outlines the whole navigation pane, and a hidden
//  preview pane outlines the Preview button that turns it on.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerWalkthroughs::GetAreaRect (int area) const
{
    RECT  rect = {};



    switch (static_cast<ExplorerArea> (area))
    {
        case ExplorerArea::Tabs:           rect = m_context.layout.GetTabBand().GetBounds();                    break;
        case ExplorerArea::AddressBar:     rect = m_context.addressBar.GetAddressBounds();                      break;
        case ExplorerArea::Search:         rect = m_context.addressBar.GetSearchBounds();                       break;
        case ExplorerArea::CassoNode:      rect = m_context.treePane.GetNodeBlockRect (TreeModel::kCassoRootId);     break;
        case ExplorerArea::CassoLinkNode:  rect = m_context.treePane.GetNodeBlockRect (std::wstring (TreeModel::kLinkCopyTag) + TreeModel::kCassoLinkRootId); break;
        case ExplorerArea::DriveTestNode:  rect = m_context.treePane.GetNodeBlockRect (std::wstring (TreeModel::kLinkCopyTag) + TreeModel::kDriveTestId); break;
        case ExplorerArea::LinkDrives:     rect = GetSampleLinkRect();                                          break;
        case ExplorerArea::NavigationPane: rect = m_context.treePane.GetBounds();                               break;
        case ExplorerArea::PreviewFile:
        case ExplorerArea::PreviewPane:    rect = m_context.preview.GetRect();                                  break;
        case ExplorerArea::StatusBar:      rect = m_context.layout.GetStatusBand().GetBounds();                 break;
        case ExplorerArea::FolderMenu:
        case ExplorerArea::DiskMenu:       rect = m_stepMenu.IsVisible() ? m_stepMenu.GetRect() : m_context.listPane.GetListView()->GetBounds(); break;
        case ExplorerArea::InspectorPreview: rect = GetInspectorPreviewRect();                                 break;
        case ExplorerArea::None:                                                                                break;
    }

    //  The CassoLink node at the top of the pane has a tagged id. Without the
    //  shell's roots, it is also listed after This PC, untagged.
    if (area == static_cast<int> (ExplorerArea::CassoLinkNode) && IsRectEmpty (&rect))
    {
        rect = m_context.treePane.GetNodeBlockRect (TreeModel::kCassoLinkRootId);
    }

    if (area == static_cast<int> (ExplorerArea::DriveTestNode) && IsRectEmpty (&rect))
    {
        rect = m_context.treePane.GetNodeBlockRect (TreeModel::kDriveTestId);
    }

    if ((area == static_cast<int> (ExplorerArea::CassoNode) || area == static_cast<int> (ExplorerArea::CassoLinkNode) || area == static_cast<int> (ExplorerArea::DriveTestNode)) && IsRectEmpty (&rect))
    {
        rect = m_context.treePane.GetBounds();
    }

    //  The menu is painted after the walkthrough, so the outline goes just
    //  outside it, clear of its border.
    if ((area == static_cast<int> (ExplorerArea::FolderMenu) || area == static_cast<int> (ExplorerArea::DiskMenu)) && m_stepMenu.IsVisible())
    {
        int  margin = static_cast<int> (m_context.scaler.ToPxf (s_kMenuOutlineGapDip));

        InflateRect (&rect, margin, margin);
    }

    if ((area == static_cast<int> (ExplorerArea::PreviewPane) || area == static_cast<int> (ExplorerArea::PreviewFile)) && (!m_context.preview.IsShown() || IsRectEmpty (&rect)))
    {
        rect = {};

        if (m_context.toolbars.IsCreated())
        {
            (void) m_context.toolbars.GetCommandBar().TryGetEntryRect (CassoExplorerCommands::kTogglePreview, rect);
        }
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::GetTipRect
//
//  What the card's tail points at inside a step's area: the first tab for
//  the tab strip, the step's command in a menu, else the whole area.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerWalkthroughs::GetTipRect (int area) const
{
    RECT                         rect   = {};
    const wchar_t              * prefix = nullptr;
    const auto                 & rows   = m_stepMenu.GetRows();



    if (area == static_cast<int> (ExplorerArea::Tabs))
    {
        rect = m_context.tabManager.GetTabRect (0);
    }
    else if (area == static_cast<int> (ExplorerArea::DiskMenu))
    {
        prefix = L"Open in Casso";
    }
    else if (area == static_cast<int> (ExplorerArea::FolderMenu))
    {
        prefix = L"Find duplicates";
    }

    if (prefix != nullptr && m_stepMenu.IsVisible())
    {
        for (int i = 0; i < (int) rows.size(); i++)
        {
            std::wstring  label = (rows[(size_t) i].command != nullptr) ? rows[(size_t) i].command->label : std::wstring();

            std::erase (label, L'&');

            if (label.starts_with (prefix))
            {
                rect = m_stepMenu.GetRowRect (i);
                break;
            }
        }
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::Paint
//
//  Over the rest of the window, which is painted first. A step's menu is
//  drawn last, in the undimmed area.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    m_theme = &theme;

    m_context.preview.GetShell().SetCovered (m_walkthrough.IsOpen());

    //  The card waits for the menu, so it appears once, beside its row.
    m_walkthrough.SetCardHidden (!m_demo.empty() && (IsDiskStep() || !m_isMenuBuilt));
    m_walkthrough.SetBusy       (!m_demo.empty());

    //  A menu built ahead of its right-click has no outline until it opens.
    m_walkthrough.SetOutlineHidden (m_stepMenu.IsVisible() && !m_isMenuShown && !m_demo.empty());

    m_walkthrough.Paint (painter, text, theme, m_context.scaler, m_context.window.GetChildPanel().GetBounds());

    if (m_walkthrough.IsOpen() && m_stepMenu.IsVisible() && (m_isMenuShown || m_demo.empty()))
    {
        m_stepMenu.Paint (painter, text, theme);
    }

    if (m_walkthrough.IsOpen() && m_isPointerShown)
    {
        PaintPointer (text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::HandleMouse
//
//  Every event while a walkthrough is open, which repaints for the buttons'
//  hover and presses.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWalkthroughs::HandleMouse (const DxuiMouseEvent & ev)
{
    //  Input is ignored while a demonstration runs.
    bool  isHandled = !m_demo.empty() || m_walkthrough.OnMouse (ev);



    if (isHandled)
    {
        m_context.window.Invalidate();
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::HandleKey
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWalkthroughs::HandleKey (const DxuiKeyEvent & ev)
{
    bool  isDemo    = m_walkthrough.IsOpen() && !m_demo.empty();
    bool  isHandled = false;



    //  ESC during a demonstration stops it and closes the walkthrough.
    if (isDemo && ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_ESCAPE)
    {
        m_walkthrough.Close();
        isHandled = true;
    }
    else
    {
        isHandled = isDemo || m_walkthrough.OnKey (ev);
    }



    if (isHandled)
    {
        m_context.window.Invalidate();
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::OnClosed
//
//  A closed walkthrough's topic is seen, whether or not it was read to the
//  end, and the next queued topic opens.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::OnClosed()
{
    NoteDemoLeftAt();
    EndDemo (true);
    ShowSampleLink (false);
    MarkSeen();

    //  No thanks on the welcome card turns off every walkthrough that would
    //  open by itself.
    if (m_isOnIntro)
    {
        m_isOnIntro                      = false;
        m_context.prefs.autoWalkthroughs = false;
        m_context.prefs.walkthroughsSeen.insert (ExplorerWalkthroughTopics::GetTopic (ExplorerTopic::General).key);
        m_queue.clear();
    }

    //  The general tour moves around the window; afterward it's left on
    //  the Casso folder, with nothing selected and the preview pane closed.
    if (m_topic == ExplorerTopic::General)
    {
        m_context.browser.GetNavigator().NavigateToLocation (Location::MakeRoot (TreeModel::kCassoRootId));
        m_context.browser.GetSelection().SetSelectedRows ({});

        if (m_context.prefs.previewVisible)
        {
            m_context.prefs.previewVisible = false;
            m_context.preview.SetPinned (false);
            m_context.layout.RecomputeLayout();
        }
    }

    m_context.window.Invalidate();

    OpenQueued();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::NoteDemoLeftAt
//
//  A walkthrough that moved the window around leaves it where it is when it
//  closes.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::NoteDemoLeftAt()
{
    if (m_hasDemoed)
    {
        m_demoLeftAt = BrowserModel::FormatAddress (m_context.browser.GetLocation());
        m_hasDemoed  = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::OnLater
//
//  Show later: the topic stays unseen in the prefs, so it opens again in
//  the next window, and the next queued topic opens.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::OnLater()
{
    NoteDemoLeftAt();
    EndDemo (true);
    ShowSampleLink (false);
    m_later.insert (m_topic);
    m_context.window.Invalidate();

    OpenQueued();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::OnStep
//
//  A step about a folder's or a disk's right-click menu, or about the Disk
//  Inspector, starts a demonstration that goes to the sample disks. Any
//  step's menu and demonstration from the step before end.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::OnStep (int area)
{
    const std::wstring  & samples = m_context.browser.GetTreeModel().GetSampleDisksFolder();



    if (m_walkthrough.IsOpen())
    {
        m_isOnIntro = m_hasIntro && m_walkthrough.GetStep() == 0;
    }

    m_stepMenu.Hide();
    m_isMenuBuilt  = false;
    m_isMenuWanted = false;
    m_isMenuShown  = false;
    m_stepArea     = (area == DxuiWalkthroughStep::kNoArea) ? ExplorerArea::None : static_cast<ExplorerArea> (area);
    m_stepPath.clear();
    EndDemo (true);
    ShowSampleLink (m_stepArea == ExplorerArea::LinkDrives);

    if (m_stepArea == ExplorerArea::CassoNode || m_stepArea == ExplorerArea::CassoLinkNode || m_stepArea == ExplorerArea::DriveTestNode || m_stepArea == ExplorerArea::LinkDrives)
    {
        ScrollNodeIntoView();
    }

    if (!samples.empty() && m_stepArea == ExplorerArea::FolderMenu)
    {
        m_stepPath = samples;
    }
    else if (!samples.empty() && (m_stepArea == ExplorerArea::DiskMenu || m_stepArea == ExplorerArea::InspectorPreview || m_stepArea == ExplorerArea::PreviewPane))
    {
        m_stepPath = (std::filesystem::path (samples) / s_kpszSampleDisk).wstring();
    }
    else if (!samples.empty() && m_stepArea == ExplorerArea::PreviewFile)
    {
        m_stepPath = (std::filesystem::path (samples) / s_kpszSampleFileDisk).wstring();
    }

    if (IsDiskStep() && !m_context.preview.IsShown())
    {
        m_context.prefs.previewVisible = true;
        m_context.preview.SetPinned (true);
        m_context.preview.FillPreview();
        m_context.layout.RecomputeLayout();
    }

    if (!m_stepPath.empty())
    {
        BuildDemo();
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::ShowSampleLink
//
//  The drives card shows a connected Apple's drives under CassoLink. With no
//  connected Apple listing drives, an example one is listed for the card and
//  taken away after it.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::ShowSampleLink (bool show)
{
    TreeModel                   & tree   = m_context.browser.GetTreeModel();
    LinkTreeEntry                 sample;
    const LinkTreeEntry         * shown  = nullptr;



    if (show)
    {
        for (const LinkTreeEntry & link : tree.GetLinks())
        {
            if (shown == nullptr && link.replying && !link.drives.empty())
            {
                shown = &link;
            }
        }

        if (shown == nullptr && !m_isSampleLinkShown)
        {
            sample.name     = s_kpszSampleLink;
            sample.model    = L"Apple //e";
            sample.replying = true;
            sample.drives   = { { .slot = 6, .drive = 1, .volume = L"GAMES" },
                                { .slot = 6, .drive = 2, .volume = L"UTILITIES" },
                                { .slot = 5, .drive = 1, .empty = true } };

            tree.SetSampleLinks ({ sample });
            m_isSampleLinkShown = true;
        }

        m_sampleLinkId = TreeModel::MakeLinkId ((shown != nullptr) ? shown->name : std::wstring (s_kpszSampleLink));
        m_context.treePane.RefreshTree();

        for (const std::wstring & tag : { std::wstring (TreeModel::kLinkCopyTag), std::wstring() })
        {
            m_context.treePane.ExpandNode (tag + TreeModel::kCassoLinkRootId);
            m_context.treePane.ExpandNode (tag + m_sampleLinkId);
        }
    }
    else if (m_isSampleLinkShown)
    {
        tree.SetSampleLinks ({});
        m_isSampleLinkShown = false;
        m_context.treePane.RefreshTree();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::GetSampleLinkRect
//
//  The connected Apple's node and its drives, under the CassoLink node at
//  the top of the pane or, without it, the one after This PC.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerWalkthroughs::GetSampleLinkRect() const
{
    RECT  rect = m_context.treePane.GetNodeBlockRect (std::wstring (TreeModel::kLinkCopyTag) + m_sampleLinkId);



    if (IsRectEmpty (&rect))
    {
        rect = m_context.treePane.GetNodeBlockRect (m_sampleLinkId);
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::IsDiskStep
//
//  A step about the preview pane or the Disk Inspector, which shows a disk
//  selected in the list rather than a menu.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWalkthroughs::IsDiskStep() const
{
    return m_stepArea == ExplorerArea::InspectorPreview || m_stepArea == ExplorerArea::PreviewPane || m_stepArea == ExplorerArea::PreviewFile;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::ScrollNodeIntoView
//
//  A step about the Casso or CassoLink node scrolls the tree to put the node
//  at the top when an earlier step's navigation scrolled it out of view.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::ScrollNodeIntoView()
{
    std::wstring  untagged = (m_stepArea == ExplorerArea::DriveTestNode) ? TreeModel::kDriveTestId : TreeModel::kCassoLinkRootId;
    std::wstring  id       = (m_stepArea == ExplorerArea::CassoNode) ? std::wstring (TreeModel::kCassoRootId) : TreeModel::kLinkCopyTag + untagged;
    int           row      = -1;
    RECT          rect     = {};



    if (m_stepArea == ExplorerArea::DriveTestNode)
    {
        m_context.treePane.ExpandNode (std::wstring (TreeModel::kLinkCopyTag) + TreeModel::kCassoLinkRootId);
        m_context.treePane.ExpandNode (TreeModel::kCassoLinkRootId);
    }

    row = m_context.treePane.GetNodeRow (id);

    if (row < 0 && (m_stepArea == ExplorerArea::CassoLinkNode || m_stepArea == ExplorerArea::DriveTestNode))
    {
        id  = untagged;
        row = m_context.treePane.GetNodeRow (id);
    }

    rect = m_context.treePane.GetNodeBlockRect (id);

    if (row >= 0 && IsRectEmpty (&rect))
    {
        m_context.treePane.SetTopRow (row);
        m_context.window.Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::FindStepRow
//
//  The list's row for the step's folder or disk, once its folder is listed,
//  else -1.
//
////////////////////////////////////////////////////////////////////////////////

int ExplorerWalkthroughs::FindStepRow() const
{
    const auto      & rows  = m_context.browser.GetRows();
    const Location  & shown = m_context.browser.GetLocation();
    std::wstring      name  = std::filesystem::path (m_stepPath).filename().wstring();
    int               found = -1;



    if (shown.kind != Location::Kind::HostFolder || !ExplorerFolderSync::IsSameFolder (shown.path, std::filesystem::path (m_stepPath).parent_path().wstring()))
    {
        return -1;
    }



    for (size_t i = 0; found < 0 && !m_stepPath.empty() && i < rows.size(); i++)
    {
        if (_wcsicmp (rows[i].name.c_str(), name.c_str()) == 0)
        {
            found = static_cast<int> (i);
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::ShowStepMenu
//
//  The step's row is selected once it is listed. For a step about a
//  right-click menu, the menu the list opens for that row is then drawn
//  where a right-click on the row opens it. The menu doesn't take input; the
//  walkthrough has all of it.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::ShowStepMenu (IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DxuiListView                    * list   = m_context.listPane.GetListView();
    int                               row    = -1;
    RECT                              item   = {};
    RECT                              bounds = {};
    std::vector<DxuiPopupMenuItem>    items;
    int                               x      = 0;
    int                               y      = 0;



    if (!m_isMenuWanted || m_isMenuBuilt || !m_walkthrough.IsOpen() || list == nullptr || m_stepArea == ExplorerArea::None || m_stepPath.empty())
    {
        return;
    }

    row = FindStepRow();

    if (row >= 0 && std::ranges::find (m_context.browser.GetSelectedRows(), row) == m_context.browser.GetSelectedRows().end())
    {
        m_context.browser.GetSelection().SelectRowAt (row);
        m_context.window.Invalidate();
        return;
    }

    if (row < 0 || (!list->GetItemRectPx (row, item) && !list->GetCellTextRectPx (row, 0, item)))
    {
        return;
    }

    bounds = list->GetBounds();
    x      = bounds.left + item.left + (item.right - item.left) / 3;
    y      = bounds.top + (item.top + item.bottom) / 2;

    if (y < bounds.top || y > bounds.bottom)
    {
        list->EnsureVisible (row);
        m_context.window.Invalidate();
        return;
    }

    if (IsDiskStep())
    {
        m_isMenuBuilt = true;
        return;
    }

    m_isMenuBuilt = true;

    m_context.listPane.GetMenus().ShowListContextMenu (x, y, -1, &items);

    m_stepMenu.SetTheme      (&theme);
    m_stepMenu.SetMinWidthPx (0);
    m_stepMenu.Layout        (m_stepMenu.GetBounds(), m_context.scaler);
    m_stepMenu.ShowAt        (x, y, std::move (items), text, m_context.window.GetChildPanel().GetBounds());
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::GetInspectorPreviewRect
//
//  The selected disk's small platter or block map in the preview pane, or
//  the preview pane's area when the pane has neither.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerWalkthroughs::GetInspectorPreviewRect() const
{
    PreviewDiskThumbnail  & thumbnail = m_context.preview.GetThumbnail();
    RECT                    rect      = {};



    if (m_context.preview.IsShown() && FindStepRow() >= 0)
    {
        rect = thumbnail.GetBlockMapRect();

        if (IsRectEmpty (&rect))
        {
            rect = thumbnail.GetPlatterRect();
        }
    }

    if (IsRectEmpty (&rect))
    {
        rect = GetAreaRect (static_cast<int> (ExplorerArea::PreviewPane));
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::MarkSeen
//
//  The open topic seen, and saved.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::MarkSeen()
{
    m_context.prefs.walkthroughsSeen.insert (ExplorerWalkthroughTopics::GetTopic (m_topic).key);
    m_context.window.SaveSession();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::BuildDemo
//
//  The clicks a user makes to reach the step's menu or disk: the Sample
//  disks node, then Up for the folder's menu, then the row, then a
//  right-click on it, and then the menu's command.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::BuildDemo()
{
    const std::wstring  & samples  = m_context.browser.GetTreeModel().GetSampleDisksFolder();
    std::wstring          demos    = std::filesystem::path (samples).parent_path().wstring();
    std::wstring          folder   = std::filesystem::path (m_stepPath).parent_path().wstring();
    std::wstring          name     = std::filesystem::path (m_stepPath).filename().wstring();
    const Location      & shown    = m_context.browser.GetLocation();
    bool                  isHost   = shown.kind == Location::Kind::HostFolder;
    bool                  inFolder = isHost && ExplorerFolderSync::IsSameFolder (shown.path, folder);
    bool                  inDemos  = isHost && ExplorerFolderSync::IsSameFolder (shown.path, demos);
    const wchar_t       * command  = (m_stepArea == ExplorerArea::DiskMenu) ? L"Open in Casso" : L"Find duplicates";
    std::wstring          node     = std::wstring (TreeModel::kAdtProId) + samples;



    if (!inFolder && !(m_stepArea == ExplorerArea::FolderMenu && inDemos))
    {
        if (!(isHost && ExplorerFolderSync::IsSameFolder (shown.path, samples)))
        {
            m_demo.push_back ({ [this, node] (POINT & pt) { return TryGetTreeRowPoint (node, pt); },
                                [this, samples] ()        { NavigateToFolder (samples, std::wstring()); } });
        }

        if (m_stepArea == ExplorerArea::FolderMenu)
        {
            m_demo.push_back ({ [this] (POINT & pt)
                                {
                                    RECT  rect = {};

                                    if (!m_context.toolbars.IsCreated() || !m_context.toolbars.GetNavToolbar().TryGetEntryRect (CassoExplorerCommands::kUp, rect))
                                    {
                                        return false;
                                    }

                                    pt = POINT { (rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2 };
                                    return true;
                                },
                                [this, demos, name] () { NavigateToFolder (demos, name); } });
        }
    }

    m_demo.push_back ({ [this, folder, name] (POINT & pt) { return TryGetListRowPoint (folder, name, pt); },
                        [this, folder, name] ()           { SelectListRow (folder, name); m_isMenuWanted = !IsDiskStep(); } });

    //  A file's preview: the disk is opened, and a file in it selected.
    if (m_stepArea == ExplorerArea::PreviewFile)
    {
        m_demo.push_back ({ [this, folder, name] (POINT & pt) { return TryGetListRowPoint (folder, name, pt); },
                            [this] ()                         { m_context.browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (m_stepPath)); m_context.listPane.FillList(); } });

        m_demo.push_back ({ [this] (POINT & pt) { return TryGetListRowPoint (m_stepPath, s_kpszSampleFile, pt); },
                            [this] ()           { SelectListRow (m_stepPath, s_kpszSampleFile); } });
    }

    if (!IsDiskStep())
    {
        m_demo.push_back ({ [this, folder, name] (POINT & pt) { return TryGetListRowPoint (folder, name, pt); },
                            [this] ()                         { m_isMenuShown = true; m_context.window.Invalidate(); },
                            true });

        m_demo.push_back ({ [this, command] (POINT & pt) { return TryGetMenuRowPoint (command, pt); }, nullptr });
    }

    if (!m_isPointerShown)
    {
        RECT  panel = m_context.window.GetChildPanel().GetBounds();

        m_pointer = POINT { (panel.left + panel.right) / 2, (panel.top + panel.bottom) / 2 };
    }

    m_hasDemoed      = true;
    m_demoAt         = 0;
    m_phase          = DemoPhase::Move;
    m_phaseMs        = -1;
    m_waitMs         = -1;
    m_isPointerShown = true;

    m_context.window.ArmTick();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::EndDemo
//
//  The demonstration stops. Hiding the pointer also moves the hover off
//  whatever it was over.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::EndDemo (bool hidePointer)
{
    m_demo.clear();
    m_demoAt = 0;

    if (hidePointer && m_isPointerShown)
    {
        m_isPointerShown = false;
        SendHover (POINT { -32000, -32000 });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::AdvanceDemo
//
//  On to the next action, or done; the pointer stays where the last one
//  left it.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::AdvanceDemo()
{
    m_demoAt++;
    m_phase   = DemoPhase::Move;
    m_phaseMs = -1;
    m_waitMs  = -1;

    if (m_demoAt >= m_demo.size())
    {
        EndDemo (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::Tick
//
//  Moves the pointer toward the action's target with an ease in and out,
//  presses, runs the click, and pauses before the next action. A target not
//  on screen yet, such as a row of a folder being listed, is waited
//  for, up to a limit, and then passed over.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWalkthroughs::Tick (int64_t nowMs)
{
    POINT      to       = {};
    float      progress = 0.0f;
    float      eased    = 0.0f;



    if (m_demo.empty() || !m_walkthrough.IsOpen())
    {
        return false;
    }

    if (m_phaseMs < 0)
    {
        m_phaseMs = nowMs;
        m_from    = m_pointer;
    }

    //  Built here rather than while painting: the shell's part of the menu
    //  pumps messages, and a paint started inside a paint fails.
    if (m_isMenuWanted && !m_isMenuBuilt && m_theme != nullptr && m_context.window.GetTextRenderer() != nullptr)
    {
        ShowStepMenu (*m_context.window.GetTextRenderer(), *m_theme);
    }

    if (m_demo.empty())
    {
        return true;
    }

    const DemoAction  & action = m_demo[m_demoAt];

    switch (m_phase)
    {
        case DemoPhase::Move:
            if (!action.target (to))
            {
                m_waitMs  = (m_waitMs < 0) ? nowMs : m_waitMs;
                m_phaseMs = nowMs;

                if (nowMs - m_waitMs > s_kTargetWaitMs)
                {
                    AdvanceDemo();
                }

                break;
            }

            m_waitMs  = -1;
            progress  = std::clamp (static_cast<float> (nowMs - m_phaseMs) / s_kMoveMs, 0.0f, 1.0f);
            eased     = progress * progress * (3.0f - 2.0f * progress);
            m_pointer = POINT { m_from.x + static_cast<LONG> ((to.x - m_from.x) * eased), m_from.y + static_cast<LONG> ((to.y - m_from.y) * eased) };

            SendHover (m_pointer);

            if (progress >= 1.0f)
            {
                if (action.click)
                {
                    m_phase   = DemoPhase::Press;
                    m_phaseMs = nowMs;
                }
                else
                {
                    AdvanceDemo();
                }
            }

            break;

        case DemoPhase::Press:
            if (nowMs - m_phaseMs >= s_kPressMs)
            {
                //  The click can pump messages, which can tick again.
                m_phase   = DemoPhase::Settle;
                m_phaseMs = nowMs;
                action.click();
            }

            break;

        case DemoPhase::Settle:
            if (nowMs - m_phaseMs >= s_kSettleMs)
            {
                AdvanceDemo();
            }

            break;
    }

    m_context.window.Invalidate();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::NavigateToFolder
//
//  What a click on a folder's node or on Up does: the folder is listed in
//  the tab, with a row selected once it is listed.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::NavigateToFolder (const std::wstring & folder, const std::wstring & select)
{
    const Location  & shown = m_context.browser.GetLocation();



    if (shown.kind != Location::Kind::HostFolder || !ExplorerFolderSync::IsSameFolder (shown.path, folder))
    {
        m_context.browser.GetNavigator().NavigateToLocation (Location::MakeHostFolder (folder));
        m_context.listPane.FillList();
    }

    if (!select.empty())
    {
        m_context.listPane.SelectWhenListed (folder, { select });
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::SelectListRow
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::SelectListRow (const std::wstring & folder, const std::wstring & name)
{
    int  row = FindListRow (folder, name);



    //  Selected again when the folder is listed again, as it can be just
    //  after it opens.
    if (row >= 0)
    {
        m_context.browser.GetSelection().SelectRowAt (row);
        m_context.listPane.SelectWhenListed (folder, { name });
        m_context.window.Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::FindListRow
//
//  The list's row with a name, once its folder is listed, else -1.
//
////////////////////////////////////////////////////////////////////////////////

int ExplorerWalkthroughs::FindListRow (const std::wstring & folder, const std::wstring & name) const
{
    const auto      & rows  = m_context.browser.GetRows();
    const Location  & shown = m_context.browser.GetLocation();
    int               found = -1;



    //  The folder is a host folder or a disk image's path.
    if (!(shown.kind == Location::Kind::HostFolder && ExplorerFolderSync::IsSameFolder (shown.path, folder))
     && !(shown.kind == Location::Kind::DiskImage && _wcsicmp (shown.path.c_str(), folder.c_str()) == 0))
    {
        return -1;
    }

    for (size_t i = 0; found < 0 && i < rows.size(); i++)
    {
        if (_wcsicmp (rows[i].name.c_str(), name.c_str()) == 0)
        {
            found = static_cast<int> (i);
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::TryGetListRowPoint
//
//  A third of the way along a row's name, where the step's menu opens. A row
//  out of view is scrolled into it first.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWalkthroughs::TryGetListRowPoint (const std::wstring & folder, const std::wstring & name, POINT & outPoint)
{
    DxuiListView  * list   = m_context.listPane.GetListView();
    int             row    = FindListRow (folder, name);
    RECT            item   = {};
    RECT            bounds = {};



    if (list == nullptr || row < 0 || (!list->GetItemRectPx (row, item) && !list->GetCellTextRectPx (row, 0, item)))
    {
        return false;
    }

    bounds   = list->GetBounds();
    outPoint = POINT { bounds.left + item.left + (item.right - item.left) / 3, bounds.top + (item.top + item.bottom) / 2 };

    if (outPoint.y < bounds.top || outPoint.y > bounds.bottom)
    {
        list->EnsureVisible (row);
        m_context.window.Invalidate();
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::TryGetTreeRowPoint
//
//  A third of the way across a node's row, scrolled into view first.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWalkthroughs::TryGetTreeRowPoint (const std::wstring & id, POINT & outPoint)
{
    RECT  rect = m_context.treePane.GetNodeRowRect (id);



    if (IsRectEmpty (&rect))
    {
        return false;
    }

    outPoint = POINT { rect.left + (rect.right - rect.left) / 3, (rect.top + rect.bottom) / 2 };
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::FindMenuRow
//
//  The step menu's row whose command starts with a label, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int ExplorerWalkthroughs::FindMenuRow (const wchar_t * prefix) const
{
    const auto  & rows  = m_stepMenu.GetRows();
    int           found = -1;



    for (int i = 0; found < 0 && m_stepMenu.IsVisible() && i < (int) rows.size(); i++)
    {
        std::wstring  label = (rows[(size_t) i].command != nullptr) ? rows[(size_t) i].command->label : std::wstring();

        std::erase (label, L'&');

        if (label.starts_with (prefix))
        {
            found = i;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::TryGetMenuRowPoint
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWalkthroughs::TryGetMenuRowPoint (const wchar_t * prefix, POINT & outPoint) const
{
    int   row  = FindMenuRow (prefix);
    RECT  rect = {};



    if (row < 0)
    {
        return false;
    }

    rect     = m_stepMenu.GetRowRect (row);
    outPoint = POINT { rect.left + (rect.right - rect.left) / 3, (rect.top + rect.bottom) / 2 };
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::SendHover
//
//  The pointer's position as a move to the window's controls and the step
//  menu, so each draws its hover where the pointer is. The tooltips a hover
//  starts are hidden.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::SendHover (POINT point)
{
    DxuiMouseEvent  ev;



    ev.kind        = DxuiMouseEventKind::Move;
    ev.positionDip = point;

    static_cast<IDxuiControl &> (m_context.window.GetChildPanel()).OnMouse (ev);

    if (m_context.toolbars.IsCreated())
    {
        static_cast<IDxuiControl &> (m_context.toolbars.GetNavToolbar()).OnMouse (ev);
    }

    if (m_stepMenu.IsVisible() && m_isMenuShown)
    {
        m_stepMenu.SetHighlight (m_stepMenu.HitTestRow (point.x, point.y));
    }

    m_context.tips.HideImmediate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::PaintPointer
//
//  An arrow pointer, white with a black edge, its tip at the pointer's
//  position. During a click's press it is drawn smaller, with a ring around
//  the tip.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::PaintPointer (IDxuiTextRenderer & text)
{
    bool        isPressed = !m_demo.empty() && m_phase == DemoPhase::Press;
    float       scale     = m_context.scaler.ToPxf (1.0f) * (isPressed ? 0.85f : 1.0f);
    float       x         = static_cast<float> (m_pointer.x);
    float       y         = static_cast<float> (m_pointer.y);
    DxuiPointF  points[std::size (s_kArrow)];



    for (size_t i = 0; i < std::size (s_kArrow); i++)
    {
        points[i] = DxuiPointF { x + s_kArrow[i].x * scale, y + s_kArrow[i].y * scale };
    }

    if (isPressed)
    {
        float  ring = m_context.scaler.ToPxf (10.0f);

        text.FillEllipse (x, y, ring, ring, 0x50FFFFFF);
    }

    text.FillPolygon (points, std::size (points), 0xFFFFFFFF);

    for (size_t i = 0; i < std::size (points); i++)
    {
        const DxuiPointF  & a = points[i];
        const DxuiPointF  & b = points[(i + 1) % std::size (points)];

        text.DrawLine (a.x, a.y, b.x, b.y, 1.0f, 0xFF000000);
    }
}
