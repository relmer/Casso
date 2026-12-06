#include "Pch.h"

#include "CassoLink/Host/BlockStrideTuner.h"
#include "CassoLink/CassoLinkHost.h"
#include "Devices/Floppy35/Disk35Zones.h"
#include "Devices/Floppy35/Gcr35Track.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStrideTuner::TryGetKey
//
//  A zone is the tracks with the same sectors to a side. False for a module
//  that sends each block as it reads it, or a block that isn't on a 400K or
//  800K disk.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockStrideTuner::TryGetKey (const CassoLinkBlockDevice & device, uint32_t first, Key & outKey)
{
    Disk35Place  place;
    bool         found = device.runBlocks != 0 && Disk35Zones::TryGetPlace (first, device.blocks, place);



    if (found)
    {
        outKey = Key { device.slot, device.unit, place.track / Gcr35Track::kTracksPerZone };
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStrideTuner::GetStride
//
//  The zone's fastest stride, or the next one with no time yet for a run of
//  kMinTrialBlocks or more.
//
////////////////////////////////////////////////////////////////////////////////

Byte BlockStrideTuner::GetStride (const CassoLinkBlockDevice & device, uint32_t first, Byte count)
{
    Key   key;
    Byte  stride = 1;



    if (!TryGetKey (device, first, key))
    {
        return stride;
    }

    {
        Zone  & zone = m_zones[key];



        if (zone.chosen != 0)
        {
            stride = zone.chosen;
        }
        else if (count >= kMinTrialBlocks)
        {
            for (Byte each = 1; each <= kMaxStride; each++)
            {
                if (zone.usPerBlock[each] == 0)
                {
                    stride = each;
                    break;
                }
            }
        }
    }

    return stride;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStrideTuner::Record
//
//  A run's time at its stride, and the fastest stride once each has a time.
//  A run in a zone with a fastest stride, or shorter than kMinTrialBlocks,
//  has no effect.
//
////////////////////////////////////////////////////////////////////////////////

void BlockStrideTuner::Record (const CassoLinkBlockDevice & device, uint32_t first, Byte count, Byte stride, uint64_t readUs)
{
    Key   key;
    Byte  best = 1;



    if (!TryGetKey (device, first, key) || count < kMinTrialBlocks || stride == 0 || stride > kMaxStride)
    {
        return;
    }

    {
        Zone  & zone = m_zones[key];



        if (zone.chosen != 0)
        {
            return;
        }

        zone.usPerBlock[stride] = std::max<uint64_t> (1, readUs / count);

        for (Byte each = 1; each <= kMaxStride; each++)
        {
            if (zone.usPerBlock[each] == 0)
            {
                return;
            }

            if (zone.usPerBlock[each] < zone.usPerBlock[best])
            {
                best = each;
            }
        }

        zone.chosen = best;
    }
}
