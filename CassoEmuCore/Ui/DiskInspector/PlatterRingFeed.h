#pragma once

#include "Pch.h"

#include "Devices/Disk/DiskImage.h"
#include "Ui/DiskInspector/PlatterRenderer.h"

struct DiskAnalysis;
struct TrackAnalysis;





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterRingFeed
//
//  A platter's rings from an analysis: each record's levels built once for
//  each analysis of it, and a ring set on the renderer only when what it
//  draws changes. For a platter other than the inspector's main one, such
//  as the second image's or a small one while comparing.
//
////////////////////////////////////////////////////////////////////////////////

class PlatterRingFeed
{
public:
    using LevelsPtr = std::shared_ptr<const PlatterRenderer::Levels>;

    //  Each record's levels and the analysis of the record they were built
    //  from. A cache can be shared by the platters of one analysis.
    struct Cache
    {
        std::array<LevelsPtr, DiskImage::kQuarterTrackCount>              levels;
        std::array<LevelsPtr, DiskImage::kQuarterTrackCount>              timing;
        std::array<LevelsPtr, DiskImage::kQuarterTrackCount>              edges;
        std::array<const TrackAnalysis *, DiskImage::kQuarterTrackCount>  source = {};
    };

    //  What each ring of one renderer was last set to.
    struct Sent
    {
        std::array<const PlatterRenderer::Levels *, DiskImage::kQuarterTrackCount>  levels = {};
        std::array<int, DiskImage::kQuarterTrackCount>                              state  = MakeUnset();

        static std::array<int, DiskImage::kQuarterTrackCount>  MakeUnset ();
    };

    //  Sets the renderer's rings for the analysis. A record not yet analyzed
    //  is drawn as pending.
    static void  Feed  (const DiskAnalysis & analysis, Cache & inOutCache, PlatterRenderer & renderer, Sent & inOutSent);

    //  Clears the record of rings set, so the next Feed sets them all, as for
    //  a renderer whose disk changed.
    static void  Reset (Sent & inOutSent) { inOutSent = Sent(); }

private:
    static void  BuildLevels (const TrackAnalysis & track, int slot, Cache & inOutCache);
};
