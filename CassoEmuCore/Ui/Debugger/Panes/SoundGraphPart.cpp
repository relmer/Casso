#include "Pch.h"

#include "Ui/Debugger/Panes/SoundGraphPart.h"

#include "Ui/Debugger/Panes/LogLanes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoundGraphPart::AddLanes
//
////////////////////////////////////////////////////////////////////////////////

void SoundGraphPart::AddLanes (
    const Rows             & rows,
    uint64_t                 before,
    uint64_t                 first,
    uint64_t                 last,
    std::vector<CommLane>  & outLanes,
    std::vector<bool>      & outShown)
{
    (void) outShown;

    SoundLanes::Build (rows, (m_sounds != nullptr) ? *m_sounds : SoundLogGrouper(), before, first, last, outLanes);
}
