#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAngle
//
//  The angle between a track and the one before it, as the disk scan module
//  timed it (DiskScan.s, dsangle): the sector whose address field was read on
//  the track before, the sector of the first one read after the step, and the
//  nibbles from the end of the step to that field.
//
////////////////////////////////////////////////////////////////////////////////

struct TrackAngle
{
    static constexpr Byte    kNotTimed    = 0xFF;
    static constexpr size_t  kEncodedSize = 4;

    Byte  fromSector = kNotTimed;
    Byte  toSector   = 0;
    Word  nibbles    = 0;

    bool               IsTimed () const { return fromSector < NibbleFormat::kSectorsPerTrack && toSector < NibbleFormat::kSectorsPerTrack; }
    void               Encode  (std::span<Byte> outBytes) const;
    static TrackAngle  Decode  (std::span<const Byte> bytes);
};





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAngles
//
//  Where each track's sector 0 is around the disk, as a fraction of a turn
//  from track 0's, in the direction the sectors pass the head.
//
//  The step between two tracks always takes kStepCycles, so the time between
//  the two address fields is that plus 32 cycles a nibble, and the disk turned
//  by that much between them. A pair of tracks that wasn't timed is given the
//  median angle of the pairs that were, since a disk formatted in one pass
//  has about the same angle between every two tracks.
//
////////////////////////////////////////////////////////////////////////////////

class TrackAngles
{
public:
    static constexpr int     kTrackCount        = NibbleFormat::kTrackCount;
    static constexpr double  kStepCycles        = 51200.0;
    static constexpr double  kCyclesPerNibble   = 32.0;
    static constexpr double  kCyclesPerTurn     = 204545.0;

    //  Each entry is the angle from the track before it, so the first isn't
    //  used.
    using AngleList = std::array<TrackAngle, kTrackCount>;
    using TurnList  = std::array<double, kTrackCount>;

    static double    GetTurnBetween (const TrackAngle & angle);
    static TurnList  GetTurns       (const AngleList & angles);
    static int       CountTimed     (const AngleList & angles);

    //  A turn from 0 up to 1, and the shorter way from one turn to another,
    //  from -0.5 to 0.5.
    static double    Wrap           (double turn);
    static double    GetDifference  (double from, double to);
};

