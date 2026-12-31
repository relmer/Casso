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
//  SectorPitch
//
//  How far apart a track's sectors are, as the disk scan module counted it
//  (DiskScan.s, dspitch): the nibbles from sector 0 to sector 8, and in a whole
//  turn. On a formatted track the gap between the last sector and the first is
//  of another size, so the sectors aren't a sixteenth of a turn apart. A disk
//  whose sectors weren't counted has kEvenTurn.
//
////////////////////////////////////////////////////////////////////////////////

struct SectorPitch
{
    static constexpr double  kEvenTurn = 1.0 / NibbleFormat::kSectorsPerTrack;

    Word  halfNibbles = 0;
    Word  turnNibbles = 0;

    //  The part of a turn from one sector to the next.
    double              GetTurn () const;
    bool                IsTimed () const;
    void                Encode  (std::span<Byte> outBytes) const;
    static SectorPitch  Decode  (std::span<const Byte> bytes);

private:
    static constexpr double  kHalfSectors = 8.0;
    static constexpr double  kMinTurn     = 0.055;
    static constexpr double  kMaxTurn     = 0.065;

    double  GetCountedTurn () const { return turnNibbles > 0 ? halfNibbles / kHalfSectors / turnNibbles : 0.0; }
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
//  During a read that median changes with each track, so GetTurnsSoFar uses
//  only the pairs before the one that wasn't timed, and a track after the last
//  timed one is at 0. A track's angle is then the same for the rest of the read.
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

    static double    GetTurnBetween (const TrackAngle & angle, const SectorPitch & pitch);
    static TurnList  GetTurns       (const AngleList & angles, const SectorPitch & pitch);
    static TurnList  GetTurnsSoFar  (const AngleList & angles, const SectorPitch & pitch);
    static int       CountTimed     (const AngleList & angles);

    //  A turn from 0 up to 1, and the shorter way from one turn to another,
    //  from -0.5 to 0.5.
    static double    Wrap           (double turn);
    static double    GetDifference  (double from, double to);

private:
    static double    GetMedian      (std::vector<double> turns);
};

