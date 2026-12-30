#include "Pch.h"

#include "CassoLink/Host/BlockOrderTuner.h"
#include "CassoLink/CassoLinkHost.h"
#include "Devices/Floppy35/Disk35Zones.h"
#include "Devices/Floppy35/Gcr35Track.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockOrderTuner::GetOrder
//
//  The unit's fastest step, or the next one with no time yet for a run of
//  kMinTrialBlocks or more, or the likeliest for a shorter run.
//
////////////////////////////////////////////////////////////////////////////////

BlockOrderTuner::Order BlockOrderTuner::GetOrder (const CassoLinkBlockDevice & device, uint32_t first, Byte count, Direction direction)
{
    Order  order;
    Byte   step = kSteps[0];



    if (count < 2 || count > device.runBlocks)
    {
        return order;
    }

    {
        const Unit  & unit    = m_units[Key { device.slot, device.unit, direction }];
        auto          untimed = std::ranges::find (unit.usPerBlock, 0);



        if (unit.chosen != 0)
        {
            step = unit.chosen;
        }
        else if (unit.isStarted && count >= kMinTrialBlocks && untimed != unit.usPerBlock.end())
        {
            step = kSteps[untimed - unit.usPerBlock.begin()];
        }
    }

    order.blocks = MakeOrder (first, count, device.blocks, step);
    order.step   = order.blocks.empty() ? 0 : step;

    return order;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockOrderTuner::Record
//
//  A run's time at its step, averaged with the step's time so far, and the
//  fastest step once each has a time. A step that is ready for the next
//  sector only just in time can be fast in its trial and slow in later runs,
//  and its average then passes another step's. A unit's first run, a run with
//  no order, and one shorter than kMinTrialBlocks have no time.
//
////////////////////////////////////////////////////////////////////////////////

void BlockOrderTuner::Record (const CassoLinkBlockDevice & device, Byte count, Direction direction, Byte step, uint64_t runUs)
{
    auto  used = std::ranges::find (kSteps, step);



    if (used == kSteps.end())
    {
        return;
    }

    {
        Unit  & unit    = m_units[Key { device.slot, device.unit, direction }];
        bool    isTimed = unit.isStarted && count >= kMinTrialBlocks;



        unit.isStarted = true;

        if (isTimed)
        {
            uint64_t  & average = unit.usPerBlock[used - kSteps.begin()];
            uint64_t    latest  = std::max<uint64_t> (1, runUs / count);

            average = average == 0 ? latest : (average + latest + 1) / 2;

            if (std::ranges::find (unit.usPerBlock, 0) == unit.usPerBlock.end())
            {
                unit.chosen = kSteps[std::ranges::min_element (unit.usPerBlock) - unit.usPerBlock.begin()];
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockOrderTuner::MakeOrder
//
//  From the run's first block, each next one is the block left whose sector
//  comes round first, starting step sectors after the last one. The blocks of
//  one side come ahead of the other's, as the sides are formatted apart, and
//  their sectors may not line up.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> BlockOrderTuner::MakeOrder (uint32_t first, Byte count, uint32_t blocks, Byte step)
{
    Disk35Place        start;
    Disk35Place        end;
    bool               isOneTrack = count > 0 && Disk35Zones::TryGetPlace (first, blocks, start) && Disk35Zones::TryGetPlace (first + count - 1, blocks, end) && start.track == end.track;
    std::vector<Byte>  order;
    std::vector<bool>  isTaken (count, false);
    std::vector<int>   placeOf;
    int                sectors    = 0;
    int                earliest   = 0;



    if (!isOneTrack)
    {
        return order;
    }

    sectors = Gcr35Track::GetSectorsPerTrack (start.track);
    placeOf.resize (sectors);

    for (int place = 0; int sector : Gcr35Track::GetInterleave (sectors))
    {
        placeOf[sector] = place++;
    }

    earliest = placeOf[(first - start.firstOfTrack) % sectors];

    while (order.size() < count)
    {
        size_t  best     = 0;
        int     bestSide = INT_MAX;
        int     bestWait = INT_MAX;

        for (size_t each = 0; each < count; each++)
        {
            int  sector = (int) (first - start.firstOfTrack + each);
            int  side   = sector / sectors;
            int  wait   = (placeOf[sector % sectors] - earliest + sectors) % sectors;

            if (!isTaken[each] && std::tie (side, wait) < std::tie (bestSide, bestWait))
            {
                best     = each;
                bestSide = side;
                bestWait = wait;
            }
        }

        isTaken[best] = true;
        order.push_back ((Byte) best);
        earliest = (earliest + bestWait + step) % sectors;
    }

    return order;
}
