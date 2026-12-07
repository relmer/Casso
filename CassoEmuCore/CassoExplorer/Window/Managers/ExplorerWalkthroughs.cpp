#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerWalkthroughs.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "CassoExplorer/Model/SearchQuery.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/Window/Managers/CassoLinkDriveManager.h"
#include "CassoExplorer/Window/Managers/ExplorerLayout.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Window/Managers/ExplorerTips.h"
#include "CassoExplorer/Window/Panes/ExplorerAddressBar.h"
#include "CassoExplorer/Window/Panes/ExplorerToolbars.h"
#include "CassoExplorer/Window/Panes/ExplorerTreePane.h"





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
//  is not in front, and until the general walkthrough has opened.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::NoteReached (ExplorerTopic topic)
{
    if (m_context.IsPicker() || IsSeen (topic) || IsQueued (topic) || !IsAllowed (topic))
    {
        return;
    }

    if (IsOpen() && m_topic == topic)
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
//  window is in front. A topic seen or turned off in the meantime is
//  dropped, and any other topic stays queued until the general walkthrough
//  is seen.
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

        if (IsSeen (topic) || !IsAllowed (topic))
        {
            entry = m_queue.erase (entry);
        }
        else if (topic != ExplorerTopic::General && !IsSeen (ExplorerTopic::General))
        {
            ++entry;
        }
        else
        {
            m_queue.erase (entry);
            Start (topic);
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs::Start
//
//  A topic's walkthrough from its first step. An open one is replaced, and
//  its topic is seen.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::Start (ExplorerTopic topic)
{
    if (IsOpen())
    {
        MarkSeen();
    }

    m_topic = topic;
    m_walkthrough.Open (ExplorerWalkthroughTopics::BuildSteps (topic));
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
//  Whether a topic opens by itself: the general one always, the others with
//  walkthroughs turned on.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWalkthroughs::IsAllowed (ExplorerTopic topic) const
{
    return topic == ExplorerTopic::General || m_context.prefs.autoWalkthroughs;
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
        case ExplorerArea::NavigationPane: rect = m_context.treePane.GetBounds();                               break;
        case ExplorerArea::PreviewPane:    rect = m_context.preview.GetRect();                                  break;
        case ExplorerArea::StatusBar:      rect = m_context.layout.GetStatusBand().GetBounds();                 break;
        case ExplorerArea::None:                                                                                break;
    }

    //  The CassoLink node at the top of the pane has a tagged id. Without the
    //  shell's roots, it is also listed after This PC, untagged.
    if (area == static_cast<int> (ExplorerArea::CassoLinkNode) && IsRectEmpty (&rect))
    {
        rect = m_context.treePane.GetNodeBlockRect (TreeModel::kCassoLinkRootId);
    }

    if ((area == static_cast<int> (ExplorerArea::CassoNode) || area == static_cast<int> (ExplorerArea::CassoLinkNode)) && IsRectEmpty (&rect))
    {
        rect = m_context.treePane.GetBounds();
    }

    if (area == static_cast<int> (ExplorerArea::PreviewPane) && (!m_context.preview.IsShown() || IsRectEmpty (&rect)))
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
//  ExplorerWalkthroughs::Paint
//
//  Over the rest of the window, which is painted first.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWalkthroughs::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    m_walkthrough.Paint (painter, text, theme, m_context.scaler, m_context.window.GetChildPanel().GetBounds());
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
    bool  isHandled = m_walkthrough.OnMouse (ev);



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
    bool  isHandled = m_walkthrough.OnKey (ev);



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
    MarkSeen();
    m_context.window.Invalidate();

    OpenQueued();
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
