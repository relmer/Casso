#include "Pch.h"

#include "CassoLink/Diagnostics/ErrorPattern.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ErrorPattern::Find
//
////////////////////////////////////////////////////////////////////////////////

ErrorPattern ErrorPattern::Find (const ReadTestData & data)
{
    ErrorPattern             pattern;
    TrackAngles::TurnList    turns      = TrackAngles::GetTurns (data.angles, data.pitch);
    ReadCounts               counts     = data.GetCounts();
    ReadClass                errorClass = counts.unreadable > 0 ? ReadClass::Unreadable : ReadClass::Weak;
    std::vector<Error>       errors;
    std::vector<ErrorArea>   groups;
    int                      groupCount = 0;
    int                      ringErrors = 0;



    pattern.m_isWeak = counts.unreadable == 0;

    for (int track = 0; track < ReadTestData::kTrackCount; track++)
    {
        int  onTrack = 0;

        for (int sector = 0; sector < ReadTestData::kSectorsPerTrack; sector++)
        {
            if (data.GetClass (track, sector) == errorClass)
            {
                errors.push_back ({ track, TrackAngles::Wrap (turns[(size_t) track] + sector * data.pitch.GetTurn()) });
                onTrack++;
            }
        }

        if (onTrack > 0)
        {
            pattern.m_tracks.push_back (track);
        }

        ringErrors += onTrack >= kRingSectors ? onTrack : 0;
    }

    for (size_t at = 0; at < errors.size(); at++)
    {
        if (errors[at].group < 0)
        {
            FillGroup (errors, at, groupCount++);
        }
    }

    for (int group = 0; group < groupCount; group++)
    {
        std::vector<Error>  members;

        std::copy_if (errors.begin(), errors.end(), std::back_inserter (members), [group] (const Error & each) { return each.group == group; });
        groups.push_back (MakeArea (members));
    }

    //  A group near a line joins it, so its area is made again from both.
    for (int line = 0; line < groupCount; line++)
    {
        for (int other = 0; other < groupCount && IsLine (groups[(size_t) line]); other++)
        {
            bool                isNear  = other != line && groups[(size_t) other].count > 0 && AreNear (groups[(size_t) line], groups[(size_t) other]);
            std::vector<Error>  members;

            if (!isNear)
            {
                continue;
            }

            for (Error & each : errors)
            {
                each.group = each.group == other ? line : each.group;
            }

            std::copy_if (errors.begin(), errors.end(), std::back_inserter (members), [line] (const Error & each) { return each.group == line; });

            groups[(size_t) line]  = MakeArea (members);
            groups[(size_t) other] = ErrorArea();
        }
    }

    std::copy_if (groups.begin(), groups.end(), std::back_inserter (pattern.m_areas), [] (const ErrorArea & each) { return each.count > 0; });

    pattern.m_kind = Classify (pattern.m_areas, (int) errors.size(), ringErrors);

    return pattern;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ErrorPattern::FillGroup
//
//  Every error that is near one of the group is in the group.
//
////////////////////////////////////////////////////////////////////////////////

void ErrorPattern::FillGroup (std::vector<Error> & ioErrors, size_t from, int group)
{
    static constexpr double  kReach  = kSectorReach * kSectorTurn;
    std::vector<size_t>      waiting { from };



    ioErrors[from].group = group;

    while (!waiting.empty())
    {
        size_t  at = waiting.back();

        waiting.pop_back();

        for (size_t other = 0; other < ioErrors.size(); other++)
        {
            bool  isClose = std::abs (ioErrors[other].track - ioErrors[at].track) <= kTrackReach
                         && std::abs (TrackAngles::GetDifference (ioErrors[at].turn, ioErrors[other].turn)) <= kReach;

            if (ioErrors[other].group < 0 && isClose)
            {
                ioErrors[other].group = group;
                waiting.push_back (other);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ErrorPattern::MakeArea
//
//  The part of the turn is the one left when the widest gap between two
//  sectors is taken out.
//
////////////////////////////////////////////////////////////////////////////////

ErrorArea ErrorPattern::MakeArea (std::vector<Error> errors)
{
    ErrorArea  area;
    double     widest = -1.0;



    if (errors.empty())
    {
        return area;
    }

    std::sort (errors.begin(), errors.end(), [] (const Error & left, const Error & right) { return left.turn < right.turn; });

    area.count      = (int) errors.size();
    area.firstTrack = std::min_element (errors.begin(), errors.end(), [] (const Error & left, const Error & right) { return left.track < right.track; })->track;
    area.lastTrack  = std::max_element (errors.begin(), errors.end(), [] (const Error & left, const Error & right) { return left.track < right.track; })->track;

    for (size_t at = 0; at < errors.size(); at++)
    {
        const Error  & next = errors[(at + 1) % errors.size()];
        double         gap  = at + 1 == errors.size() ? next.turn + 1.0 - errors[at].turn : next.turn - errors[at].turn;

        if (gap > widest)
        {
            widest         = gap;
            area.startTurn = next.turn;
        }
    }

    area.sweep = (std::min) (1.0, 1.0 - widest + kSectorTurn);

    return area;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ErrorPattern::AreNear
//
////////////////////////////////////////////////////////////////////////////////

bool ErrorPattern::AreNear (const ErrorArea & line, const ErrorArea & other)
{
    double  after    = TrackAngles::Wrap (other.startTurn - line.startTurn);
    double  gapAfter = after - line.sweep;
    double  gapAhead = 1.0 - after - other.sweep;
    bool    isBeside = other.firstTrack <= line.lastTrack + 1 && other.lastTrack >= line.firstTrack - 1;



    return isBeside && (gapAfter <= kJoinTurn || gapAhead <= kJoinTurn);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ErrorPattern::Classify
//
////////////////////////////////////////////////////////////////////////////////

ErrorKind ErrorPattern::Classify (const std::vector<ErrorArea> & areas, int errors, int ringErrors)
{
    ErrorKind  kind       = ErrorKind::Scattered;
    double     most       = errors * kMostShare;
    int        lineErrors = 0;
    bool       isOneSpot  = areas.size() == 1 && areas[0].GetTrackSpan() < kLineTracks && areas[0].sweep <= kMaxLineSweep;



    for (const ErrorArea & area : areas)
    {
        lineErrors += area.GetTrackSpan() >= kLineTracks && area.sweep <= kMaxLineSweep + kJoinTurn ? area.count : 0;
    }

    if (errors == 0)
    {
        kind = ErrorKind::None;
    }
    else if (ringErrors >= most)
    {
        kind = ErrorKind::Ring;
    }
    else if (isOneSpot)
    {
        kind = ErrorKind::Spot;
    }
    else if (lineErrors >= most)
    {
        kind = ErrorKind::Line;
    }

    return kind;
}





