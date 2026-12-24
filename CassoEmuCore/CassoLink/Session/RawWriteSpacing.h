#pragma once

#include "Pch.h"

struct RawWriteArcPlan;
struct RawWriteTrack;





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteSpacing
//
//  The tracks of a raw write that are too close together for a normal drive.
//  A write a quarter or a half track from an earlier one destroys the earlier
//  one. Tracks three quarters of a track apart can both be read.
//
//  Every track that isn't part of a plan is written all the way around, blank
//  stretches included, so two of them overlap wherever their data is in the
//  turn. Arcs of a plan are placed by angle, and RawWriteArcs finds the ones
//  that overlap.
//
////////////////////////////////////////////////////////////////////////////////

class RawWriteSpacing
{
public:
    static constexpr int  kReach = 2;      // the quarter tracks to either side of a write that it destroys

    //  A stretch of tracks, by its first and last quarter-track position.
    struct Range
    {
        int   first  = 0;
        int   last   = 0;
        bool  isPair = false;       // no tracks between the first and last
    };

    //  The tracks within kReach of each other where the later write destroys
    //  data, as ranges in order of position. Erases and a plan's arcs aren't
    //  included.
    static void         Find     (const std::vector<RawWriteTrack> & tracks, std::vector<Range> & outRanges);

    //  Adds the positions of a plan that lost an arc to another at the same angle.
    static void         AddPlan  (const RawWriteArcPlan & plan, std::vector<Range> & ioRanges);

    //  One sentence for all of the ranges and that the copy may not work, or
    //  none for no ranges. `unfit`, the message for tracks that don't fit
    //  (RawWriteStream::DescribeUnfitTracks), goes after the ranges and ends
    //  the same way.
    static std::string  Describe (const std::vector<Range> & ranges, const std::string & unfit = {});

private:
    static void         AddRange (const Range & range, std::vector<Range> & ioRanges);
};
