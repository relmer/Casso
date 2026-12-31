#include "Pch.h"

#include "Ui/Debugger/Panes/DiskGraphPart.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskGraphPart::UpdateDisk
//
//  New rows are usually after the ones the timeline has, and only those are
//  added then.
//
////////////////////////////////////////////////////////////////////////////////

void DiskGraphPart::UpdateDisk (std::optional<size_t> selected, uint64_t before, bool isAtBottom)
{
    size_t  count   = m_timeline.size();
    bool    isAfter = false;



    if (m_diskRows == nullptr || !IsShown())
    {
        m_timeline.clear();
        Update (m_timeline, std::nullopt, before, isAtBottom);
        return;
    }

    isAfter = count > 0 && count <= m_diskRows->size() && IsSame (m_diskRows->front(), m_timeline.front()) && IsSame ((*m_diskRows)[count - 1], m_timeline.back());

    if (!isAfter)
    {
        m_timeline.clear();
    }

    m_timeline.reserve (m_diskRows->size());

    for (size_t i = m_timeline.size(); i < m_diskRows->size(); i++)
    {
        const DiskLogRow  & row = (*m_diskRows)[i];

        m_timeline.push_back ({ .kind = row.kind, .position = row.position, .cycle = row.cycle, .wallTime = row.wallTime, .event = { .cycle = row.event.cycle, .kind = kEntry } });
    }

    Update (m_timeline, selected, before, isAtBottom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskGraphPart::AddLanes
//
////////////////////////////////////////////////////////////////////////////////

void DiskGraphPart::AddLanes (
    const Rows             & rows,
    uint64_t                 before,
    uint64_t                 first,
    uint64_t                 last,
    std::vector<CommLane>  & outLanes,
    std::vector<bool>      & outShown)
{
    (void) rows;
    (void) outShown;

    if (m_diskRows != nullptr && !m_diskRows->empty())
    {
        DiskLanes::Build (*m_diskRows, before, first, last, outLanes);
    }
}
