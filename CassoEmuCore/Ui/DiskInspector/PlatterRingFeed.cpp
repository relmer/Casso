#include "Pch.h"

#include "Ui/DiskInspector/PlatterRingFeed.h"
#include "Devices/Disk/Inspector/DiskAnalysis.h"
#include "Devices/Disk/Inspector/DiskCopy.h"
#include "Ui/DiskInspector/FluxTiming.h"
#include "Ui/DiskInspector/PlatterCells.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterRingFeed::Sent::MakeUnset
//
////////////////////////////////////////////////////////////////////////////////

std::array<int, DiskImage::kQuarterTrackCount> PlatterRingFeed::Sent::MakeUnset()
{
    std::array<int, DiskImage::kQuarterTrackCount>  unset;



    unset.fill (-1);

    return unset;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterRingFeed::Feed
//
//  As HostLink::UpdateRings feeds the main platter, except that a record's
//  levels are out of date when its analysis is another one, and not when it
//  is on a list of changes.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterRingFeed::Feed (const DiskAnalysis & analysis, Cache & inOutCache, PlatterRenderer & renderer, Sent & inOutSent)
{
    const DiskCopy *  copy = analysis.copy.get();



    for (int qt = 0; qt < DiskImage::kQuarterTrackCount; qt++)
    {
        int                              slot    = (copy != nullptr) ? copy->playedSlot[qt] : -1;
        bool                             damaged = copy != nullptr && slot < 0 && copy->mappedSlot[qt] >= 0 && copy->IsSlotDamaged (copy->mappedSlot[qt]);
        const TrackAnalysis            * track   = (slot >= 0 && slot < static_cast<int> (analysis.tracks.size())) ? analysis.tracks[static_cast<size_t> (slot)].get() : nullptr;
        PlatterRingState                 state   = (slot < 0) ? (damaged ? PlatterRingState::Damaged : PlatterRingState::Nothing) : (track == nullptr) ? PlatterRingState::Pending : PlatterRingState::Data;
        const PlatterRenderer::Levels  * levels  = nullptr;

        if (state == PlatterRingState::Data && inOutCache.source[static_cast<size_t> (slot)] != track)
        {
            BuildLevels (*track, slot, inOutCache);
        }

        levels = (state == PlatterRingState::Data) ? inOutCache.levels[static_cast<size_t> (slot)].get() : nullptr;

        if (inOutSent.state[static_cast<size_t> (qt)] == static_cast<int> (state) && inOutSent.levels[static_cast<size_t> (qt)] == levels)
        {
            continue;
        }

        inOutSent.state[static_cast<size_t> (qt)]  = static_cast<int> (state);
        inOutSent.levels[static_cast<size_t> (qt)] = levels;

        if (state == PlatterRingState::Data)
        {
            renderer.SetRing (qt, state, inOutCache.levels[static_cast<size_t> (slot)], inOutCache.timing[static_cast<size_t> (slot)], PlatterCells::IsEchoRing (copy->playedSlot, qt),
                              inOutCache.edges[static_cast<size_t> (slot)]);
        }
        else
        {
            renderer.SetRing (qt, state, nullptr);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterRingFeed::BuildLevels
//
////////////////////////////////////////////////////////////////////////////////

void PlatterRingFeed::BuildLevels (const TrackAnalysis & track, int slot, Cache & inOutCache)
{
    auto          levels = std::make_shared<PlatterRenderer::Levels>();
    auto          edges  = std::make_shared<PlatterRenderer::Levels> (1);
    vector<Byte>  cells;



    PlatterCells::BuildCells  (track, cells);
    PlatterCells::BuildEdges  (track, cells, (*edges)[0]);
    PlatterCells::MapToTime   (track, cells);
    PlatterCells::BuildLevels (cells, *levels);

    inOutCache.levels[static_cast<size_t> (slot)] = levels;
    inOutCache.edges[static_cast<size_t> (slot)]  = edges;
    inOutCache.timing[static_cast<size_t> (slot)] = nullptr;
    inOutCache.source[static_cast<size_t> (slot)] = &track;

    if (track.framed.isFlux)
    {
        auto  timing = std::make_shared<PlatterRenderer::Levels>();

        FluxTiming::BuildDeviations (track, cells);
        PlatterCells::MapToTime     (track, cells);
        FluxTiming::BuildLevels     (cells, *timing);
        inOutCache.timing[static_cast<size_t> (slot)] = timing;
    }
}
