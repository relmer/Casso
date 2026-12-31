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
//  SectorPitch::IsTimed
//
//  A count from a damaged track can be anything, so one that no format has isn't
//  used.
//
////////////////////////////////////////////////////////////////////////////////

bool SectorPitch::IsTimed() const
{
    double  turn = GetCountedTurn();



    return turn >= kMinTurn && turn <= kMaxTurn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorPitch::GetTurn
//
////////////////////////////////////////////////////////////////////////////////

double SectorPitch::GetTurn() const
{
    return IsTimed() ? GetCountedTurn() : kEvenTurn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorPitch::Encode
//
//  As the module sends it, high bytes first. The first byte is
//  TrackAngle::kNotTimed when the sectors weren't counted.
//
////////////////////////////////////////////////////////////////////////////////

void SectorPitch::Encode (std::span<Byte> outBytes) const
{
    if (outBytes.size() >= TrackAngle::kEncodedSize)
    {
        outBytes[0] = IsTimed() ? (Byte) (halfNibbles >> 8) : TrackAngle::kNotTimed;
        outBytes[1] = (Byte) (halfNibbles & 0xFF);
        outBytes[2] = (Byte) (turnNibbles >> 8);
        outBytes[3] = (Byte) (turnNibbles & 0xFF);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorPitch::Decode
//
////////////////////////////////////////////////////////////////////////////////

SectorPitch SectorPitch::Decode (std::span<const Byte> bytes)
{
    SectorPitch  pitch;



    if (bytes.size() >= TrackAngle::kEncodedSize && bytes[0] != TrackAngle::kNotTimed)
    {
        pitch.halfNibbles = (Word) ((bytes[0] << 8) | bytes[1]);
        pitch.turnNibbles = (Word) ((bytes[2] << 8) | bytes[3]);
    }

    return pitch;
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

double TrackAngles::GetTurnBetween (const TrackAngle & angle, const SectorPitch & pitch)
{
    double  elapsed = (kStepCycles + (double) angle.nibbles * kCyclesPerNibble) / kCyclesPerTurn;
    double  sectors = ((int) angle.fromSector - (int) angle.toSector) * pitch.GetTurn();



    return Wrap (elapsed + sectors);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAngles::GetTurns
//
////////////////////////////////////////////////////////////////////////////////

TrackAngles::TurnList TrackAngles::GetTurns (const AngleList & angles, const SectorPitch & pitch)
{
    TurnList             turns  = {};
    std::vector<double>  timed;
    double               median = 0.0;



    for (int track = 1; track < kTrackCount; track++)
    {
        if (angles[(size_t) track].IsTimed())
        {
            timed.push_back (GetDifference (0.0, GetTurnBetween (angles[(size_t) track], pitch)));
        }
    }

    median = GetMedian (timed);

    for (int track = 1; track < kTrackCount; track++)
    {
        double  between = angles[(size_t) track].IsTimed() ? GetTurnBetween (angles[(size_t) track], pitch) : median;

        turns[(size_t) track] = Wrap (turns[(size_t) track - 1] + between);
    }

    return turns;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAngles::GetTurnsSoFar
//
//  A track that wasn't timed, before the first timed pair, has no angle to use
//  and is at the angle of the track before it.
//
////////////////////////////////////////////////////////////////////////////////

TrackAngles::TurnList TrackAngles::GetTurnsSoFar (const AngleList & angles, const SectorPitch & pitch)
{
    TurnList             turns = {};
    std::vector<double>  timed;
    int                  last  = 0;



    for (int track = 1; track < kTrackCount; track++)
    {
        last = angles[(size_t) track].IsTimed() ? track : last;
    }

    for (int track = 1; track <= last; track++)
    {
        double  between = GetMedian (timed);

        if (angles[(size_t) track].IsTimed())
        {
            between = GetTurnBetween (angles[(size_t) track], pitch);
            timed.push_back (GetDifference (0.0, between));
        }

        turns[(size_t) track] = Wrap (turns[(size_t) track - 1] + between);
    }

    return turns;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrackAngles::GetMedian
//
////////////////////////////////////////////////////////////////////////////////

double TrackAngles::GetMedian (std::vector<double> turns)
{
    std::sort (turns.begin(), turns.end());

    return turns.empty() ? 0.0 : turns[turns.size() / 2];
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





