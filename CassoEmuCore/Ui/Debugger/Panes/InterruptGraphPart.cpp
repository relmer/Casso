#include "Pch.h"

#include "Ui/Debugger/Panes/InterruptGraphPart.h"

#include "Ui/Debugger/Panes/InterruptLanes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptGraphPart::AddLanes
//
////////////////////////////////////////////////////////////////////////////////

void InterruptGraphPart::AddLanes (
    const Rows             & rows,
    uint64_t                 before,
    uint64_t                 first,
    uint64_t                 last,
    std::vector<CommLane>  & outLanes,
    std::vector<bool>      & outShown)
{
    std::optional<CommGraphNavigator::Range>  region = GetNavigator().GetRegion();



    (void) outShown;

    if (m_timeline == nullptr || rows.empty())
    {
        return;
    }

    InterruptLanes::Build (rows, *m_timeline, before, first, last, outLanes);

    for (CommLane & lane : outLanes)
    {
        if (region.has_value() && lane.name == InterruptLanes::kHandlerLane)
        {
            lane.label = InterruptLanes::GetHandlerLabel (*m_timeline, region->first, region->second);
        }
    }
}
