#include "Pch.h"

#include "Debugger/Reverse/HistoryThumbnails.h"
#include "Debugger/Reverse/KeyframeStore.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::SetMarks
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::SetMarks (std::vector<HistoryTimelineMark> marks)
{
    {
        std::lock_guard<std::mutex>  held (m_lock);

        m_marks = std::move (marks);
    }

    Bump();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetMarks
//
//  Each mark at its cycle's offset along the cells, with its glyph and a tip
//  of its text and the labeler's top line there, the host's clock when the
//  machine has one. A mark outside the cells is left out.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::GetMarks (
    int                           strip,
    std::vector<DxuiStripMark>  & outMarks)
{
    std::vector<HistoryTimelineMark>  marks;
    DxuiStripMark                     placed;
    std::wstring                      top;
    std::wstring                      bottom;
    uint64_t                          endCycle = m_playhead.GetEndCycle();



    outMarks.clear();

    {
        std::lock_guard<std::mutex>  held (m_lock);
        StripState                 * state = FindStrip (strip);

        if (state == nullptr)
        {
            return;
        }

        for (const HistoryTimelineMark & mark : m_marks)
        {
            placed.offset = HistoryCellGrid::GetPlayheadOffset (state->cells, mark.cycle, endCycle);

            if (placed.offset < 0.0f)
            {
                continue;
            }

            placed.art     = (mark.kind == HistoryMarkKind::Fork) ? DxuiStripMarkArt::Branch : DxuiStripMarkArt::Glyph;
            placed.glyph   = GetMarkGlyph (mark.kind);
            placed.count   = mark.count;
            placed.id      = mark.position;
            placed.hasRows = mark.kind == HistoryMarkKind::Fork;
            placed.tip     = GetMarkText (mark.kind);

            outMarks.push_back (placed);
            marks.push_back    (mark);
        }
    }

    for (size_t i = 0; i < marks.size(); i++)
    {
        if (m_playhead.LabelAt (marks[i].cycle, top, bottom) && !top.empty())
        {
            outMarks[i].tip += L" at " + top;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::StripView::GetMarks
//
//  The strip is for viewing only, so its fork marks have no flyout, where a
//  click would switch branches.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::StripView::GetMarks (std::vector<DxuiStripMark> & outMarks)
{
    m_owner.GetMarks (m_id, outMarks);

    for (DxuiStripMark & mark : outMarks)
    {
        mark.hasRows = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetMarkGlyph
//
////////////////////////////////////////////////////////////////////////////////

wchar_t HistoryThumbnails::GetMarkGlyph (HistoryMarkKind kind)
{
    PCWSTR  glyph = s_kpszMdl2Refresh;



    switch (kind)
    {
        case HistoryMarkKind::Gap:           glyph = s_kpszMdl2Remove;   break;
        case HistoryMarkKind::Reset:         glyph = s_kpszMdl2Refresh;  break;
        case HistoryMarkKind::PowerCycle:    glyph = s_kpszMdl2Power;    break;
        case HistoryMarkKind::DiskChange:    glyph = s_kpszMdl2Save;     break;
        case HistoryMarkKind::WriteProtect:  glyph = s_kpszMdl2Lock;     break;
        case HistoryMarkKind::StateLoad:     glyph = s_kpszMdl2OpenFile; break;
        case HistoryMarkKind::Fork:          glyph = s_kpszMdl2Shuffle;  break;
    }

    return glyph[0];
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetMarkText
//
////////////////////////////////////////////////////////////////////////////////

PCWSTR HistoryThumbnails::GetMarkText (HistoryMarkKind kind)
{
    PCWSTR  text = L"Reset";



    switch (kind)
    {
        case HistoryMarkKind::Gap:           text = L"Recording paused";         break;
        case HistoryMarkKind::Reset:         text = L"Reset";                    break;
        case HistoryMarkKind::PowerCycle:    text = L"Power cycle";              break;
        case HistoryMarkKind::DiskChange:    text = L"Disk changed";             break;
        case HistoryMarkKind::WriteProtect:  text = L"Write protection changed"; break;
        case HistoryMarkKind::StateLoad:     text = L"State loaded";             break;
        case HistoryMarkKind::Fork:          text = L"Other branches";           break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::SetBranches
//
//  Machine thread. The pictures of branches no longer in the store go.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::SetBranches (std::vector<KeyframeBranch> branches)
{
    {
        std::lock_guard<std::mutex>  held (m_lock);

        m_branches = std::move (branches);

        std::erase_if (m_branchPictures, [this] (const auto & each) { return !HasBranch (each.first); });
        std::erase_if (m_wantedBranches, [this] (uint32_t id)       { return !HasBranch (id); });
    }

    Bump();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::ForgetBranches
//
//  Every branch's picture is removed, with the list of those to draw.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::ForgetBranches()
{
    std::lock_guard<std::mutex>  held (m_lock);



    m_branchPictures.clear();
    m_wantedBranches.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::HasBranch
//
//  Under the lock.
//
////////////////////////////////////////////////////////////////////////////////

bool HistoryThumbnails::HasBranch (uint32_t id) const
{
    return std::any_of (m_branches.begin(), m_branches.end(), [id] (const KeyframeBranch & each) { return each.id == id; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetForkRows
//
//  The active branch's row first, then a row for each branch that forks
//  from the active path at the mark's position, the most recently left
//  first, as a git branch list puts the current branch first. Each is
//  labeled by the row labeler; the active branch is labeled as a branch
//  that runs from the fork to where history ends. A row with no picture yet
//  adds its branch to the worker's list.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::GetForkRows (
    uint64_t                         markId,
    std::vector<DxuiStripForkRow>  & outRows)
{
    std::vector<KeyframeBranch>  branches;
    DxuiStripForkRow             row;
    KeyframeBranch               active;



    outRows.clear();

    {
        std::lock_guard<std::mutex>  held (m_lock);

        for (const KeyframeBranch & branch : m_branches)
        {
            if (branch.parent == 0 && branch.forkPosition == markId)
            {
                branches.push_back (branch);
            }
        }
    }

    if (branches.empty())
    {
        return;
    }

    std::stable_sort (branches.begin(), branches.end(), [] (const KeyframeBranch & a, const KeyframeBranch & b)
    {
        return a.leftAtWallTime > b.leftAtWallTime;
    });

    active.id           = kActiveBranchId;
    active.forkPosition = markId;
    active.forkCycle    = branches.front().forkCycle;
    active.liveEndCycle = m_playhead.GetEndCycle();

    branches.insert (branches.begin(), active);

    for (const KeyframeBranch & branch : branches)
    {
        row.id      = branch.id;
        row.picture = GetBranchPicture (branch.id);

        if (row.picture == nullptr && branch.id != kActiveBranchId)
        {
            std::lock_guard<std::mutex>  held (m_lock);

            m_wantedBranches.insert (branch.id);
        }

        if (m_rowLabeler)
        {
            m_rowLabeler (branch, row.ranFor, row.leftAt);
        }

        outRows.push_back (row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::OnForkRowClicked
//
//  A click on the active branch's row doesn't switch branches.
//
////////////////////////////////////////////////////////////////////////////////

void HistoryThumbnails::OnForkRowClicked (uint64_t rowId)
{
    if (rowId != kActiveBranchId && m_onBranchSwitch)
    {
        m_onBranchSwitch (static_cast<uint32_t> (rowId));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::GetBranchPicture
//
//  The active branch's live end is the strip's last cell, at full size once
//  drawn and at the cell's size until then.
//
////////////////////////////////////////////////////////////////////////////////

HistoryThumbnails::Image HistoryThumbnails::GetBranchPicture (uint32_t branchId)
{
    Image  picture;
    int    last    = 0;



    if (branchId == kActiveBranchId)
    {
        {
            std::lock_guard<std::mutex>  held (m_lock);

            last = (int) FindStrip (kFirstStrip)->cells.size() - 1;
        }

        picture = GetPreviewImage (last);

        return (picture != nullptr) ? picture : GetCellImage (last);
    }

    {
        std::lock_guard<std::mutex>  held (m_lock);
        auto                         found = m_branchPictures.find (branchId);

        picture = (found != m_branchPictures.end()) ? found->second : nullptr;
    }

    return picture;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryThumbnails::TrySubmitBranch
//
//  Machine thread: the live end of a branch on the list goes to the worker,
//  at full size. A branch no longer in the store leaves the list.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HistoryThumbnails::TrySubmitBranch (
    KeyframeStore  & keyframes,
    bool           & outIsSubmitted)
{
    HRESULT       hr       = S_OK;
    uint32_t      id       = 0;
    bool          isWanted = false;
    KeyframeCopy  copy     = KeyframeCopy::Gone;



    outIsSubmitted = false;

    {
        std::lock_guard<std::mutex>  held (m_lock);

        isWanted = !m_wantedBranches.empty();
        id       = isWanted ? *m_wantedBranches.begin() : 0;
    }

    BAIL_OUT_IF (!isWanted, S_OK);

    hr = keyframes.CopyBranchEnd (id, m_unpacker, m_job.packed, copy);
    CHR (hr);

    if (copy != KeyframeCopy::Copied)
    {
        std::lock_guard<std::mutex>  held (m_lock);

        m_wantedBranches.erase (id);
        BAIL_OUT_IF (true, S_OK);
    }

    m_job.position  = 0;
    m_job.point     = HistoryThumbnailCell();
    m_job.isPreview = true;
    m_job.branchId  = id;

    hr = Submit (kFirstStrip);
    CHR (hr);

    outIsSubmitted = true;

Error:
    return hr;
}
