#include "Pch.h"

#include "Ui/Debugger/Panes/SoundGraphPart.h"

#include "Ui/Debugger/Panes/LogLanes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoundGraphPart::IsGraphRow
//
////////////////////////////////////////////////////////////////////////////////

bool SoundGraphPart::IsGraphRow (const IoLogRow & row) const
{
    return LogLanes::IsEntry (row, IoLogKind::Sound);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundGraphPart::AddLanes
//
////////////////////////////////////////////////////////////////////////////////

void SoundGraphPart::AddLanes (
    const Rows             & rows,
    size_t                   anchor,
    uint64_t                 before,
    uint64_t                 first,
    uint64_t                 last,
    std::vector<CommLane>  & outLanes,
    std::vector<bool>      & outShown)
{
    (void) outShown;

    if (rows.empty())
    {
        m_chips.clear();
    }

    SoundLanes::Build (rows, anchor, before, first, last, m_chips, outLanes);
}
