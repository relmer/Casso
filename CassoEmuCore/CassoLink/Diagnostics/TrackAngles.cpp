#include "Pch.h"

#include "CassoLink/Diagnostics/TrackAngles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAngle::Encode
//
////////////////////////////////////////////////////////////////////////////////

void TrackAngle::Encode (std::span<Byte> outBytes) const
{
    if (outBytes.size() >= kEncodedSize)
    {
        outBytes[0] = fromSector;
        outBytes[1] = toSector;
        outBytes[2] = (Byte) (nibbles & 0xFF);
        outBytes[3] = (Byte) (nibbles >> 8);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAngle::Decode
//
////////////////////////////////////////////////////////////////////////////////

TrackAngle TrackAngle::Decode (std::span<const Byte> bytes)
{
    TrackAngle  angle;



    if (bytes.size() >= kEncodedSize)
    {
        angle.fromSector = bytes[0];
        angle.toSector   = bytes[1];
        angle.nibbles    = (Word) (bytes[2] | (bytes[3] << 8));
    }

    return angle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAngles::GetTurnBetween
//
//  How far sector 0 of the new track is from sector 0 of the old one. Sector
//  `fromSector` was under the head at the start of the step, and `toSector`
//  after it.
//
////////////////////////////////////////////////////////////////////////////////

double TrackAngles::GetTurnBetween (const TrackAngle & angle)
{
    double  elapsed = (kStepCycles + (double) angle.nibbles * kCyclesPerNibble) / kCyclesPerTurn;
    double  sectors = (double) ((int) angle.fromSector - (int) angle.toSector) / NibbleFormat::kSectorsPerTrack;



    return Wrap (elapsed + sectors);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAngles::GetTurns
//
////////////////////////////////////////////////////////////////////////////////

TrackAngles::TurnList TrackAngles::GetTurns (const AngleList & angles)
{
    TurnList             turns  = {};
    std::vector<double>  timed;
    double               median = 0.0;



    for (int track = 1; track < kTrackCount; track++)
    {
        if (angles[(size_t) track].IsTimed())
        {
            timed.push_back (GetDifference (0.0, GetTurnBetween (angles[(size_t) track])));
        }
    }

    if (!timed.empty())
    {
        std::sort (timed.begin(), timed.end());
        median = timed[timed.size() / 2];
    }

    for (int track = 1; track < kTrackCount; track++)
    {
        double  between = angles[(size_t) track].IsTimed() ? GetTurnBetween (angles[(size_t) track]) : median;

        turns[(size_t) track] = Wrap (turns[(size_t) track - 1] + between);
    }

    return turns;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAngles::CountTimed
//
////////////////////////////////////////////////////////////////////////////////

int TrackAngles::CountTimed (const AngleList & angles)
{
    return (int) std::count_if (angles.begin() + 1, angles.end(), [] (const TrackAngle & each) { return each.IsTimed(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAngles::Wrap
//
////////////////////////////////////////////////////////////////////////////////

double TrackAngles::Wrap (double turn)
{
    double  wrapped = turn - std::floor (turn);



    return wrapped >= 1.0 ? 0.0 : wrapped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAngles::GetDifference
//
////////////////////////////////////////////////////////////////////////////////

double TrackAngles::GetDifference (double from, double to)
{
    static constexpr double  kHalfTurn  = 0.5;
    double                   difference = Wrap (to - from);



    return difference > kHalfTurn ? difference - 1.0 : difference;
}





