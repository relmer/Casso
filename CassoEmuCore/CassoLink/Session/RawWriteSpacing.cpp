#include "Pch.h"

#include "CassoLink/Session/RawWriteArcs.h"
#include "CassoLink/Session/RawWriteSpacing.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Devices/Disk/DiskImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteSpacing::Find
//
//  Tracks are written in order of position, so of two tracks the lower one is
//  destroyed. They are a pair only when most of it isn't in the one above
//  (RawWriteStream::IsOtherTrack). An image can have one track at several
//  positions, and a misread copy of a whole track beside it.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteSpacing::Find (const std::vector<RawWriteTrack> & tracks, std::vector<Range> & outRanges)
{
    std::map<int, const RawWriteStream *>  written;



    outRanges.clear();

    for (const RawWriteTrack & track : tracks)
    {
        if (track.plan == nullptr && !track.isErase && !track.isMostlyCopy && track.fatPart != FatTrackPart::Erase)
        {
            written[track.position] = &track.stream;
        }
    }

    for (const auto & [position, stream] : written)
    {
        for (int above = position + 1; above <= position + kReach; above++)
        {
            auto  other = written.find (above);

            if (other != written.end() && RawWriteStream::IsOtherTrack (*stream, other->second, nullptr))
            {
                AddRange ({ position, above, true }, outRanges);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteSpacing::AddPlan
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteSpacing::AddPlan (const RawWriteArcPlan & plan, std::vector<Range> & ioRanges)
{
    AddRange ({ plan.positions.front(), plan.positions.back(), plan.positions.size() == 2 }, ioRanges);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteSpacing::AddRange
//
//  Ranges within kReach of each other are joined into one.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteSpacing::AddRange (const Range & range, std::vector<Range> & ioRanges)
{
    Range  joined = range;



    for (const Range & other : ioRanges)
    {
        if (other.first <= joined.last + kReach && joined.first <= other.last + kReach)
        {
            joined.isPair = joined.isPair && other.isPair && joined.first == other.first && joined.last == other.last;
            joined.first  = std::min (joined.first, other.first);
            joined.last   = std::max (joined.last,  other.last);
        }
    }

    std::erase_if (ioRanges, [&joined] (const Range & other) { return other.first >= joined.first && other.last <= joined.last; });

    ioRanges.insert (std::ranges::upper_bound (ioRanges, joined.first, {}, &Range::first), joined);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteSpacing::Describe
//
//  As "Tracks 15.75 and 16 have data closer together than a normal drive can
//  write. This copy may not work.", "Tracks 2 to 3 have ..." or "Tracks 2 to
//  3, 7 to 8.5, and 15.75 to 16 have ...".
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWriteSpacing::Describe (const std::vector<Range> & ranges, const std::string & unfit)
{
    double       perTrack = DiskImage::kQuarterTracksPerWholeTrack;
    std::string  list;



    for (size_t each = 0; each < ranges.size(); each++)
    {
        const char  * pszBetween = ranges.size() == 1 && ranges[each].isPair ? "and" : "to";
        const char  * pszComma   = ranges.size() > 2 ? ", " : " ";

        list += each == 0 ? "" : pszComma;
        list += each > 0 && each + 1 == ranges.size() ? "and " : "";
        list += std::format ("{:g} {} {:g}", ranges[each].first / perTrack, pszBetween, ranges[each].last / perTrack);
    }

    return list.empty() ? unfit : std::format ("Tracks {} have data closer together than a normal drive can write. {}", list, unfit.empty() ? "This copy may not work." : unfit);
}





