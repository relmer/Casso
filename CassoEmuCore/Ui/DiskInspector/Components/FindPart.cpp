#include "Pch.h"

#include "Ui/DiskInspector/Components/FindPart.h"
#include "Ui/DiskInspector/Components/IInspectorComponentHost.h"
#include "Ui/DiskInspector/Components/InspectorSession.h"
#include "Ui/DiskInspector/FindBar.h"
#include "Ui/DiskInspector/InspectorTableView.h"
#include "Ui/DiskInspector/InspectorTables.h"
#include "Ui/DiskInspector/PlatterGeometry.h"
#include "Ui/DiskInspector/Views/SectorsView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::FindPart
//
////////////////////////////////////////////////////////////////////////////////

FindPart::FindPart (InspectorSession & session, IInspectorComponentHost & host) :
    m_session (session),
    m_host    (host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::Create
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::Create()
{
    DxuiPanel &  parent = m_host.GetControlParent();



    m_findResults = parent.CreateChild<InspectorTableView> (m_session.context);

    m_findResults->SetColumns  (InspectorTables::GetSearchHitColumns());
    m_findResults->SetFilterColumns (vector<std::wstring> { L"Image", L"Track", L"Sector", L"Field", L"File" });
    m_findResults->SetOnSelect ([this] (const TableRow & row) { if (m_session.find.Choose (row.finding)) { SelectHit (m_session.find.GetHits()[row.finding]); m_findBar->SetResult (row.finding, m_session.find.GetCount()); } });
    m_findBar     = parent.CreateChild<FindBar>();
    m_findBar->Init            (m_host.GetOwnerHwnd(), m_host.GetTextRenderer(), m_host.GetPopupHost(), m_session.theme);
    m_findBar->SetOnSearch     ([this] (const DiskSearchQuery & query) { RunFind (query); });
    m_findBar->SetOnStep       ([this] (int step) { StepFind (step); });
    m_findBar->SetOnList       ([this] () { m_host.ShowDiskTab (kTabFindResults); });
    m_findBar->SetOnClose      ([this] () { CloseFindBar(); });

    //  The bar is painted as a separate layer over the window. PaintBar and
    //  OnBarMouse call it directly, so the window's passes skip it.
    m_findBar->SetVisible      (false);
    m_session.find.GetQuery().isWholeDisk = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::Tick
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::Tick (int64_t nowMs)
{
    bool  isComparing = m_session.comparison.IsComparing();



    m_findBar->Tick (nowMs);

    //  Hits in the second image go with its disk.
    if (m_session.findImage != 0 && (!isComparing || m_session.comparison.GetB().mediaId != m_session.findImageMedia))
    {
        m_session.findImage = 0;
        m_session.find.Clear();
        m_findBar->SetResult (-1, 0);
        RefreshFindResults();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::GetSearched
//
//  The analysis of the image a search goes over first: the second image's
//  when it is searched alone.
//
////////////////////////////////////////////////////////////////////////////////

const DiskAnalysis & FindPart::GetSearched() const
{
    return (m_session.findImage == 1 && m_session.comparison.IsComparing()) ? m_session.comparison.GetB() : m_session.analysis;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::GetSecond
//
//  The second image's analysis while comparing, or null.
//
////////////////////////////////////////////////////////////////////////////////

const DiskAnalysis * FindPart::GetSecond() const
{
    return m_session.comparison.IsComparing() ? &m_session.comparison.GetB() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::Layout
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::Layout (const RECT & area, const DxuiDpiScaler & scaler)
{
    m_findBar->Layout (area, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::OnKey
//
//  Keys go to the find bar while it has the focus, all but the window's
//  zoom and its Ctrl+F and Ctrl+G.
//
////////////////////////////////////////////////////////////////////////////////

bool FindPart::OnKey (const DxuiKeyEvent & ev)
{
    bool  isWindowKey = ev.ctrl && (ev.vk == '0' || ev.vk == VK_NUMPAD0 || ev.vk == VK_OEM_PLUS || ev.vk == VK_ADD || ev.vk == VK_OEM_MINUS ||
                                    ev.vk == VK_SUBTRACT || ev.vk == 'F' || ev.vk == 'G');



    return m_session.isFindOpen && m_session.keyTarget == KeyTarget::FindBar && !isWindowKey && m_findBar->OnKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::OnPress
//
//  A press anywhere but the bar takes the focus out of its pattern.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::OnPress()
{
    m_findBar->SetInputFocused (m_session.keyTarget == KeyTarget::FindBar && m_findBar->IsInputFocused());
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::GetFocusedInput
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * FindPart::GetFocusedInput() const
{
    return (m_session.isFindOpen && m_findBar->IsInputFocused()) ? m_findBar->GetInput() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::TryGetContextMenu
//
////////////////////////////////////////////////////////////////////////////////

bool FindPart::TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt) const
{
    return IsBarAt (request.pointPx) && DxuiMouseRouter::TryGetContextMenuIn (*m_findBar, request, outItems, outAt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::OnBarMouse
//
//  The bar has every event while it is open, so its controls' hover and presses
//  end wherever the pointer goes. True when the event is for the bar alone.
//
////////////////////////////////////////////////////////////////////////////////

bool FindPart::OnBarMouse (const DxuiMouseEvent & ev)
{
    bool  isOver = (ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Wheel) && IsBarAt (ev.positionDip);



    if (m_session.isFindOpen)
    {
        m_session.keyTarget = (isOver && ev.kind == DxuiMouseEventKind::Down) ? KeyTarget::FindBar : m_session.keyTarget;
        m_findBar->OnMouse (ev);
    }

    return isOver;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::PaintBar
//
//  The bar is outlined in the focus accent while keys go to it, after a
//  press anywhere on it or Ctrl+F.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::PaintBar (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    m_findBar->SetFocusedLook (m_session.keyTarget == KeyTarget::FindBar);
    m_findBar->Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::IsBarAt
//
////////////////////////////////////////////////////////////////////////////////

bool FindPart::IsBarAt (POINT pointPx) const
{
    RECT  bounds = m_findBar->GetBounds();



    return m_session.isFindOpen && PtInRect (&bounds, pointPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::OnDiskStarted
//
//  Hits point into the analysis they were found in.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::OnDiskStarted (const DiskChange & change)
{
    if (change.hasDisk)
    {
        m_session.find.Clear();
        m_findBar->SetResult (-1, 0);
        RefreshFindResults();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::OnAnalysisChanged
//
//  A search made while the disk was being analyzed is run again once the
//  analysis is done. Otherwise the marks are rebuilt without the hits on
//  tracks analyzed again, and with any new file map.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::OnAnalysisChanged()
{
    if (m_session.find.IsRepeatDue (m_session.scheduler->HasPending()))
    {
        RepeatFind();
    }
    else if (!m_session.find.IsEmpty())
    {
        RebuildFindMarks();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::OpenFindBar
//
//  The find bar opens on the last query, with the focus in its pattern.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::OpenFindBar()
{
    DiskSearchQuery &  query = m_session.find.GetQuery();



    if (!m_session.isFindOpen)
    {
        //  From the Sectors or the Nibbles tab, Find opens on that tab's data
        //  on the current track.
        if (!m_session.isDiskGroup && (m_session.trackTab == kTabSectorData || m_session.trackTab == kTabNibbles))
        {
            query.kind        = (m_session.trackTab == kTabNibbles) ? SearchKind::Nibbles : (query.kind == SearchKind::SectorText) ? SearchKind::SectorText : SearchKind::SectorHex;
            query.isWholeDisk = false;
        }

        m_session.isFindOpen = true;
        m_findBar->SetQuery  (query);
        m_findBar->SetResult (m_session.find.GetIndex(), m_session.find.GetCount());
        SyncFindMarks();
        m_host.Relayout();
    }

    m_session.keyTarget = KeyTarget::FindBar;
    m_findBar->SetInputFocused (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::CloseFindBar
//
//  The hits stay for F3 and the Find results tab.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::CloseFindBar()
{
    m_session.isFindOpen = false;
    m_findBar->SetInputFocused (false);
    SyncFindMarks();
    m_session.keyTarget = KeyTarget::Platter;
    m_host.Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::RunFind
//
//  The query's hits replace the last ones, and the first is selected. For a
//  pattern that cannot be read, the hits are cleared and the bar displays
//  an example of a valid pattern. The Find results tab is visible only
//  while there are hits.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::RunFind (const DiskSearchQuery & query)
{
    bool  isRead = false;



    //  While comparing, both images are searched, so their hits are drawn
    //  on whichever disk the main platter draws.
    m_session.findImage      = m_session.comparison.IsComparing() ? 2 : 0;
    m_session.findImageMedia = m_session.comparison.GetB().mediaId;
    m_session.isTablesDirty  = true;
    isRead                   = m_session.find.Run (GetSearched(), m_session.model.GetQuarterTrack(), query, m_session.findImage != 1 && m_session.scheduler->HasPending());

    AddImageHits (isRead);

    if (!m_session.context.hasDisk)
    {
        m_session.find.Clear();
    }

    m_findBar->SetSearched (query);
    m_findBar->SetError (isRead ? std::wstring() : FindBar::GetBadPatternMessage (query.kind));

    RefreshFindResults();
    StepFind (1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::AddImageHits
//
//  After a search of the first image or of the second alone: a search of
//  the second alone marks its hits as the second image's, and a search of
//  both adds the second image's hits.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::AddImageHits (bool isRead)
{
    if (m_session.findImage == 1)
    {
        m_session.find.SetSecondImage();
    }
    else if (m_session.findImage == 2 && isRead && GetSecond() != nullptr)
    {
        m_session.find.AddSecondImage (*GetSecond());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::RefreshFindResults
//
//  The Find results tab's rows for the hits; with none, a window showing
//  the tab goes back to Tracks.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::RefreshFindResults()
{
    vector<TableRow>      rows        = InspectorTables::BuildSearchHits (m_session.find.GetHits(), m_session.context.hasDisk ? &GetSearched() : nullptr,
                                                                          (m_session.findImage == 0) ? m_session.GetFileMap() : nullptr);
    vector<std::wstring>  columns     = InspectorTables::GetSearchHitColumns();
    bool                  isComparing = m_session.comparison.IsComparing();



    //  While comparing, each hit's image comes first.
    if (isComparing)
    {
        columns.insert (columns.begin(), L"Image");

        for (TableRow & row : rows)
        {
            row.cells.insert (row.cells.begin(), m_session.context.GetSideName (m_session.find.GetHits()[static_cast<size_t> (row.finding)].image));
        }
    }

    if (isComparing != m_isImageColumn)
    {
        m_isImageColumn = isComparing;
        m_findResults->SetColumns (columns);
    }

    m_findResults->SetRows (std::move (rows));
    RebuildFindMarks();

    if (m_session.find.IsEmpty() && m_session.isDiskGroup && m_session.diskTab == kTabFindResults)
    {
        m_host.ShowDiskTab (kTabTracks);
    }
    else if (m_session.scaler.GetDpi() != 0)
    {
        m_host.Relayout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::RebuildFindMarks
//
//  The marks for the hits whose record has not been analyzed again since the
//  search. A hit on a record analyzed again refers to an analysis that is
//  gone, so it is left out before anything reads through it.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::RebuildFindMarks()
{
    m_session.findMarks.Build (m_session.find.GetCurrentHits (m_session.analysis, GetSecond()), (m_session.findImage != 1) ? m_session.GetFileMap() : nullptr, m_session.find.GetQuery().text);
    SyncFindMarks();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::RepeatFind
//
//  The last search again over the whole analysis, without moving the
//  selection. The selected hit's index is clamped to the new count.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::RepeatFind()
{
    m_session.find.Repeat (GetSearched(), m_session.findImage != 1 && m_session.scheduler->HasPending());
    AddImageHits (true);
    RefreshFindResults();
    m_findBar->SetResult (m_session.find.GetIndex(), m_session.find.GetCount());
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::SyncFindMarks
//
//  The views mark the hits while the find bar is open (FR-056), and the
//  Tracks tab counts them. The marks are by track analysis, so the second
//  image's views mark only its hits.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::SyncFindMarks()
{
    int  index = m_session.find.GetIndex();



    m_session.findMarks.SetCurrent ((index >= 0 && index < m_session.find.GetCount()) ? &m_session.find.GetHits()[index] : nullptr);
    m_session.context.findMarks  = (m_session.isFindOpen && !m_session.findMarks.IsEmpty()) ? &m_session.findMarks : nullptr;
    m_session.contextB.findMarks = m_session.context.findMarks;
    m_session.isTablesDirty      = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::StepFind
//
//  Find next and Find previous, wrapping around the hits.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::StepFind (int step)
{
    int  index = m_session.find.Step (step);



    if (index >= 0)
    {
        SelectHit (m_session.find.GetHits()[index]);
        m_findResults->SelectRowWhere ([index] (const TableRow & row) { return row.finding == index; });
    }

    m_findBar->SetResult (index, m_session.find.GetCount());
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::SelectHit
//
//  A sector hit selects its sector; a nibble hit its nibbles, and one off
//  the framed nibbles the nibble its first cell falls in. A hit in the
//  second image is selected on its side, and the first image's views follow
//  as they do a selection made there. While comparing, the platter switches
//  to the hit's disk.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::SelectHit (const SearchHit & hit)
{
    const TrackAnalysis *  track  = nullptr;
    int                    nibble = hit.firstNibble;



    //  While comparing, the platter switches to the disk the hit is on.
    if (m_session.comparison.IsComparing() && hit.image != m_session.activeDisk && m_session.activateDisk)
    {
        m_session.activateDisk (hit.image);
    }

    if (hit.image == 1 && m_session.comparison.IsComparing())
    {
        SelectHitB (hit);
    }
    else if (hit.sectorIndex >= 0)
    {
        m_session.model.SelectSector (hit.quarterTrack, hit.sectorIndex);
    }
    else
    {
        m_session.model.SelectQuarterTrack (hit.quarterTrack);
        track  = m_session.model.GetTrack();
        nibble = (!hit.isAligned && track != nullptr) ? PlatterGeometry::GetNibbleAt (*track, hit.cell) : nibble;
        m_session.model.SelectNibbles (hit.quarterTrack, nibble, hit.nibbleCount);
    }

    SyncFindMarks();
    m_host.OnSelection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindPart::SelectHitB
//
//  The first image goes to the hit's quarter track, so the second follows
//  it there, then the hit is selected in the second. A sector the first
//  image lacks is selected in the Sectors tab's slot for it.
//
////////////////////////////////////////////////////////////////////////////////

void FindPart::SelectHitB (const SearchHit & hit)
{
    const TrackAnalysis *  track  = nullptr;
    const TrackAnalysis *  trackA = nullptr;
    int                    nibble = hit.firstNibble;
    bool                   isInA  = false;



    if (m_session.model.GetQuarterTrack() != hit.quarterTrack)
    {
        m_session.model.SelectQuarterTrack (hit.quarterTrack);
    }

    m_session.modelB.SelectQuarterTrack (hit.quarterTrack);
    track  = m_session.modelB.GetTrack();
    trackA = m_session.model.GetTrack();

    if (hit.sectorIndex >= 0 && track != nullptr && hit.sectorIndex < static_cast<int> (track->sectors.size()))
    {
        m_session.modelB.SelectSector (hit.quarterTrack, hit.sectorIndex);

        for (size_t i = 0; trackA != nullptr && i < trackA->sectors.size(); i++)
        {
            isInA = isInA || trackA->sectors[i].sector == track->sectors[static_cast<size_t> (hit.sectorIndex)].sector;
        }

        if (!isInA)
        {
            m_session.views.sectors->SelectSectorB (hit.sectorIndex);
        }
    }
    else
    {
        nibble = (!hit.isAligned && track != nullptr) ? PlatterGeometry::GetNibbleAt (*track, hit.cell) : nibble;
        m_session.modelB.SelectNibbles (hit.quarterTrack, nibble, hit.nibbleCount);
    }

    m_host.OnSelection();
}
