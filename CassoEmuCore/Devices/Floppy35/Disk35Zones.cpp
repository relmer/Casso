#include "Pch.h"

#include "Devices/Floppy35/Disk35Zones.h"
#include "Devices/Floppy35/Gcr35Track.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetPlace
//
////////////////////////////////////////////////////////////////////////////////

bool Disk35Zones::TryGetPlace (uint32_t block, uint32_t blocks, Disk35Place & outPlace)
{
    int       sides = 0;
    uint32_t  first = 0;



    if (blocks == Gcr35Track::kBlocksOneSide)
    {
        sides = 1;
    }
    else if (blocks == Gcr35Track::kBlocksTwoSides)
    {
        sides = 2;
    }

    if (sides == 0 || block >= blocks)
    {
        return false;
    }

    for (int track = 0; track < Gcr35Track::kTracks; track++)
    {
        uint32_t  sectors = (uint32_t) Gcr35Track::GetSectorsPerTrack (track);
        uint32_t  next    = first + sectors * (uint32_t) sides;

        if (block < next)
        {
            outPlace.track        = track;
            outPlace.side         = (int) ((block - first) / sectors);
            outPlace.firstOfTrack = first;
            outPlace.lastOfSide   = first + sectors * (uint32_t) (outPlace.side + 1) - 1;
            outPlace.lastOfTrack  = next - 1;
            return true;
        }

        first = next;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRunEnd
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Disk35Zones::GetRunEnd (uint32_t first, uint32_t blocks, uint32_t maxRun)
{
    Disk35Place  place;
    uint32_t     end = first + maxRun - 1;



    if (TryGetPlace (first, blocks, place))
    {
        end = place.lastOfTrack - place.firstOfTrack < maxRun ? place.lastOfTrack : place.lastOfSide;
        end = std::min (end, first + maxRun - 1);
    }

    return std::min (end, blocks - 1);
}
