#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/Pascal/PascalViewBuilder.h"
#include "Ui/Debugger/DebuggerCommands.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/DisassemblyCells.h"
#include "Ui/Debugger/FloatingPanes.h"
#include "Ui/Debugger/HeatMapBarCommands.h"
#include "Ui/Debugger/Panes/DisassemblyViews.h"
#include "Ui/Debugger/Panes/HeatMapGrid.h"
#include "Ui/Debugger/Panes/HeatMapPane.h"
#include "Ui/Debugger/Panes/HeatMapView.h"
#include "Ui/Debugger/Panes/HeatRangesPane.h"
#include "Ui/Debugger/Panes/ProfilerPane.h"
#include "Ui/Debugger/Panes/SourceDocumentPanes.h"
#include "Ui/Debugger/Panes/SourcePane.h"
#include "resource.h"





//  The zoom demonstration: partway in, where each cell has its byte's
//  value, and how long each zoom takes.
static constexpr int      s_kDemoHalfCellDip = 18;
static constexpr int64_t  s_kDemoZoomMs      = 1400;

//  How long the byte demonstration waits for the machine to look up the
//  byte's last reader and writer before the tip opens without them, and the
//  room between the tip and the menu.
static constexpr int64_t  s_kByteAccessWaitMs = 600;

//  The byte's tip is up until the card changes; this only bounds it.
static constexpr int      s_kFloatRoomXDip    = 560;    // the widest card, with its gaps
static constexpr int      s_kFloatRoomYDip    = 340;    // the tallest card, with its gaps
static constexpr int      s_kFloatMinDip      = 240;    // the least height a floating pane is cut to
static constexpr int      s_kByteTipMs        = 60 * 60 * 1000;

//  The room between a part of a pane, a list, or a menu and its outline, so
//  the outline clears the part's text and the edges of a list's or a menu's
//  window.
static constexpr int      s_kPartPadXDip      = 4;
static constexpr int      s_kPartPadYDip      = 3;

//  How much of the mnemonics right of the branch arrows the outline takes
//  in, and the half row above and below the arrows' ends.
static constexpr int      s_kArrowMnemonicDip = 32;
static constexpr int      s_kArrowRowDip      = 8;





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetWalkthroughAreaRect
//
//  An area's rectangle in the window: a bar's, a docked pane's group, or the
//  part of the window a floating pane's window covers. A floating bar or a
//  closed pane returns an empty rectangle, so its card is centered with the
//  whole window dimmed (FR-432).
//
////////////////////////////////////////////////////////////////////////////////

RECT DebuggerWindow::GetWalkthroughAreaRect (DebuggerArea area)
{
    RECT          rect   = {};
    RECT          client = {};
    bool          isPart = false;
    std::wstring  pane   = GetWalkthroughPane (area);



    if (area == DebuggerArea::HeatMapSection || area == DebuggerArea::HeatMapBank || area == DebuggerArea::HeatMapRangeSet)
    {
        rect   = GetHeatMapPartRect (area);
        isPart = true;
    }
    else if (area == DebuggerArea::ProfilerPeriod || area == DebuggerArea::ProfilerTimeline || area == DebuggerArea::ProfilerView)
    {
        rect   = GetProfilerPartRect (area);
        isPart = true;
    }
    else if (area == DebuggerArea::DisassemblyTips || area == DebuggerArea::DisassemblyArrows)
    {
        rect   = (area == DebuggerArea::DisassemblyTips) ? GetCodeTipsRect() : GetCodeArrowsRect();
        isPart = true;
    }
    else if (area == DebuggerArea::HeatMapByte)
    {
        rect   = GetHeatMapByteRect();
        isPart = true;
    }
    else if (GetMenuIndexOf (area) >= 0)
    {
        rect   = GetMenuAreaRect (area);
        isPart = true;
    }
    else if (area == DebuggerArea::CommandBar && !m_barHost.IsFloating() && m_commandBar->IsVisible())
    {
        rect = m_commandBar->GetBounds();
    }
    else if (area == DebuggerArea::StepCommands || area == DebuggerArea::ReverseCommands || area == DebuggerArea::ReverseRun || area == DebuggerArea::HistoryStatus)
    {
        rect   = GetCommandPartRect (area);
        isPart = true;
    }
    else if (area == DebuggerArea::StepBy)
    {
        rect   = (m_statusBar != nullptr && m_statusBar->IsVisible()) ? m_statusBar->GetFieldRect (kStatusStep) : rect;
        isPart = true;
    }
    else if (area == DebuggerArea::SourceLine || area == DebuggerArea::SourceHeat)
    {
        rect   = GetSourcePartRect (area);
        isPart = true;
    }
    else if (area == DebuggerArea::Timeline && !m_timelineHost.IsFloating() && m_timelineBar->IsVisible())
    {
        rect = m_timelineBar->GetBounds();
    }
    else if (!pane.empty() && IsPaneShown (pane) && !m_floating->Contains (pane))
    {
        if (!m_dockSite->TryGetPaneGroupRect (pane, rect))
        {
            rect = {};
        }
    }

    //  A pane in a floating window, or a part of one, is the window's
    //  rectangle within this one, so the card goes beside the window.
    if (IsRectEmpty (&rect) && !pane.empty() && m_floating->TryGetScreenRect (pane, rect) && GetClientRect (GetHwnd(), &client))
    {
        MapWindowPoints (nullptr, GetHwnd(), reinterpret_cast<POINT *> (&rect), 2);
        IntersectRect (&rect, &rect, &client);
        isPart = false;
    }

    //  A part that fell back to its whole pane group is outlined without the
    //  room, so the outline stays on the group's edges.
    if (isPart && !IsRectEmpty (&rect) && !IsPaneGroupRect (pane, rect) && GetClientRect (GetHwnd(), &client))
    {
        InflateRect   (&rect, m_scaler.ToPx (s_kPartPadXDip), m_scaler.ToPx (s_kPartPadYDip));
        IntersectRect (&rect, &rect, &client);
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::IsPaneGroupRect
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::IsPaneGroupRect (const std::wstring & pane, const RECT & rect)
{
    RECT  group = {};



    return !pane.empty() && m_dockSite->TryGetPaneGroupRect (pane, group) && EqualRect (&group, &rect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetCommandPartRect
//
//  The status bar's history field, or the command bar's step or reverse
//  buttons, passing over any that are in its overflow menu.
//
////////////////////////////////////////////////////////////////////////////////

RECT DebuggerWindow::GetCommandPartRect (DebuggerArea area)
{
    static constexpr int  s_kStep[]    = { DebuggerCommands::kStepInto, DebuggerCommands::kStepOver, DebuggerCommands::kStepOut };
    static constexpr int  s_kRun[]     = { DebuggerCommands::kReverseContinue };
    static constexpr int  s_kReverse[] = { DebuggerCommands::kStepBackInto, DebuggerCommands::kStepBackOver, DebuggerCommands::kStepBackOut, DebuggerCommands::kReverseContinue };
    std::span<const int>  ids          = s_kReverse;
    RECT                  rect         = {};
    RECT                  button       = {};



    if (area == DebuggerArea::HistoryStatus)
    {
        return (m_statusBar != nullptr && m_statusBar->IsVisible()) ? m_statusBar->GetFieldRect (kStatusHistory) : rect;
    }

    if (m_barHost.IsFloating() || !m_commandBar->IsVisible())
    {
        return rect;
    }

    if (area == DebuggerArea::StepCommands)
    {
        ids = s_kStep;
    }
    else if (area == DebuggerArea::ReverseRun)
    {
        ids = s_kRun;
    }

    for (int id : ids)
    {
        if (m_commandBar->TryGetEntryRect (id, button))
        {
            UnionRect (&rect, &rect, &button);
        }
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetSourcePartRect
//
//  A line of a docked source document, or its toolbar's Show heat button.
//  Where that part isn't drawn, the whole pane group.
//
////////////////////////////////////////////////////////////////////////////////

RECT DebuggerWindow::GetSourcePartRect (DebuggerArea area)
{
    std::wstring          pane     = GetWalkthroughPane (area);
    SourceDocumentPane  & document = m_sources->GetDocument (m_sources->GetActive());
    DxuiToolbar         * bar      = document.GetBar();
    RECT                  rect     = {};
    bool                  isDrawn  = false;



    if (!IsPaneShown (pane) || m_floating->Contains (pane))
    {
        return rect;
    }

    if (area == DebuggerArea::SourceLine)
    {
        isDrawn = document.GetModel().TryGetCardLineRect (rect);
    }
    else
    {
        isDrawn = bar != nullptr && bar->IsVisible() && bar->TryGetEntryRect (SourceDocumentPane::kHeatEntry, rect);
    }

    if (!isDrawn && !m_dockSite->TryGetPaneGroupRect (pane, rect))
    {
        rect = {};
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetHeatMapPartRect
//
//  A part of a docked heat map: the first labeled section in view, or the
//  Bank or range set drop-down on its bar, with the range set list while
//  it is open. Where that part isn't drawn, as with no Bank on a machine
//  without banks, the whole pane group.
//
////////////////////////////////////////////////////////////////////////////////

RECT DebuggerWindow::GetHeatMapPartRect (DebuggerArea area)
{
    HeatMapView  * view = m_heatMapPane->GetView();
    DxuiToolbar  * bar  = m_heatMapPane->GetViewBar();
    RECT           rect = {};
    RECT           list = {};



    if (view == nullptr || !IsPaneShown (DebuggerLayout::kHeatMap) || m_floating->Contains (DebuggerLayout::kHeatMap))
    {
        return rect;
    }

    if (area == DebuggerArea::HeatMapSection)
    {
        rect = view->GetSectionRectInView();
    }
    else if (bar != nullptr && bar->IsVisible())
    {
        if (!bar->TryGetEntryRect ((area == DebuggerArea::HeatMapBank) ? HeatMapBarCommands::kBank : HeatMapBarCommands::kRangeSet, rect))
        {
            rect = {};
        }

        list = bar->GetDropDownRect();

        if (area == DebuggerArea::HeatMapRangeSet && !IsRectEmpty (&rect) && !IsRectEmpty (&list))
        {
            UnionRect (&rect, &rect, &list);
        }
    }

    if (IsRectEmpty (&rect) && !m_dockSite->TryGetPaneGroupRect (DebuggerLayout::kHeatMap, rect))
    {
        rect = {};
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetProfilerPartRect
//
//  A part of a docked profiler: its Show or view drop-down, or its timeline.
//  Where that part isn't drawn, the whole pane group.
//
////////////////////////////////////////////////////////////////////////////////

RECT DebuggerWindow::GetProfilerPartRect (DebuggerArea area)
{
    DxuiToolbar  * bar  = m_profilerPane->GetBars().empty() ? nullptr : m_profilerPane->GetBars().front();
    RECT           rect = {};



    if (!IsPaneShown (DebuggerLayout::kProfiler) || m_floating->Contains (DebuggerLayout::kProfiler))
    {
        return rect;
    }

    if (area == DebuggerArea::ProfilerTimeline)
    {
        rect = m_profilerPane->GetTimelineRect();
    }
    else if (bar != nullptr && bar->IsVisible())
    {
        if (!bar->TryGetEntryRect ((area == DebuggerArea::ProfilerPeriod) ? ProfilerPane::kPeriodCommand : ProfilerPane::kViewCommand, rect))
        {
            rect = {};
        }
    }

    if (IsRectEmpty (&rect) && !m_dockSite->TryGetPaneGroupRect (DebuggerLayout::kProfiler, rect))
    {
        rect = {};
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetCodeTipsRect
//
//  The inputs and results beside the instruction at the PC in the
//  disassembly in front. Where that line is out of view, the whole pane
//  group.
//
////////////////////////////////////////////////////////////////////////////////

RECT DebuggerWindow::GetCodeTipsRect()
{
    int                                                  view   = m_code->GetActive();
    DxuiListView                                       * list   = m_code->GetCodeList (view);
    const std::vector<DebuggerViewSnapshot::CodeLine>  & lines  = GetCodeLines (view);
    RECT                                                 rect   = {};
    RECT                                                 bounds = {};
    int                                                  line   = -1;



    if (list == nullptr || !IsPaneShown (DebuggerLayout::kCode) || m_floating->Contains (DebuggerLayout::kCode))
    {
        return rect;
    }

    bounds = list->GetBounds();

    for (int row = 0; row < list->GetRowCount() && IsRectEmpty (&rect); row++)
    {
        line = GetCodeLineOfRow (view, row);

        if (line < 0 || line >= (int) lines.size() || !lines[(size_t) line].isCurrent ||
            !list->GetCellRectPx (row, DisassemblyCells::kOperandColumn, rect))
        {
            rect = {};
            continue;
        }

        OffsetRect (&rect, bounds.left, bounds.top);
    }

    if (IsRectEmpty (&rect) && !m_dockSite->TryGetPaneGroupRect (DebuggerLayout::kCode, rect))
    {
        rect = {};
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetCodeArrowsRect
//
//  The branch arrows in the disassembly in front, the PC's and the one the
//  last step took to the PC, and the mnemonics they point at. Empty where
//  neither is drawn, as with the PC on an instruction that doesn't branch,
//  so the step's picture is the only illustration.
//
////////////////////////////////////////////////////////////////////////////////

RECT DebuggerWindow::GetCodeArrowsRect()
{
    int                  view    = m_code->GetActive();
    BranchArrow::Input   input;
    BranchArrow::Result  built;
    Word                 goesTo  = 0;
    bool                 isTaken = true;
    float                left    = FLT_MAX;
    float                top     = FLT_MAX;
    float                right   = -FLT_MAX;
    float                bottom  = -FLT_MAX;
    RECT                 rect    = {};



    if (!IsPaneShown (DebuggerLayout::kCode) || m_floating->Contains (DebuggerLayout::kCode))
    {
        return rect;
    }

    for (bool isBranchedFrom : { true, false })
    {
        input = BranchArrow::Input();

        if (!m_code->GetArrows().GetBranchArrow (view, input, goesTo, isTaken, isBranchedFrom))
        {
            continue;
        }

        built = BranchArrow::Build (input);

        for (const BranchArrow::Segment & segment : built.segments)
        {
            left   = std::min ({ left,   segment.x0, segment.x1 });
            right  = std::max ({ right,  segment.x0, segment.x1 });
            top    = std::min ({ top,    segment.y0, segment.y1 });
            bottom = std::max ({ bottom, segment.y0, segment.y1 });
        }

        right = std::max (right, input.mnemonicX + (float) m_scaler.ToPx (s_kArrowMnemonicDip));
    }

    if (left < right && top <= bottom)
    {
        rect = RECT { (LONG) std::floor (left), (LONG) std::floor (top) - m_scaler.ToPx (s_kArrowRowDip), (LONG) std::ceil (right),
                      (LONG) std::ceil (bottom) + m_scaler.ToPx (s_kArrowRowDip) };
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetHeatMapByteRect
//
//  The byte the demonstration zoomed in on, with its tip and its menu once
//  they are up. Where the byte isn't in view, the whole pane group.
//
////////////////////////////////////////////////////////////////////////////////

RECT DebuggerWindow::GetHeatMapByteRect()
{
    HeatMapView     * view  = m_heatMapPane->GetView();
    DxuiPopupHost   * popup = m_tooltip.GetActivePopup();
    DxuiHwndSource  * host  = GetMenuHost();
    RECT              rect  = {};
    RECT              part  = {};



    if (view == nullptr || !IsPaneShown (DebuggerLayout::kHeatMap) || m_floating->Contains (DebuggerLayout::kHeatMap))
    {
        return rect;
    }

    if (m_demoAddress.has_value())
    {
        rect = view->GetCellRect (*m_demoAddress);
    }

    if (m_isByteMenuShown && popup != nullptr && popup->GetHwnd() != nullptr && GetWindowRect (popup->GetHwnd(), &part))
    {
        MapWindowPoints (nullptr, GetHwnd(), reinterpret_cast<POINT *> (&part), 2);
        UnionRect (&rect, &rect, &part);
    }

    if (m_isByteMenuShown && host != nullptr && host->GetContextMenu().IsVisible())
    {
        part = host->GetContextMenu().GetRect();
        UnionRect (&rect, &rect, &part);
    }

    if (IsRectEmpty (&rect) && !m_dockSite->TryGetPaneGroupRect (DebuggerLayout::kHeatMap, rect))
    {
        rect = {};
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetMenuIndexOf
//
//  The menu bar's index of a menu area's menu; -1 for an area that isn't a
//  menu, or a menu the bar doesn't have.
//
////////////////////////////////////////////////////////////////////////////////

int DebuggerWindow::GetMenuIndexOf (DebuggerArea area) const
{
    const wchar_t  * title = (area == DebuggerArea::FileMenu || area == DebuggerArea::ProjectMenu)     ? L"&File"
                           : (area == DebuggerArea::LogsMenu || area == DebuggerArea::DevicePanelsMenu) ? L"&View"
                           : (area == DebuggerArea::HelpMenu)                                          ? L"&Help"
                                                                                                       : nullptr;



    for (size_t i = 0; title != nullptr && i < m_menuBarItems.size(); i++)
    {
        if (m_menuBarItems[i].label == title)
        {
            return (int) i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetSubmenuOf
//
//  The label of the submenu a menu area opens; null for a menu area that
//  opens only its menu, and for any other area.
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DebuggerWindow::GetSubmenuOf (DebuggerArea area)
{
    switch (area)
    {
        case DebuggerArea::LogsMenu:         return L"Logs";
        case DebuggerArea::DevicePanelsMenu: return L"Device panels";
        case DebuggerArea::HelpMenu:         return L"Walkthroughs";
        default:                             break;
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetMenuRowOf
//
//  The label of the row a File menu area's card is about; null for any
//  other area.
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DebuggerWindow::GetMenuRowOf (DebuggerArea area)
{
    switch (area)
    {
        case DebuggerArea::FileMenu:    return s_kpszOpenSymbolsLabel;
        case DebuggerArea::ProjectMenu: return s_kpszSaveProjectLabel;
        default:                        break;
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetMenuAreaRect
//
//  A menu's title on the menu bar, and its rows below while the menu is
//  open, with the open submenu beside them.
//
////////////////////////////////////////////////////////////////////////////////

RECT DebuggerWindow::GetMenuAreaRect (DebuggerArea area)
{
    int   index = GetMenuIndexOf (area);
    RECT  rect  = {};
    RECT  rows  = {};



    if (m_menuBar == nullptr || index < 0 || !m_menuBar->IsVisible())
    {
        return rect;
    }

    rect = m_menuBar->GetMenuRect (index);

    if (m_menuBar->OpenIndex() == index)
    {
        rows = m_menuBar->GetDropdownRect();
        UnionRect (&rect, &rect, &rows);

        rows = m_menuBar->GetSubmenuRect();

        if (!IsRectEmpty (&rows))
        {
            UnionRect (&rect, &rect, &rows);
        }
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetWalkthroughPane
//
//  The layout id of the pane an area is. Source is the document with the PC,
//  or else the one used last, whichever slot it is in.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerWindow::GetWalkthroughPane (DebuggerArea area) const
{
    std::wstring  pane = DebuggerWalkthroughTopics::GetPaneId (area);



    if (pane == DebuggerLayout::kSource && m_sources->IsOpen (m_sources->GetActive()))
    {
        pane = DebuggerLayout::GetSourcePaneId (m_sources->GetActive());
    }

    return pane;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::NeedsWalkthroughSample
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::NeedsWalkthroughSample (DebuggerSample sample)
{
    return m_machineSnapshot != nullptr && WalkthroughSamples::IsNeeded (*m_machineSnapshot, sample);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SetWalkthroughSample
//
//  Puts a step's sample in the panes, or the machine's data again with None.
//  The machine isn't changed: only the snapshot the panes are drawn from is. A
//  sample's source takes the place of the documents open, so they are saved
//  first and opened again after it.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SetWalkthroughSample (DebuggerSample sample)
{
    if (sample == m_sample)
    {
        return;
    }

    //  A profiler opened for the sample closes first: one open with no sample
    //  requests the machine's profile.
    if (m_sample == DebuggerSample::Profile)
    {
        EndPaneDemos();
    }

    if (m_sample == DebuggerSample::None && m_machineSnapshot != nullptr)
    {
        SaveWalkthroughFronts();
        m_sampleSourcesWas = FormatOpenSources();
        m_sources->SetSaved ({});
    }

    m_sample = sample;

    if (m_machineSnapshot == nullptr)
    {
        return;
    }

    if (sample == DebuggerSample::None)
    {
        m_sources->SetSaved (SourceDocuments::Parse (m_sampleSourcesWas));
    }

    m_latest.Set (m_samples.Apply (m_machineSnapshot, m_sample));
    ApplySnapshot();

    if (m_latest.Get() != m_machineSnapshot.get() && m_latest.Get()->source.has_value() && m_latest.Get()->source->sampleText != nullptr)
    {
        m_sources->Open     (m_latest.Get()->source->fileId, 0, false);
        m_sources->ActivateFile (m_latest.Get()->source->fileId);
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::SaveWalkthroughFronts
//
//  The panes in front of their tab groups and the panes that are closed,
//  saved the first time a walkthrough moves or opens one.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::SaveWalkthroughFronts()
{
    if (!m_walkthroughFronts.empty())
    {
        return;
    }

    for (const std::unique_ptr<IDebuggerPane> & each : m_panes)
    {
        const IDxuiControl  * front = each->GetContent();

        if (front != nullptr && front->IsVisible())
        {
            m_walkthroughFronts.push_back (each->GetId());
        }

        if (!IsPaneShown (each->GetId()))
        {
            m_walkthroughClosed.push_back (each->GetId());
        }

        if (DebuggerLayout::IsOpenedLater (each->GetId()) && !m_basicOpened.contains (each->GetId()))
        {
            m_walkthroughUnopened.push_back (each->GetId());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::BringWalkthroughArea
//
//  A step's pane, behind another tab of its group, comes to the front. The
//  first time a walkthrough moves one, the panes in front of their groups
//  are saved, to put back when it closes (FR-432). A pane the user closed is
//  opened, and closed again when the walkthrough does; a source document has
//  a pane only while a file is in it.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::BringWalkthroughArea (DebuggerArea area)
{
    std::wstring    pane    = GetWalkthroughPane (area);
    IDebuggerPane * found   = pane.empty() ? nullptr : FindPane (pane);
    IDxuiControl  * content = (found != nullptr) ? found->GetContent() : nullptr;



    m_walkthroughArea = area;

    if (m_walkthroughMoved.has_value() && m_walkthroughMoved->first != pane)
    {
        RestoreWalkthroughFloat();
    }

    //  Every floating window but the step's is hidden while its card is up.
    m_floating->SetOnlyShown (pane.empty() ? std::vector<std::wstring>() : std::vector<std::wstring> { pane });

    //  The profiler's demonstrations open and close it.
    if (content != nullptr && !IsPaneShown (pane) && GetSourceSlotOf (pane) < 0 && pane != DebuggerLayout::kProfiler)
    {
        SaveWalkthroughFronts();
        ShowPane (pane, false);
    }

    if (content == nullptr || content->IsVisible() || !IsPaneShown (pane) || m_floating->Contains (pane))
    {
        return;
    }

    SaveWalkthroughFronts();
    m_dockSite->ActivatePane (pane);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::MakeWalkthroughRoom
//
//  A card is drawn in this window, behind any floating one. Where it doesn't
//  fit on any side of the step's floating pane, the pane's window moves down
//  so the card fits above it, and is cut at the bottom of the monitor.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::MakeWalkthroughRoom()
{
    std::wstring  pane    = GetWalkthroughPane (m_walkthroughArea);
    int           roomX   = m_scaler.ToPx (s_kFloatRoomXDip);
    int           roomY   = m_scaler.ToPx (s_kFloatRoomYDip);
    int           height  = 0;
    RECT          rect    = {};
    RECT          client  = {};
    MONITORINFO   monitor = { sizeof (monitor) };



    if (!m_walkthroughs->IsOpen() || m_walkthroughMoved.has_value() || pane.empty() || !m_floating->TryGetScreenRect (pane, rect) || !GetClientRect (GetHwnd(), &client))
    {
        return;
    }

    MapWindowPoints (GetHwnd(), nullptr, reinterpret_cast<POINT *> (&client), 2);

    if (rect.left - client.left >= roomX || client.right - rect.right >= roomX || rect.top - client.top >= roomY || client.bottom - rect.bottom >= roomY)
    {
        return;
    }

    m_walkthroughMoved = { pane, rect };
    height             = rect.bottom - rect.top;
    rect.top           = client.top + roomY;

    if (GetMonitorInfoW (MonitorFromWindow (GetHwnd(), MONITOR_DEFAULTTONEAREST), &monitor))
    {
        height = std::clamp (static_cast<int> (monitor.rcWork.bottom - rect.top), std::min (m_scaler.ToPx (s_kFloatMinDip), height), height);
    }

    SetWindowPos (m_floating->Find (pane)->GetHwnd(), nullptr, rect.left, rect.top, rect.right - rect.left, height, SWP_NOACTIVATE | SWP_NOZORDER);
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RestoreWalkthroughFloat
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RestoreWalkthroughFloat()
{
    DxuiDockedWindow  * window = m_walkthroughMoved.has_value() ? m_floating->Find (m_walkthroughMoved->first) : nullptr;



    if (window != nullptr && window->GetHwnd() != nullptr)
    {
        const RECT  & was = m_walkthroughMoved->second;

        SetWindowPos (window->GetHwnd(), nullptr, was.left, was.top, was.right - was.left, was.bottom - was.top, SWP_NOACTIVATE | SWP_NOZORDER);
    }

    m_walkthroughMoved.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RestoreWalkthroughTabs
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RestoreWalkthroughTabs()
{
    SetWalkthroughSample (DebuggerSample::None);
    RestoreWalkthroughFloat();

    m_floating->SetOnlyShown (std::nullopt);

    //  The sample's source documents closed with it, and the user's are open
    //  again.
    for (const std::wstring & pane : m_walkthroughClosed)
    {
        if (IsPaneShown (pane) && GetSourceSlotOf (pane) < 0)
        {
            ClosePane (pane);
        }
    }

    //  A pane the walkthrough opened first is not one the user closed.
    for (const std::wstring & pane : m_walkthroughUnopened)
    {
        m_basicOpened.erase (pane);
        m_closedPanes.erase (pane);
    }

    if (!m_walkthroughUnopened.empty())
    {
        SaveLayout();
    }

    m_walkthroughClosed.clear();
    m_walkthroughUnopened.clear();

    for (const std::wstring & pane : m_walkthroughFronts)
    {
        if (IsPaneShown (pane) && !m_floating->Contains (pane))
        {
            m_dockSite->ActivatePane (pane);
        }
    }

    m_walkthroughFronts.clear();
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RunWalkthroughDemo
//
//  The heat map shows a set of ranges with the range set list open, or
//  zooms partway in, or all the way, on the busiest code; on a cold map, on
//  the PC. The byte demonstration zooms all the way too, then opens that
//  byte's tip and its menu. The address is chosen once, so the zoom steps
//  zoom on the same code. Each demonstration puts back what another
//  changed.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RunWalkthroughDemo (DebuggerDemo demo)
{
    HeatMapView                 * view     = m_heatMapPane->GetView();
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    EndByteMenuDemo();
    m_code->SetSourceDemo (demo == DebuggerDemo::SourceRows);

    if (demo == DebuggerDemo::SourceRows)
    {
        EndZoomDemo();
        EndRangeSetDemo();
        EndPaneDemos();
        return;
    }

    if (demo == DebuggerDemo::OpenMenu || demo == DebuggerDemo::OpenProfiler || demo == DebuggerDemo::FlameGraph)
    {
        EndZoomDemo();
        EndRangeSetDemo();
        RunPaneDemo (demo);
        return;
    }

    EndPaneDemos();

    if (view == nullptr || !IsPaneShown (DebuggerLayout::kHeatMap) || m_floating->Contains (DebuggerLayout::kHeatMap))
    {
        return;
    }

    if (demo == DebuggerDemo::RangeSet)
    {
        EndZoomDemo();
        RunRangeSetDemo();
        return;
    }

    EndRangeSetDemo();

    //  The machine is paused, so each step finds the same address again.
    m_demoAddress = (demo == DebuggerDemo::ByteMenu) ? view->GetBusiestData() : std::nullopt;

    if (!m_demoAddress.has_value())
    {
        m_demoAddress = view->GetBusiestCode();
    }

    if (!m_demoAddress.has_value() && snapshot != nullptr)
    {
        m_demoAddress = snapshot->pc;
    }

    if (!m_demoAddress.has_value())
    {
        return;
    }

    //  The full zoom stops where the mnemonics are drawn and the data bytes'
    //  bits are not, so more of the map fits.
    m_demoFromPx    = std::max (1, view->GetCellPx());
    m_demoToPx      = (demo == DebuggerDemo::ZoomHalf) ? view->GetValueZoomPx (m_scaler.ToPx (s_kDemoHalfCellDip)) : view->GetCodeZoomPx();
    m_demoStartMs   = -1;
    m_isDemoRunning = true;

    if (demo == DebuggerDemo::ByteMenu)
    {
        m_isByteMenuPending = true;
        m_byteMenuDueMs     = -1;
        m_heatMapPane->RequestByteAccess (*m_demoAddress);
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::EndWalkthroughDemo
//
//  The heat map fitted to its pane again, with the set of ranges from
//  before a demonstration changed either; the menu bar's menu closed; and
//  the profiler with its view from before, closed again if a demonstration
//  opened it.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::EndWalkthroughDemo()
{
    EndByteMenuDemo();
    EndZoomDemo();
    EndRangeSetDemo();
    EndPaneDemos();
    m_code->SetSourceDemo (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RunPaneDemo
//
//  The step's menu open on the menu bar; or the profiler opened, with its
//  flame graph for that demonstration. What an earlier step's
//  demonstration changed and this one doesn't use is put back first, so the
//  profiler stays open across the profiler's steps.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RunPaneDemo (DebuggerDemo demo)
{
    int   menu       = GetMenuIndexOf (m_walkthroughArea);
    bool  isProfiler = demo == DebuggerDemo::OpenProfiler || demo == DebuggerDemo::FlameGraph;



    if (demo != DebuggerDemo::FlameGraph && m_demoProfilerViewWas.has_value())
    {
        m_profilerPane->SetView (*m_demoProfilerViewWas);
        m_demoProfilerViewWas.reset();
    }

    //  Consecutive menu steps can open different submenus of one menu, so
    //  each opens its menu afresh.
    if (m_isDemoMenuOpen)
    {
        m_menuBar->CloseAll();
        m_isDemoMenuOpen = false;
    }

    if (!isProfiler && m_isDemoProfilerOpen)
    {
        RestoreWalkthroughFloat();
        ClosePane (DebuggerLayout::kProfiler);
        m_isDemoProfilerOpen = false;
    }

    if (demo == DebuggerDemo::OpenMenu && m_menuBar != nullptr && menu >= 0)
    {
        m_menuBar->OpenForDisplay (menu);
        m_isDemoMenuOpen = true;

        if (GetSubmenuOf (m_walkthroughArea) != nullptr)
        {
            m_menuBar->OpenSubmenu (GetSubmenuOf (m_walkthroughArea));
        }
        else if (GetMenuRowOf (m_walkthroughArea) != nullptr)
        {
            m_menuBar->HighlightRow (GetMenuRowOf (m_walkthroughArea));
        }
    }

    if (isProfiler && !IsPaneShown (DebuggerLayout::kProfiler))
    {
        ShowPane (DebuggerLayout::kProfiler, false);
        m_isDemoProfilerOpen = true;
    }

    if (demo == DebuggerDemo::FlameGraph && !m_demoProfilerViewWas.has_value())
    {
        m_demoProfilerViewWas = m_profilerPane->GetView();
        m_profilerPane->SetView (ProfileRows::View::Flame);
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::EndPaneDemos
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::EndPaneDemos()
{
    if (m_isDemoMenuOpen || m_isDemoProfilerOpen || m_demoProfilerViewWas.has_value())
    {
        RunPaneDemo (DebuggerDemo::None);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::EndZoomDemo
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::EndZoomDemo()
{
    HeatMapView  * view = m_heatMapPane->GetView();



    m_isDemoRunning = false;

    if (m_demoAddress.has_value() && view != nullptr)
    {
        view->ResetZoom();
        Invalidate();
    }

    m_demoAddress.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RunRangeSetDemo
//
//  The map shows the Default set, every built-in range, or else the first
//  set there is, and the range set list opens under its drop-down. When the
//  map already shows a set, only the list opens.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RunRangeSetDemo()
{
    const HeatMapRangeSets  & sets = m_heatRangesPane->GetSets();
    DxuiToolbar             * bar  = m_heatMapPane->GetViewBar();
    std::string               name = (sets.FindSet (HeatMapRangeSets::kpszDefaultSet) != nullptr) ? std::string (HeatMapRangeSets::kpszDefaultSet)
                                   : !sets.sets.empty()                                          ? sets.sets.front().name
                                                                                                 : std::string();



    if (!m_demoRangeSetWas.has_value() && !name.empty() && sets.shown.empty())
    {
        m_demoRangeSetWas = sets.shown;
        m_heatRangesPane->ShowRangeSet (name);
    }

    if (bar != nullptr && bar->IsVisible() && !bar->IsMenuOpen())
    {
        bar->OpenDropDownList (HeatMapBarCommands::kRangeSet, true);
        m_isDemoRangeListOpen = bar->IsMenuOpen();
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::EndRangeSetDemo
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::EndRangeSetDemo()
{
    DxuiToolbar  * bar = m_heatMapPane->GetViewBar();



    //  The list closes first, as its close puts back the set it opened on.
    if (m_isDemoRangeListOpen && bar != nullptr)
    {
        bar->CloseDropDownList();
        Invalidate();
    }

    m_isDemoRangeListOpen = false;

    if (!m_demoRangeSetWas.has_value())
    {
        return;
    }

    m_heatRangesPane->ShowRangeSet (*m_demoRangeSetWas);
    m_demoRangeSetWas.reset();
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ShowByteMenuDemo
//
//  The byte's tip, up at once by the middle of its cell. The byte's menu
//  isn't opened; the card's text lists its commands.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ShowByteMenuDemo()
{
    DxuiTip           tip;
    POINT             point = {};
    int64_t           now   = (int64_t) GetTickCount64();



    m_isByteMenuPending = false;
    m_byteMenuDueMs     = -1;

    if (!m_demoAddress.has_value() || !m_heatMapPane->TryGetByteTip (*m_demoAddress, tip, point))
    {
        return;
    }

    //  Placed against the byte's cell and timed, so a pointer move, a leave,
    //  or a press on the card doesn't close it, and a press on an earlier
    //  card doesn't stop it from opening.
    tip.anchor      = m_heatMapPane->GetView()->GetCellRect (*m_demoAddress);
    tip.placement   = DxuiTip::Placement::AtAnchor;
    tip.lifetime    = DxuiTip::Lifetime::Timed;
    tip.timedMs     = s_kByteTipMs;
    tip.isDelayed   = false;
    tip.isRedelayed = false;
    tip.isImmediate = false;

    m_isByteMenuShown = true;
    m_tipService.SetSuppressed (false);
    m_tipService.Hide          (now);
    m_tooltip.HideImmediate    ();
    m_tipService.Show          (tip, point, now);

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::EndByteMenuDemo
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::EndByteMenuDemo()
{
    DxuiHwndSource  * host = GetMenuHost();



    if (!m_isByteMenuPending && !m_isByteMenuShown)
    {
        return;
    }

    if (m_isByteMenuShown)
    {
        m_tooltip.HideImmediate();

        if (host != nullptr && host->GetContextMenu().IsVisible())
        {
            host->GetContextMenu().Hide();
        }
    }

    m_heatMapPane->EndByteAccess();

    m_isByteMenuPending = false;
    m_isByteMenuShown   = false;
    m_byteMenuDueMs     = -1;
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::TickWalkthroughDemo
//
//  The zoom eases in and out, its cell size growing by the same factor each
//  moment, and the address moves toward the middle of the map as it goes;
//  a zoom already at its size ends at once. Then the byte demonstration
//  opens its tip and menu, once the machine has looked up the byte's last
//  reader and writer, or once it has waited long enough.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::TickWalkthroughDemo (int64_t now)
{
    HeatMapView  * view     = m_heatMapPane->GetView();
    double         t        = 0.0;
    double         eased    = 0.0;
    int            cell     = 0;
    bool           isTicked = false;



    MakeWalkthroughRoom();

    if (m_isDemoRunning && view != nullptr && m_demoAddress.has_value())
    {
        if (m_demoStartMs < 0)
        {
            m_demoStartMs = now;
        }

        t     = (m_demoFromPx == m_demoToPx) ? 1.0 : std::clamp ((double) (now - m_demoStartMs) / (double) s_kDemoZoomMs, 0.0, 1.0);
        eased = t * t * (3.0 - 2.0 * t);
        cell  = (int) std::lround ((double) m_demoFromPx * std::pow ((double) m_demoToPx / (double) m_demoFromPx, eased));

        view->ZoomAbout (*m_demoAddress, cell, (float) eased);
        Invalidate();

        m_isDemoRunning = t < 1.0;
        isTicked        = true;
    }

    if (m_isByteMenuPending && !m_isDemoRunning)
    {
        if (m_byteMenuDueMs < 0)
        {
            m_byteMenuDueMs = now + s_kByteAccessWaitMs;
        }

        if (!m_demoAddress.has_value() || m_heatMapPane->HasByteAccess (*m_demoAddress) || now >= m_byteMenuDueMs)
        {
            ShowByteMenuDemo();
        }

        isTicked = true;
    }

    return isTicked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::CanOpenWalkthrough
//
//  Only while the machine is paused, so no card covers a running
//  machine's panes (FR-431, FR-435), and not while a dialog over
//  the window is open, which disables it.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWindow::CanOpenWalkthrough()
{
    HWND  hwnd     = GetHwnd();
    bool  isPaused = m_latest.Get() != nullptr && m_latest.Get()->isPaused;



    return isPaused && (hwnd == nullptr || IsWindowEnabled (hwnd));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::GetWalkthroughIcon
//
//  Casso's icon, large, for the welcome card; null where the module has no
//  icon, as in a unit test.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DxuiIconImage> DebuggerWindow::GetWalkthroughIcon()
{
    HRESULT                         hr     = S_OK;
    int                             sizePx = static_cast<int> (m_scaler.ToPxf (96.0f));
    HICON                           icon   = (HICON) LoadImageW (GetModuleHandleW (nullptr), MAKEINTRESOURCEW (IDI_CASSO), IMAGE_ICON, sizePx, sizePx, LR_DEFAULTCOLOR);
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
//  DebuggerWindow::NoteWalkthroughSnapshot
//
//  The first snapshot, after the window is drawn, opens the general
//  walkthrough (FR-431). A machine behind live has gone back in time, and a
//  loaded debug file with source files brings in debugging assembly, or
//  debugging C when the file has C debug info (FR-433). A stop in an Apple
//  Pascal program brings in debugging Pascal. A topic waiting for
//  a dialog opens once it closes.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::NoteWalkthroughSnapshot()
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    if (snapshot == nullptr)
    {
        return;
    }

    if (!m_hasWalkthroughSnapshot)
    {
        m_hasWalkthroughSnapshot = true;
        m_walkthroughs->OnWindowShown();
    }

    if (snapshot->history.isBehindLive)
    {
        m_walkthroughs->NoteReached (DebuggerTopic::GoingBack);
    }

    if (snapshot->isPaused && snapshot->pascalView != nullptr && PascalViewBuilder::HasProgram (*snapshot->pascalView))
    {
        m_walkthroughs->NoteReached (DebuggerTopic::PascalDebugging);
    }

    if (snapshot->source.has_value() && !snapshot->source->files.empty() && !snapshot->source->IsPascalFile (snapshot->source->files.front().id))
    {
        m_walkthroughs->NoteReached (snapshot->cInfo != nullptr ? DebuggerTopic::CDebugging : DebuggerTopic::SourceDebugging);
    }

    m_walkthroughs->OpenQueued();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::RequestWalkthrough
//
//  A walkthrough chosen from Help > Walkthroughs opens only while the
//  machine is paused, so a running machine is paused first (FR-434).
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::RequestWalkthrough (DebuggerTopic topic)
{
    bool  isPaused = m_latest.Get() != nullptr && m_latest.Get()->isPaused;



    if (!isPaused && m_host != nullptr)
    {
        m_host->PauseDebugger();
    }

    m_walkthroughs->Request (topic);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::NoteWalkthroughPane
//
//  A pane opened from the View menu or a command, or clicked in, opens its
//  topic: the heat map, a log or device panel, the BASIC program, or the
//  profiler (FR-433). A click counts so a pane open in the layout from the
//  start, as the heat map is by default, opens its topic too.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::NoteWalkthroughPane (const std::wstring & pane)
{
    std::wstring  group = DebuggerLayout::GetViewMenuGroup (pane);



    //  Panes opened as the window starts open no topic.
    if (!m_hasWalkthroughSnapshot)
    {
        return;
    }

    if (pane == DebuggerLayout::kHeatMap)
    {
        m_walkthroughs->NoteReached (DebuggerTopic::HeatMap);
    }
    else if (pane == DebuggerLayout::kBasicProgram || pane == DebuggerLayout::kBasicVariables)
    {
        m_walkthroughs->NoteReached (DebuggerTopic::BasicProgram);
    }
    else if (pane == DebuggerLayout::kProfiler)
    {
        m_walkthroughs->NoteReached (DebuggerTopic::Profiler);
    }
    else if (group == L"Logs" || group == L"Device panels")
    {
        m_walkthroughs->NoteReached (DebuggerTopic::Logs);
    }
}
