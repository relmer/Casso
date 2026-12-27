#include "Pch.h"

#include "CassoLink/Session/RawWriteArcs.h"
#include "CassoLink/Session/RawWritePass.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/WozLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::Find
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::Find (std::span<const Source> sources, std::vector<RawWriteArcGroup> & outGroups)
{
    std::vector<Turn>   turns;
    std::vector<Match>  matches;
    int                 groups = 0;



    outGroups.clear();

    ListTurns  (sources, turns);
    MatchArcs  (turns, matches);
    GroupTurns (turns, groups);

    for (int group = 0; group < groups; group++)
    {
        outGroups.emplace_back();
        BuildGroup (turns, matches, group, outGroups.back());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::Split
//
//  A blank stretch begins after a byte followed by kBlankZeros zero bits or
//  more, and runs through every byte like it, or with no top bit, that is
//  within kJoinBytes of the one before: a flux image has noise there, and a
//  capture one long run of zero bits. The stream is a turn, so a stretch can
//  run past its end to its start.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::Split (const RawWriteStream & stream, std::vector<RawWriteArc> & outArcs, size_t & outTurn)
{
    SplitWithBlank (stream, kBlankPercent, outArcs, outTurn);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::SplitWithBlank
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::SplitWithBlank (const RawWriteStream & stream, size_t blankPercent, std::vector<RawWriteArc> & outArcs, size_t & outTurn)
{
    using Run = std::pair<size_t, size_t>;

    size_t               count = stream.values.size();
    size_t               blank = 0;
    std::vector<Run>     runs;
    std::vector<Run>     gaps;
    std::vector<size_t>  cellAt (count + 1, 0);



    outArcs.clear();
    outTurn = stream.GetCellCount();

    for (size_t at = 0; at < count; at++)
    {
        cellAt[at + 1] = cellAt[at] + RawWriteStream::kBitsPerByte + stream.zeros[at];

        if (!IsBlank (stream, at))
        {
            continue;
        }

        if (!runs.empty() && at - runs.back().second <= kJoinBytes)
        {
            runs.back().second = at;
        }
        else
        {
            runs.push_back ({ at, at });
        }
    }

    if (runs.empty())
    {
        return;
    }

    if (runs.front().first + count - runs.back().second <= kJoinBytes)
    {
        if (runs.size() == 1)
        {
            return;
        }

        runs.back().second = runs.front().second + count;
        runs.erase (runs.begin());
    }

    //  A run's first byte, when it has its top bit, is the arc's last.
    for (const Run & run : runs)
    {
        size_t  cells = cellAt[run.second % count + 1] + (run.second >= count ? outTurn : 0) - cellAt[run.first];
        size_t  data  = (stream.values[run.first] & kTopBit) != 0 ? RawWriteStream::kBitsPerByte : 0;

        if (cells - data >= kMinGapCells)
        {
            gaps.push_back (run);
            blank += cells - data;
        }
    }

    if (gaps.empty() || blank * kPercent < outTurn * blankPercent)
    {
        return;
    }

    for (size_t i = 0; i < gaps.size(); i++)
    {
        size_t       next  = (i + 1) % gaps.size();
        size_t       from  = gaps[i].second + 1;
        size_t       to    = gaps[next].first + (next <= i ? count : 0);
        bool         ends  = (stream.values[gaps[next].first] & kTopBit) != 0;
        RawWriteArc  arc;

        for (size_t at = from; at < to + (ends ? 1 : 0); at++)
        {
            arc.stream.values.push_back (stream.values[at % count]);
            arc.stream.zeros.push_back  (at == to ? (Byte) 0 : stream.zeros[at % count]);
        }

        if (arc.stream.values.empty())
        {
            continue;
        }

        arc.start = cellAt[from % count];
        arc.cells = arc.stream.GetCellCount();
        outArcs.push_back (std::move (arc));
    }

    std::sort (outArcs.begin(), outArcs.end(), [] (const RawWriteArc & first, const RawWriteArc & second) { return first.start < second.start; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::ListTurns
//
//  The image's distinct streams that have arcs, each with its positions, in
//  order of its first position.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::ListTurns (std::span<const Source> sources, std::vector<Turn> & outTurns)
{
    outTurns.clear();

    for (const Source & source : sources)
    {
        auto  known = std::find_if (outTurns.begin(), outTurns.end(), [&source] (const Turn & turn) { return turn.stream == source.stream; });

        if (known != outTurns.end())
        {
            known->positions.push_back (source.position);
            continue;
        }

        outTurns.emplace_back();
        outTurns.back().stream = source.stream;
        outTurns.back().positions.push_back (source.position);

        Split (*source.stream, outTurns.back().arcs, outTurns.back().cells);

        outTurns.back().arcOf.assign   (outTurns.back().arcs.size(), -1);
        outTurns.back().isWhole.assign (outTurns.back().arcs.size(), false);
    }

    std::erase_if (outTurns, [] (const Turn & turn) { return turn.arcs.empty(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::MatchArcs
//
//  Arcs are taken longest first, so each is compared with the longest arc it
//  can be: all of that arc, a part of it, as a read at the arc's edge has, or
//  another arc. A turn has each arc once.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::MatchArcs (std::vector<Turn> & ioTurns, std::vector<Match> & outMatches)
{
    std::vector<Match>  arcs;



    outMatches.clear();

    for (size_t turn = 0; turn < ioTurns.size(); turn++)
    {
        for (size_t arc = 0; arc < ioTurns[turn].arcs.size(); arc++)
        {
            arcs.push_back ({ turn, arc });
        }
    }

    std::stable_sort (arcs.begin(), arcs.end(), [&ioTurns] (const Match & first, const Match & second)
    {
        return ioTurns[first.turn].arcs[first.arc].stream.values.size() > ioTurns[second.turn].arcs[second.arc].stream.values.size();
    });

    for (const Match & each : arcs)
    {
        Turn                  & turn      = ioTurns[each.turn];
        const RawWriteStream  & stream    = turn.arcs[each.arc].stream;
        double                  bestShare = 0.0;
        size_t                  longest   = 0;
        int                     best      = -1;

        for (size_t match = 0; match < outMatches.size(); match++)
        {
            const RawWriteStream  & other = ioTurns[outMatches[match].turn].arcs[outMatches[match].arc].stream;
            double                  share = 0.0;

            if (std::find (turn.arcOf.begin(), turn.arcOf.end(), (int) match) != turn.arcOf.end())
            {
                continue;
            }

            share = GetSharedPart (stream, other);

            if (share >= kPartShare && share > bestShare)
            {
                bestShare = share;
                best      = (int) match;
            }
        }

        if (best < 0)
        {
            best      = (int) outMatches.size();
            bestShare = 1.0;
            outMatches.push_back (each);
        }

        longest = ioTurns[outMatches[(size_t) best].turn].arcs[outMatches[(size_t) best].arc].stream.values.size();

        turn.arcOf[each.arc]   = best;
        turn.isWhole[each.arc] = bestShare >= kSameShare && (double) stream.values.size() >= kSameLength * (double) longest;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::GroupTurns
//
//  Turns that have an arc in common and are less than a full track apart are
//  one group, and so are the turns each of those is grouped with. A turn
//  grouped with no other isn't in a group.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::GroupTurns (std::vector<Turn> & ioTurns, int & outGroups)
{
    std::vector<size_t>  root (ioTurns.size());
    std::vector<int>     groupOf (ioTurns.size(), -1);
    std::vector<size_t>  members (ioTurns.size(), 0);



    outGroups = 0;

    std::iota (root.begin(), root.end(), (size_t) 0);

    auto  find = [&root] (size_t at)
    {
        while (root[at] != at)
        {
            at = root[at];
        }

        return at;
    };

    for (size_t first = 0; first < ioTurns.size(); first++)
    {
        for (size_t second = first + 1; second < ioTurns.size(); second++)
        {
            bool  shared = false;

            for (int arc : ioTurns[first].arcOf)
            {
                shared = shared || std::find (ioTurns[second].arcOf.begin(), ioTurns[second].arcOf.end(), arc) != ioTurns[second].arcOf.end();
            }

            if (shared && AreNear (ioTurns[first], ioTurns[second]))
            {
                root[find (second)] = find (first);
            }
        }
    }

    for (size_t at = 0; at < ioTurns.size(); at++)
    {
        members[find (at)]++;
    }

    for (size_t at = 0; at < ioTurns.size(); at++)
    {
        size_t  top = find (at);

        if (members[top] < 2)
        {
            continue;
        }

        if (groupOf[top] < 0)
        {
            groupOf[top] = outGroups++;
        }

        ioTurns[at].group = groupOf[top];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::BuildGroup
//
//  The group's turn is that of the stream with the most bytes in whole
//  arcs, and each arc's bytes are those of the group's longest read of it.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::BuildGroup (const std::vector<Turn> & turns, const std::vector<Match> & matches, int group, RawWriteArcGroup & outGroup)
{
    std::vector<size_t>    members;
    std::map<int, size_t>  starts;
    std::set<int>          positions;
    size_t                 reference = 0;
    size_t                 most      = 0;



    for (size_t at = 0; at < turns.size(); at++)
    {
        size_t  bytes = 0;

        if (turns[at].group != group)
        {
            continue;
        }

        for (size_t arc = 0; arc < turns[at].arcs.size(); arc++)
        {
            bytes += turns[at].isWhole[arc] ? turns[at].arcs[arc].stream.values.size() : 0;
        }

        if (members.empty() || bytes > most)
        {
            most      = bytes;
            reference = at;
        }

        members.push_back (at);
        positions.insert (turns[at].positions.begin(), turns[at].positions.end());
    }

    PlaceArcs (turns, members, reference, starts);

    outGroup.turn = turns[reference].cells;
    outGroup.positions.assign (positions.begin(), positions.end());

    for (size_t match = 0; match < matches.size(); match++)
    {
        RawWriteArc  arc;

        for (size_t member : members)
        {
            const Turn  & turn  = turns[member];
            auto          has   = std::find (turn.arcOf.begin(), turn.arcOf.end(), (int) match);
            size_t        index = (size_t) (has - turn.arcOf.begin());

            if (has == turn.arcOf.end())
            {
                continue;
            }

            if (!turn.isWhole[index])
            {
                arc.partPositions.insert (arc.partPositions.end(), turn.positions.begin(), turn.positions.end());
                continue;
            }

            arc.positions.insert (arc.positions.end(), turn.positions.begin(), turn.positions.end());
            arc.reads.push_back ({ turn.positions, turn.arcs[index].stream });

            if (turn.arcs[index].stream.values.size() > arc.stream.values.size())
            {
                arc.stream = turn.arcs[index].stream;
                arc.cells  = turn.arcs[index].cells;
                arc.start  = turn.arcs[index].start * outGroup.turn / turn.cells;
            }
        }

        if (arc.reads.empty())
        {
            continue;
        }

        arc.start = starts.contains ((int) match) ? starts[(int) match] : arc.start;

        std::sort (arc.positions.begin(), arc.positions.end());
        std::sort (arc.partPositions.begin(), arc.partPositions.end());
        outGroup.arcs.push_back (std::move (arc));
    }

    std::sort (outGroup.arcs.begin(), outGroup.arcs.end(), [] (const RawWriteArc & first, const RawWriteArc & second) { return first.start < second.start; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::PlaceArcs
//
//  The reference turn's whole arcs start where they do in it. Another arc is
//  placed from a turn that has all of it and all of an arc already placed:
//  as far after that arc as it is in that turn, as a part of the turn.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::PlaceArcs (const std::vector<Turn> & turns, const std::vector<size_t> & members, size_t reference, std::map<int, size_t> & ioStarts)
{
    const Turn  & first  = turns[reference];
    bool          placed = true;



    for (size_t arc = 0; arc < first.arcs.size(); arc++)
    {
        if (first.isWhole[arc])
        {
            ioStarts[first.arcOf[arc]] = first.arcs[arc].start;
        }
    }

    while (placed)
    {
        placed = false;

        for (size_t member : members)
        {
            const Turn  & turn = turns[member];

            for (size_t arc = 0; arc < turn.arcs.size(); arc++)
            {
                for (size_t known = 0; known < turn.arcs.size(); known++)
                {
                    bool    usable = turn.isWhole[arc] && turn.isWhole[known] && !ioStarts.contains (turn.arcOf[arc]) && ioStarts.contains (turn.arcOf[known]);
                    size_t  after  = usable ? (turn.arcs[arc].start + turn.cells - turn.arcs[known].start) % turn.cells : 0;

                    if (usable)
                    {
                        ioStarts[turn.arcOf[arc]] = (ioStarts[turn.arcOf[known]] + after * first.cells / turn.cells) % first.cells;
                        placed                    = true;
                    }
                }
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::GetSharedPart
//
//  Chunks of sync bytes or of one byte repeated, as arcs begin with, are on
//  every track, so only a chunk with kChunkValues distinct bytes is looked
//  for. An arc with no such chunk is compared by all of its chunks. A chunk
//  is looked for by its bits: an image can have a few bits more or fewer at
//  one place in an arc, as at its seam, and every byte after that differs.
//
////////////////////////////////////////////////////////////////////////////////

double RawWriteArcs::GetSharedPart (const RawWriteStream & arc, const RawWriteStream & other)
{
    std::string       bits      = GetValueBits (arc);
    std::string       otherBits = GetValueBits (other);
    std::string_view  view      = bits;
    size_t            chunks[2] = {};
    size_t            found[2]  = {};



    for (size_t at = 0; at + kChunkBytes <= arc.values.size(); at += kChunkBytes)
    {
        auto            first  = arc.values.begin() + (ptrdiff_t) at;
        std::set<Byte>  values (first, first + (ptrdiff_t) kChunkBytes);
        bool            hit    = otherBits.find (view.substr (at * RawWriteStream::kBitsPerByte, kChunkBytes * RawWriteStream::kBitsPerByte)) != std::string::npos;
        size_t          kind   = values.size() >= kChunkValues ? 0 : 1;

        chunks[kind]++;
        found[kind] += hit ? 1 : 0;
    }

    if (chunks[0] > 0)
    {
        return (double) found[0] / (double) chunks[0];
    }

    return chunks[1] == 0 ? 0.0 : (double) found[1] / (double) chunks[1];
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::GetValueBits
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWriteArcs::GetValueBits (const RawWriteStream & stream)
{
    std::string  bits;



    bits.reserve (stream.values.size() * RawWriteStream::kBitsPerByte);

    for (Byte value : stream.values)
    {
        for (size_t bit = 0; bit < RawWriteStream::kBitsPerByte; bit++)
        {
            bits.push_back (((value >> (RawWriteStream::kBitsPerByte - 1 - bit)) & 1) != 0 ? '1' : '0');
        }
    }

    return bits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::GetTrackShare
//
////////////////////////////////////////////////////////////////////////////////

double RawWriteArcs::GetTrackShare (const RawWriteStream & position, const RawWriteStream & track)
{
    std::vector<Byte>  turns  = track.values;
    size_t             chunks = 0;
    size_t             found  = 0;



    turns.insert (turns.end(), track.values.begin(), track.values.end());

    for (size_t at = 0; at + kChunkBytes <= position.values.size(); at += kChunkBytes * kLeanStep)
    {
        auto  first = position.values.begin() + (ptrdiff_t) at;

        chunks++;
        found += std::search (turns.begin(), turns.end(), first, first + (ptrdiff_t) kChunkBytes) != turns.end() ? 1 : 0;
    }

    return chunks == 0 ? 0.0 : (double) found / (double) chunks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::AreNear
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteArcs::AreNear (const Turn & first, const Turn & second)
{
    for (int position : first.positions)
    {
        for (int other : second.positions)
        {
            if (std::abs (position - other) < kFullTrack)
            {
                return true;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::GetLean
//
////////////////////////////////////////////////////////////////////////////////

double RawWriteArcs::GetLean (std::span<const Source> sources)
{
    std::map<int, const RawWriteStream *>  streams;
    std::vector<RawWriteArc>               arcs;
    size_t                                 turn   = 0;
    double                                 total  = 0.0;
    int                                    tracks = 0;



    for (const Source & source : sources)
    {
        streams[source.position] = source.stream;
    }

    for (const auto & [position, stream] : streams)
    {
        double  sum   = 0.0;
        int     count = 0;

        Split (*stream, arcs, turn);

        if (position % kFullTrack != 0 || !arcs.empty() || turn == 0)
        {
            continue;
        }

        for (int other = position - (kFullTrack - 1); other < position + kFullTrack; other++)
        {
            auto  found = streams.find (other);
            bool  same  = found != streams.end() && (found->second == stream || GetTrackShare (*found->second, *stream) >= kLeanShare);

            sum   += same ? other : 0;
            count += same ? 1 : 0;
        }

        total += sum / count - position;
        tracks++;
    }

    return tracks == 0 ? 0.0 : total / tracks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::Plan
//
//  The arc with the lowest middle goes to the half or whole track nearest
//  it, a whole track when the two are about as near. Each other arc goes as
//  many half tracks above that as its middle is above that arc's, so two
//  arcs a quarter track apart or more are written at different positions
//  whichever way the drive that read them leaned. The half and whole tracks
//  from the group's lowest position to its highest are erased first, so the
//  turn between the arcs has no other data.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteArcs::Plan (const RawWriteArcGroup & group, double lean, RawWriteArcPlan & outPlan)
{
    double               lowest = -1.0;
    int                  anchor = 0;
    int                  whole  = 0;
    int                  half   = 0;
    int                  first  = 0;
    int                  last   = 0;
    std::set<int>        written;
    std::vector<size_t>  found;
    std::vector<bool>    dropped;
    RawWriteArcPlan      rest;



    outPlan           = RawWriteArcPlan();
    outPlan.turn      = group.turn;
    outPlan.lean      = lean;
    outPlan.positions = group.positions;

    for (const RawWriteArc & arc : group.arcs)
    {
        if (IsWritten (arc))
        {
            lowest = lowest < 0.0 ? GetMiddle (arc, lean) : std::min (lowest, GetMiddle (arc, lean));
        }
    }

    if (lowest < 0.0 || group.positions.empty())
    {
        return false;
    }

    //  The half track and the whole track on either side of the lowest
    //  middle. A copy's arc can be trimmed to between the two, and disks are
    //  mastered on whole tracks far more often.
    half   = (int) std::floor (lowest / kHalfTrack) * kHalfTrack;
    whole  = half + kHalfTrack;

    if (half % kFullTrack == 0)
    {
        std::swap (half, whole);
    }

    anchor = std::abs (lowest - whole) <= std::abs (lowest - half) + kWholeBias ? whole : half;

    for (const RawWriteArc & arc : group.arcs)
    {
        RawWriteArcPlan::Arc  planned;
        int                   above   = (int) std::round ((GetMiddle (arc, lean) - lowest) / kHalfTrack) * kHalfTrack;
        int                   nearest = -1;
        size_t                longest = arc.stream.values.size();

        if (!IsWritten (arc))
        {
            continue;
        }

        planned.position = std::clamp (anchor + above, 0, RawWriteStream::kWritablePositions - kHalfTrack);
        planned.start    = arc.start;
        planned.stream   = arc.stream;

        //  The bytes are those read nearest the position they are written
        //  at, of the reads with nearly as many bytes as the longest.
        for (const RawWriteArcRead & read : arc.reads)
        {
            for (int position : read.positions)
            {
                bool  isLong = read.stream.values.size() * kPercent >= longest * kNearlyAll;

                if (isLong && (nearest < 0 || std::abs (position - planned.position) < nearest))
                {
                    nearest        = std::abs (position - planned.position);
                    planned.stream = read.stream;
                }
            }
        }

        planned.cells = planned.stream.GetCellCount();

        found.push_back (arc.positions.size());
        outPlan.arcs.push_back (std::move (planned));
    }

    FindOverwritten (outPlan, found, dropped, outPlan.lost);

    for (size_t at = 0; at < outPlan.arcs.size(); at++)
    {
        if (!dropped[at])
        {
            written.insert (outPlan.arcs[at].position);
            rest.arcs.push_back (std::move (outPlan.arcs[at]));
        }
    }

    outPlan.arcs = std::move (rest.arcs);

    std::stable_sort (outPlan.arcs.begin(), outPlan.arcs.end(), [] (const RawWriteArcPlan::Arc & one, const RawWriteArcPlan::Arc & other) { return one.position < other.position; });

    first = std::min (*written.begin(),  group.positions.front() + group.positions.front() % kHalfTrack);
    last  = std::max (*written.rbegin(), group.positions.back()  - group.positions.back()  % kHalfTrack);

    for (int position = first; position <= last; position += kHalfTrack)
    {
        outPlan.erased.push_back (position);
    }

    return written.size() > 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::FindOverwritten
//
//  Of two arcs at one angle and less than a full track apart, the one found
//  at fewer positions, or the shorter, is dropped: arcs are written at half
//  and whole tracks, and a write can destroy one a half track away. One much
//  shorter than the other is a part of an arc, and is dropped wherever it is
//  found: a read between two arcs mixes them into bytes that match neither.
//  When the one dropped was found at kRealPositions or more it is data on the
//  disk, and the pair is listed.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::FindOverwritten (const RawWriteArcPlan & plan, const std::vector<size_t> & found, std::vector<bool> & outDropped, std::vector<std::pair<int, int>> & outLost)
{
    outDropped.assign (plan.arcs.size(), false);

    for (size_t one = 0; one < plan.arcs.size(); one++)
    {
        for (size_t other = one + 1; other < plan.arcs.size(); other++)
        {
            const RawWriteArcPlan::Arc  & first   = plan.arcs[one];
            const RawWriteArcPlan::Arc  & second  = plan.arcs[other];
            bool                          isPart  = (double) std::min (first.cells, second.cells) < kSameLength * (double) std::max (first.cells, second.cells);
            bool                          isFirst = !isPart && found[one] != found[other] ? found[one] > found[other] : first.cells >= second.cells;
            size_t                        loser   = isFirst ? other : one;

            if (outDropped[one] || outDropped[other] || std::abs (first.position - second.position) >= kFullTrack || !AreAtOneAngle (first, second, plan.turn))
            {
                continue;
            }

            outDropped[loser] = true;

            if (found[loser] >= kRealPositions && first.position != second.position)
            {
                outLost.push_back ({ std::min (first.position, second.position), std::max (first.position, second.position) });
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::GetMiddle
//
////////////////////////////////////////////////////////////////////////////////

double RawWriteArcs::GetMiddle (const RawWriteArc & arc, double lean)
{
    double  total = std::accumulate (arc.positions.begin(), arc.positions.end(), 0.0);



    return arc.positions.empty() ? 0.0 : total / (double) arc.positions.size() - lean;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::IsWritten
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteArcs::IsWritten (const RawWriteArc & arc)
{
    size_t  chunks = 0;
    size_t  worth  = 0;



    for (size_t at = 0; at + kChunkBytes <= arc.stream.values.size(); at += kChunkBytes)
    {
        auto            first  = arc.stream.values.begin() + (ptrdiff_t) at;
        std::set<Byte>  values (first, first + (ptrdiff_t) kChunkBytes);

        chunks++;
        worth += values.size() >= kChunkValues ? 1 : 0;
    }

    return arc.stream.values.size() >= kMinArcBytes && worth * kFillerShare >= chunks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::AreAtOneAngle
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteArcs::AreAtOneAngle (const RawWriteArcPlan::Arc & first, const RawWriteArcPlan::Arc & second, size_t turn)
{
    size_t  after  = (second.start + turn - first.start) % turn;
    size_t  before = (first.start + turn - second.start) % turn;



    return after < first.cells + kMarginCells || before < second.cells + kMarginCells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::PlanImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RawWriteArcs::PlanImage (std::span<const Byte> fileBytes, std::vector<RawWriteArcPlan> & outPlans, std::vector<RawWriteArcGroup> & outGroups)
{
    HRESULT                        hr     = S_OK;
    DiskImage                      image;
    std::vector<Byte>              raw (fileBytes.begin(), fileBytes.end());
    std::map<int, RawWriteStream>  streams;
    std::vector<Source>            sources;
    RawWriteStream                 stream;
    RawWriteArcPlan                plan;
    std::vector<RawWriteArcPlan>   rings;
    std::vector<RawWriteArcPlan>   spirals;
    WozLoader::Description         description;
    double                         lean   = 0.0;
    bool                           varied = false;



    outPlans.clear();
    outGroups.clear();

    hr = WozLoader::Load (raw, image);
    CHR (hr);

    for (int position = 0; position < RawWriteStream::kWritablePositions; position++)
    {
        int  slot = image.ResolveQuarterTrack (position);

        if (slot < 0)
        {
            continue;
        }

        if (!streams.contains (slot) && RawWriteStream::TryFromSlot (image, slot, stream, varied))
        {
            streams[slot] = std::move (stream);
        }

        if (!streams.contains (slot))
        {
            continue;
        }

        sources.push_back ({ position, &streams[slot] });
    }

    Find (sources, outGroups);

    //  The lean compares every track with the positions beside it, so it is
    //  measured only for an image with arcs.
    lean = outGroups.empty() ? 0.0 : GetLean (sources);

    for (const RawWriteArcGroup & group : outGroups)
    {
        if (Plan (group, lean, plan))
        {
            outPlans.push_back (plan);
        }
    }

    //  A ring's plan takes the place of the plans of the arcs found in it.
    PlanRings (sources, rings);

    for (const RawWriteArcPlan & ring : rings)
    {
        std::erase_if (outPlans, [&ring] (const RawWriteArcPlan & other)
        {
            return other.positions.front() <= ring.positions.back() && other.positions.back() >= ring.positions.front();
        });
    }

    outPlans.insert (outPlans.end(), rings.begin(), rings.end());

    //  A spiral's plans take the place of the plans of the arcs found in it.
    WozLoader::Describe (raw, description);

    if (description.synchronized)
    {
        PlanSpirals (sources, GetLean (sources), spirals);
    }

    for (const RawWriteArcPlan & spiral : spirals)
    {
        std::erase_if (outPlans, [&spiral] (const RawWriteArcPlan & other)
        {
            return other.positions.front() <= spiral.positions.back() && other.positions.back() >= spiral.positions.front();
        });
    }

    outPlans.insert (outPlans.end(), spirals.begin(), spirals.end());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::PlanRings
//
//  A sector whose arc ends at sync bytes at one of a ring's positions and at
//  a bad byte at the other is written at the first. Its first byte is counted
//  for that position over every ring, so a ring whose two turns read alike
//  is split the way the others are.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::PlanRings (std::span<const Source> sources, std::vector<RawWriteArcPlan> & outPlans)
{
    std::map<int, const RawWriteStream *>  streams;
    std::vector<Ring>                      rings;
    std::map<Byte, int>                    sides;
    std::map<Byte, size_t>                 seen;
    std::map<Byte, double>                 angles;
    const Ring                           * pattern    = nullptr;
    size_t                                 mostShared = 0;
    RawWriteArcPlan                        plan;



    outPlans.clear();

    for (const Source & source : sources)
    {
        streams[source.position] = source.stream;
    }

    for (const auto & [position, stream] : streams)
    {
        auto  upper = streams.find (position + kHalfTrack);
        Ring  ring;

        if (position % kHalfTrack != 0 || upper == streams.end() || upper->second == stream ||
            streams.contains (position - kHalfTrack) || streams.contains (position + kFullTrack))
        {
            continue;
        }

        ring.position   = position;
        ring.streams[0] = stream;
        ring.streams[1] = upper->second;
        ring.turns[0]   = stream->GetCellCount();
        ring.turns[1]   = upper->second->GetCellCount();

        ListSectors (*stream,        ring.sectors[0]);
        ListSectors (*upper->second, ring.sectors[1]);

        if (ring.sectors[0].empty() || ring.sectors[1].empty())
        {
            continue;
        }

        for (size_t side = 0; side < 2; side++)
        {
            for (Sector & sector : ring.sectors[side])
            {
                size_t  most = sector.good;

                for (const Sector & other : ring.sectors[1 - side])
                {
                    most = other.key == sector.key ? std::max (most, other.good) : most;
                }

                sector.isComplete = sector.good >= kMinArcBytes && sector.good * kPercent >= most * kNearlyAll;
            }
        }

        for (const Sector & lower : ring.sectors[0])
        {
            auto  other = std::find_if (ring.sectors[1].begin(), ring.sectors[1].end(), [&lower] (const Sector & sector) { return sector.key == lower.key; });
            bool  isUp  = other != ring.sectors[1].end() && other->isComplete;

            sides[lower.key] += (lower.isComplete ? -1 : 0) + (isUp ? 1 : 0);
        }

        for (const Sector & upperSector : ring.sectors[1])
        {
            bool  isLow = std::ranges::any_of (ring.sectors[0], [&upperSector] (const Sector & sector) { return sector.key == upperSector.key; });

            sides[upperSector.key] += isLow ? 0 : (upperSector.isComplete ? 1 : 0);
        }

        rings.push_back (std::move (ring));
    }

    //  A ring's sectors are those most rings read all of.
    for (const Ring & ring : rings)
    {
        std::set<Byte>  whole;

        for (size_t side = 0; side < 2; side++)
        {
            for (const Sector & sector : ring.sectors[side])
            {
                if (sector.isComplete)
                {
                    whole.insert (sector.key);
                }
            }
        }

        for (Byte key : whole)
        {
            seen[key]++;
        }
    }

    std::erase_if (sides, [&seen, &rings] (const auto & side) { return seen[side.first] * kHalfTrack < rings.size(); });

    //  The angles of the sectors around a turn, from the ring with the most
    //  read at both positions.
    for (const Ring & ring : rings)
    {
        size_t  shared = 0;

        for (const Sector & sector : ring.sectors[1])
        {
            shared += std::ranges::any_of (ring.sectors[0], [&sector] (const Sector & lower) { return lower.key == sector.key; }) ? 1 : 0;
        }

        if (shared > mostShared)
        {
            mostShared = shared;
            pattern    = &ring;
        }
    }

    if (pattern != nullptr)
    {
        size_t  offset = GetRingOffset (*pattern, angles);

        for (const Sector & upper : pattern->sectors[1])
        {
            angles[upper.key] = (double) ((upper.start * pattern->turns[0] / pattern->turns[1] + offset) % pattern->turns[0]) / (double) pattern->turns[0];
        }

        for (const Sector & lower : pattern->sectors[0])
        {
            angles[lower.key] = (double) lower.start / (double) pattern->turns[0];
        }
    }

    for (const Ring & ring : rings)
    {
        if (TryPlanRing (ring, sides, angles, plan))
        {
            outPlans.push_back (std::move (plan));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::TryPlanRing
//
//  A ring isn't planned when it has no arc at one of its positions, or two
//  arcs at one position and angle.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteArcs::TryPlanRing (const Ring & ring, const std::map<Byte, int> & sides, const std::map<Byte, double> & angles, RawWriteArcPlan & outPlan)
{
    std::vector<RingArc>  arcs;
    std::vector<size_t>   needs;
    size_t                count[2] = {};



    outPlan           = RawWriteArcPlan();
    outPlan.turn      = ring.turns[0];
    outPlan.positions = { ring.position, ring.position + 1, ring.position + kHalfTrack };
    outPlan.erased    = { ring.position, ring.position + kHalfTrack };

    if (!TryListArcs (ring, sides, angles, arcs))
    {
        return false;
    }

    for (const RingArc & each : arcs)
    {
        RawWriteArcPlan::Arc  arc;

        arc.position = ring.position + (int) each.side * kHalfTrack;
        arc.start    = each.start;

        CopyBytes (*ring.streams[each.side], each.first, each.end, arc.stream);

        arc.cells = arc.stream.GetCellCount();
        count[each.side]++;

        outPlan.arcs.push_back (std::move (arc));
        needs.push_back (each.need);
    }

    //  The later of two arcs that overlap in angle can destroy the other from
    //  a half track away, so the ring isn't planned.
    if (!KeepHandoffs (needs, outPlan))
    {
        return false;
    }

    for (size_t one = 0; one < outPlan.arcs.size(); one++)
    {
        for (size_t other = one + 1; other < outPlan.arcs.size(); other++)
        {
            if (outPlan.arcs[one].position == outPlan.arcs[other].position && AreAtOneAngle (outPlan.arcs[one], outPlan.arcs[other], outPlan.turn))
            {
                return false;
            }
        }
    }

    std::stable_sort (outPlan.arcs.begin(), outPlan.arcs.end(), [] (const RawWriteArcPlan::Arc & one, const RawWriteArcPlan::Arc & other)
    {
        return one.position != other.position ? one.position < other.position : one.start < other.start;
    });

    return count[0] > 0 && count[1] > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::KeepHandoffs
//
//  Each arc is cut to end kHandoffCells before the next arc in angle starts,
//  at either position, since a write a half track away can destroy what it
//  passes. An arc isn't cut short of `needs`, its sectors' good bytes: one
//  that can't end in time is added to the plan's crowded, with the next arc's
//  position. False when an arc can't end before the next starts.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteArcs::KeepHandoffs (const std::vector<size_t> & needs, RawWriteArcPlan & ioPlan)
{
    size_t               turn  = ioPlan.turn;
    std::vector<size_t>  order (ioPlan.arcs.size());
    bool                 apart = true;



    if (turn == 0 || order.size() < 2)
    {
        return true;
    }

    std::iota (order.begin(), order.end(), (size_t) 0);
    std::ranges::sort (order, {}, [&ioPlan] (size_t at) { return ioPlan.arcs[at].start; });

    for (size_t i = 0; i < order.size(); i++)
    {
        RawWriteArcPlan::Arc &  arc   = ioPlan.arcs[order[i]];
        RawWriteArcPlan::Arc &  next  = ioPlan.arcs[order[(i + 1) % order.size()]];
        size_t                  room  = (next.start + turn - arc.start) % turn;
        size_t                  limit = room > kHandoffCells ? room - kHandoffCells : 0;

        while (arc.cells > limit && arc.stream.values.size() > needs[order[i]])
        {
            arc.cells -= RawWriteStream::kBitsPerByte + arc.stream.zeros.back();
            arc.stream.values.pop_back();
            arc.stream.zeros.pop_back();
        }

        if (!arc.stream.zeros.empty())
        {
            arc.cells -= arc.stream.zeros.back();
            arc.stream.zeros.back() = 0;
        }

        if (arc.cells > limit)
        {
            ioPlan.crowded.push_back ({ arc.position, next.position });
        }

        apart = apart && arc.cells <= room;
    }

    return apart;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::TryListArcs
//
//  Each sector is written from the read at its position: the two positions
//  can have different sectors with the same first byte. Its arc runs to the
//  next sector's arc in that read or to a bad byte, so a sector after it at
//  the same position makes one arc with it. False for a sector of neither
//  side, or one its position doesn't read.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteArcs::TryListArcs (const Ring & ring, const std::map<Byte, int> & sides, const std::map<Byte, double> & angles, std::vector<RingArc> & outArcs)
{
    size_t                offset = GetRingOffset (ring, angles);
    std::set<Byte>        keys;
    std::vector<RingArc>  sectors;



    outArcs.clear();

    for (size_t side = 0; side < 2; side++)
    {
        for (const Sector & sector : ring.sectors[side])
        {
            keys.insert (sector.key);
        }
    }

    for (Byte key : keys)
    {
        auto     found = sides.find (key);
        int      vote  = found == sides.end() ? 0 : found->second;
        size_t   side  = vote > 0 ? 1 : 0;
        auto     has   = std::find_if (ring.sectors[side].begin(), ring.sectors[side].end(), [key] (const Sector & sector) { return sector.key == key; });
        RingArc  arc;

        //  A first byte that isn't one of the rings' sectors is a bad
        //  stretch's.
        if (found == sides.end())
        {
            continue;
        }

        if (vote == 0 || has == ring.sectors[side].end() || has->good < kMinArcBytes)
        {
            return false;
        }

        size_t  count = ring.streams[side]->values.size();
        auto    lower = std::find_if (ring.sectors[0].begin(), ring.sectors[0].end(), [key] (const Sector & sector) { return sector.key == key; });

        arc.side  = side;
        arc.first = has->first;
        arc.end   = GetArcEnd (*ring.streams[side], ring.sectors[side], sides, *has);
        arc.need  = (has->at + count - has->first) % count + has->good;
        arc.start = side == 0 ? has->start : (has->start * ring.turns[0] / ring.turns[1] + GetLocalOffset (ring, *has, offset)) % ring.turns[0];

        //  An upper sector the lower turn also reads near the same angle goes
        //  at its angle there. An off-center read is stretched unevenly, so
        //  one offset for the whole turn can put a sector a percent of a turn
        //  away from it. A sector with the same first byte farther away is
        //  another sector.
        if (side == 1 && lower != ring.sectors[0].end() && lower->good >= kMinArcBytes && IsSameSector (ring, *lower, *has))
        {
            size_t  apart = (lower->start + ring.turns[0] - arc.start) % ring.turns[0];

            if (std::min (apart, ring.turns[0] - apart) * kPercent < ring.turns[0] * kNearAngle)
            {
                arc.start = lower->start;
            }
        }

        sectors.push_back (arc);
    }

    std::ranges::sort (sectors, {}, &RingArc::start);

    for (const RingArc & sector : sectors)
    {
        size_t  count  = ring.streams[sector.side]->values.size();
        bool    joined = !outArcs.empty() && outArcs.back().side == sector.side && outArcs.back().end % count == sector.first;

        if (!joined)
        {
            outArcs.push_back (sector);
            continue;
        }

        outArcs.back().need = (sector.first + count - outArcs.back().first) % count + sector.need;
        outArcs.back().end  = sector.end + (sector.first < outArcs.back().first ? count : 0);
    }

    //  The last arc of the turn is joined to the first as any other two are.
    if (outArcs.size() > 1 && outArcs.back().side == outArcs.front().side &&
        outArcs.back().end % ring.streams[outArcs.front().side]->values.size() == outArcs.front().first)
    {
        outArcs.back().need  = outArcs.back().end - outArcs.back().first + outArcs.front().need;
        outArcs.back().end  += outArcs.front().end - outArcs.front().first;
        outArcs.erase (outArcs.begin());
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::GetArcEnd
//
//  The byte after a sector's arc: the first of the next sector's arc in the
//  turn, a bad byte before it, or kArcTailBytes past the sector's good bytes,
//  whichever is first. Past the turn's end when the arc wraps. Without the
//  last limit, a read that lacks the next sector, as Lode Runner's track
//  28.5 lacks 9D, runs the arc over that sector at the other position.
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWriteArcs::GetArcEnd (const RawWriteStream & stream, const std::vector<Sector> & sectors, const std::map<Byte, int> & sides, const Sector & sector)
{
    size_t  count = stream.values.size();
    size_t  stop  = sector.at + std::min (count, sector.good + kArcTailBytes);
    size_t  end   = sector.at + 1;



    for (const Sector & other : sectors)
    {
        size_t  after = (other.first + count - sector.at) % count;

        if (other.key != sector.key && sides.contains (other.key) && after > 0)
        {
            stop = std::min (stop, sector.at + after);
        }
    }

    while (end < stop && !IsDirty (stream, end % count))
    {
        end++;
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::CopyBytes
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::CopyBytes (const RawWriteStream & stream, size_t first, size_t end, RawWriteStream & outStream)
{
    size_t  count = stream.values.size();



    outStream = RawWriteStream();

    for (size_t at = first; at < end; at++)
    {
        outStream.values.push_back (stream.values[at % count]);
        outStream.zeros.push_back  (at + 1 == end ? (Byte) 0 : stream.zeros[at % count]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::GetLocalOffset
//
//  The offset of the upper sector with the same bytes at both positions that
//  is nearest before `upper` in the upper turn, or `offset` with none. An
//  off-center read is stretched unevenly, so the offset near a sector places
//  it better than the offset of the whole turn.
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWriteArcs::GetLocalOffset (const Ring & ring, const Sector & upper, size_t offset)
{
    size_t  nearest = ring.turns[1];
    size_t  local   = offset;



    for (const Sector & other : ring.sectors[1])
    {
        size_t  before = (upper.start + ring.turns[1] - other.start) % ring.turns[1];
        auto    lower  = std::find_if (ring.sectors[0].begin(), ring.sectors[0].end(), [&other] (const Sector & sector) { return sector.key == other.key; });

        if (lower == ring.sectors[0].end() || before >= nearest || !IsSameSector (ring, *lower, other))
        {
            continue;
        }

        nearest = before;
        local   = (lower->start + ring.turns[0] - other.start * ring.turns[0] / ring.turns[1] % ring.turns[0]) % ring.turns[0];
    }

    return local;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::IsSameSector
//
//  Whether a lower and an upper sector have the same first kSameBytes bytes,
//  or as many as both read well.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteArcs::IsSameSector (const Ring & ring, const Sector & lower, const Sector & upper)
{
    const RawWriteStream &  low   = *ring.streams[0];
    const RawWriteStream &  high  = *ring.streams[1];
    size_t                  bytes = std::min ({ kSameBytes, lower.good, upper.good });



    for (size_t i = 0; i < bytes; i++)
    {
        if (low.values[(lower.at + i) % low.values.size()] != high.values[(upper.at + i) % high.values.size()])
        {
            return false;
        }
    }

    return bytes >= kSameBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::GetRingOffset
//
//  A ring is aligned by the sectors with the same bytes at both positions.
//  A ring whose two turns have no sector in common is aligned by the angles
//  between sectors, from the ring with the most in common: each pair of a
//  lower and an upper sector has an offset, and the one most others are
//  near is taken.
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWriteArcs::GetRingOffset (const Ring & ring, const std::map<Byte, double> & angles)
{
    size_t               offset = 0;
    size_t               best   = 0;
    size_t               most   = 0;
    std::vector<size_t>  offsets;



    //  Sectors with the same bytes at both positions: each pair's offset,
    //  and the one most pairs are near is taken. A first byte alone can be
    //  a bad read of another sector's, as Lode Runner's track 18 has a 9F
    //  where 9D is.
    for (const Sector & upper : ring.sectors[1])
    {
        for (const Sector & lower : ring.sectors[0])
        {
            if (lower.key == upper.key && IsSameSector (ring, lower, upper))
            {
                offsets.push_back ((lower.start + ring.turns[0] - upper.start * ring.turns[0] / ring.turns[1] % ring.turns[0]) % ring.turns[0]);
            }
        }
    }

    best = offsets.size();

    for (const Sector & upper : best > 0 ? std::span<const Sector>() : std::span<const Sector> (ring.sectors[1]))
    {
        for (const Sector & lower : ring.sectors[0])
        {
            bool    known = angles.contains (lower.key) && angles.contains (upper.key);
            double  apart = known ? angles.at (upper.key) - angles.at (lower.key) + 1.0 : 0.0;
            size_t  ahead = (size_t) (apart * (double) ring.turns[0]) % ring.turns[0];

            if (!known)
            {
                continue;
            }

            offsets.push_back ((lower.start + ahead + ring.turns[0] - upper.start * ring.turns[0] / ring.turns[1] % ring.turns[0]) % ring.turns[0]);
        }
    }

    for (size_t candidate : offsets)
    {
        size_t  close = 0;

        for (size_t other : offsets)
        {
            size_t  apart = (candidate + ring.turns[0] - other) % ring.turns[0];

            close += std::min (apart, ring.turns[0] - apart) < kMarginCells * kFullTrack ? 1 : 0;
        }

        if (close > most)
        {
            most   = close;
            offset = candidate;
        }
    }

    return offset;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::ListSectors
//
//  A sync byte is \ and the zero bits after it. A sector begins with a byte
//  that isn't \ after kRingSyncs sync bytes and one \, and ends at the
//  next kRingSyncs sync bytes or at a bad byte.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::ListSectors (const RawWriteStream & stream, std::vector<Sector> & outSectors)
{
    size_t               count = stream.values.size();
    std::vector<size_t>  cellAt (count + 1, 0);



    outSectors.clear();

    auto  isSyncRun = [&stream, count] (size_t at)
    {
        for (size_t i = 0; i < kRingSyncs; i++)
        {
            if (stream.values[(at + i) % count] != kSync || stream.zeros[(at + i) % count] == 0)
            {
                return false;
            }
        }

        return true;
    };

    if (count <= kRingSyncs)
    {
        return;
    }

    for (size_t at = 0; at < count; at++)
    {
        cellAt[at + 1] = cellAt[at] + RawWriteStream::kBitsPerByte + stream.zeros[at];
    }

    for (size_t at = 0; at < count; at++)
    {
        size_t  first = at + count - kRingSyncs - 1;
        size_t  lead  = 0;
        size_t  end   = at + 1;
        Sector  sector;

        if (stream.values[at] == kSync || (stream.values[at] & kTopBit) == 0 || stream.values[(at + count - 1) % count] != kSync || !isSyncRun (first))
        {
            continue;
        }

        while (lead < kRingLead && stream.values[(at + count - lead - 1) % count] == kSync)
        {
            lead++;
        }

        while (end < at + count && !isSyncRun (end) && !IsDirty (stream, end % count))
        {
            end++;
        }

        sector.key        = stream.values[at];
        sector.start      = cellAt[(at + count - lead) % count];
        sector.good       = end - at;

        sector.at    = at;
        sector.first = (at + count - lead) % count;

        //  A second read of a first byte, as a bad stretch can have, takes
        //  the place of the first when it has more good bytes.
        auto  known = std::find_if (outSectors.begin(), outSectors.end(), [&sector] (const Sector & other) { return other.key == sector.key; });

        if (known == outSectors.end())
        {
            outSectors.push_back (std::move (sector));
        }
        else if (sector.good > known->good)
        {
            *known = std::move (sector);
        }
    }

    if (outSectors.size() < kMinSectors)
    {
        outSectors.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::IsDirty
//
//  A byte whose last zero bits and those after it are kDirtyZeros or more.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteArcs::IsDirty (const RawWriteStream & stream, size_t at)
{
    size_t  run   = stream.zeros[at];
    Byte    value = stream.values[at];



    for (size_t bit = 0; bit < RawWriteStream::kBitsPerByte && ((value >> bit) & 1) == 0; bit++)
    {
        run++;
    }

    return run >= kDirtyZeros;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::DescribePlan
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWriteArcs::DescribePlan (const RawWriteArcPlan & plan)
{
    std::string  text;



    if (plan.positions.empty() || plan.turn == 0)
    {
        return text;
    }

    text = std::format ("Tracks {} to {} are written as arcs:", plan.positions.front() / (double) kFullTrack, plan.positions.back() / (double) kFullTrack);

    for (const RawWriteArcPlan::Arc & arc : plan.arcs)
    {
        text += std::format (" track {} at {:.1f}% for {:.1f}%;", arc.position / (double) kFullTrack, (double) (kPercent * arc.start) / (double) plan.turn, (double) (kPercent * arc.cells) / (double) plan.turn);
    }

    text.back() = '.';

    for (const auto & [first, second] : plan.lost)
    {
        text += std::format (" Tracks {} and {} have data at the same angle, and one of them is lost.", first / (double) kFullTrack, second / (double) kFullTrack);
    }

    for (const auto & [first, second] : plan.crowded)
    {
        text += std::format (" An arc at track {} ends less than {} cells before the next, at track {}.", first / (double) kFullTrack, kHandoffCells, second / (double) kFullTrack);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::PlanSpirals
//
//  Every track of a synchronized image starts at the index, so a stretch's
//  angle is where it starts from the seam, plus the seam. Its arcs are found
//  by that angle, not by their bytes: a position between two arcs reads
//  parts of both, and two reads of one arc can share fewer bytes than a match
//  by bytes takes.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::PlanSpirals (std::span<const Source> sources, double lean, std::vector<RawWriteArcPlan> & outPlans)
{
    std::map<const RawWriteStream *, std::vector<RawWriteArc>>  splits;
    std::vector<SpiralRead>                                     reads;
    std::vector<SpiralArc>                                      arcs;
    std::vector<std::vector<size_t>>                            runs;
    std::vector<size_t>                                         turns;
    size_t                                                      turn = 0;



    outPlans.clear();

    for (const Source & source : sources)
    {
        size_t  cells = 0;
        size_t  whole = source.stream->sourceCells;

        if (whole == 0)
        {
            continue;
        }

        if (!splits.contains (source.stream))
        {
            SplitWithBlank (*source.stream, kSpiralBlankPercent, splits[source.stream], cells);
        }

        turns.push_back (whole);

        for (const RawWriteArc & arc : splits[source.stream])
        {
            if (arc.stream.values.size() >= kMinArcBytes)
            {
                reads.push_back ({ source.position, (double) ((arc.start + source.stream->seamCell) % whole) / (double) whole, (double) arc.cells / (double) whole, &arc });
            }
        }
    }

    if (turns.empty())
    {
        return;
    }

    std::nth_element (turns.begin(), turns.begin() + (ptrdiff_t) (turns.size() / 2), turns.end());
    turn = turns[turns.size() / 2];

    ListSpiralArcs (reads, arcs);
    FindSpiralRuns (arcs, runs);

    for (const std::vector<size_t> & run : runs)
    {
        PlanSpiral (arcs, run, turn, lean, outPlans);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::ListSpiralArcs
//
//  Reads at different positions less than a full track apart that start
//  within kSpiralAngle of each other are one arc, and so are the reads each
//  of those is one arc with. A spiral's arcs are all one length, so an arc's
//  bytes are those of its read nearest the median length of all reads: a read
//  between two arcs runs into a part of the other, and is longer. An arc with
//  no read about that long, or found at fewer than kRealPositions positions,
//  isn't listed. The arcs are in order of their lowest position, then of the
//  middle of their positions.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::ListSpiralArcs (const std::vector<SpiralRead> & reads, std::vector<SpiralArc> & outArcs)
{
    std::vector<size_t>                    root (reads.size());
    std::vector<size_t>                    lengths;
    std::map<size_t, std::vector<size_t>>  members;
    double                                 typical = 0.0;



    outArcs.clear();

    if (reads.empty())
    {
        return;
    }

    std::iota (root.begin(), root.end(), (size_t) 0);

    for (const SpiralRead & read : reads)
    {
        lengths.push_back (read.arc->stream.values.size());
    }

    std::nth_element (lengths.begin(), lengths.begin() + (ptrdiff_t) (lengths.size() / 2), lengths.end());
    typical = (double) lengths[lengths.size() / 2];

    auto  find = [&root] (size_t at)
    {
        while (root[at] != at)
        {
            at = root[at];
        }

        return at;
    };

    for (size_t first = 0; first < reads.size(); first++)
    {
        for (size_t second = first + 1; second < reads.size(); second++)
        {
            int  apart = std::abs (reads[first].position - reads[second].position);

            if (apart > 0 && apart < kFullTrack && GetAngleApart (reads[first].angle, reads[second].angle) <= kSpiralAngle)
            {
                root[find (second)] = find (first);
            }
        }
    }

    for (size_t at = 0; at < reads.size(); at++)
    {
        members[find (at)].push_back (at);
    }

    for (auto & [top, list] : members)
    {
        SpiralArc      arc;
        std::set<int>  positions;
        int            best  = -1;
        double         off   = 0.0;
        size_t         bytes = (size_t) typical;

        for (size_t at : list)
        {
            double  length = (double) reads[at].arc->stream.values.size();

            //  A part of an arc, read at its edge, is shorter.
            if (length < kSameLength * typical)
            {
                continue;
            }

            positions.insert (reads[at].position);

            if (best < 0 || std::fabs (length - typical) < off)
            {
                best = (int) at;
                off  = std::fabs (length - typical);
            }
        }

        if (best < 0 || positions.size() < kRealPositions)
        {
            continue;
        }

        arc.positions.assign (positions.begin(), positions.end());
        arc.angle  = reads[(size_t) best].angle;
        arc.share  = reads[(size_t) best].share;
        arc.stream = reads[(size_t) best].arc->stream;

        //  An arc read only between two arcs is the start of a longer read,
        //  which runs on into the other arc.
        if (off > (1.0 - kSameLength) * typical && arc.stream.values.size() > bytes)
        {
            arc.share *= (double) bytes / (double) arc.stream.values.size();
            arc.stream.values.resize (bytes);
            arc.stream.zeros.resize  (bytes);
        }

        outArcs.push_back (std::move (arc));
    }

    std::sort (outArcs.begin(), outArcs.end(), [] (const SpiralArc & one, const SpiralArc & other)
    {
        double  oneMiddle   = std::accumulate (one.positions.begin(),   one.positions.end(),   0.0) / (double) one.positions.size();
        double  otherMiddle = std::accumulate (other.positions.begin(), other.positions.end(), 0.0) / (double) other.positions.size();



        return one.positions.front() != other.positions.front() ? one.positions.front() < other.positions.front() : oneMiddle < otherMiddle;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::FindSpiralRuns
//
//  Arcs whose lowest positions rise a full track or less from one to the
//  next, that don't overlap in angle, and that each start one step of angle
//  after the one before, within kSpiralAngle, are a run. The step is the
//  run's first. A run of fewer than kMinSpiralArcs isn't a spiral.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::FindSpiralRuns (const std::vector<SpiralArc> & arcs, std::vector<std::vector<size_t>> & outRuns)
{
    std::vector<size_t>  run;
    double               step = 0.0;



    outRuns.clear();

    for (size_t at = 0; at <= arcs.size(); at++)
    {
        int     rise   = 0;
        double  turned = 0.0;
        bool    joins  = false;

        if (at < arcs.size() && !run.empty())
        {
            rise   = arcs[at].positions.front() - arcs[run.back()].positions.front();
            turned = std::fmod (arcs[at].angle - arcs[run.back()].angle + 1.0, 1.0);
            joins  = rise >= 0 && rise <= kFullTrack && AreApartInAngle (arcs[run.back()], arcs[at]) && (run.size() == 1 || GetAngleApart (turned, step) <= kSpiralAngle);
        }

        if (joins && run.size() == 1)
        {
            step = turned;
        }

        if (!joins && run.size() >= kMinSpiralArcs)
        {
            outRuns.push_back (run);
        }

        if (!joins)
        {
            run.clear();
        }

        if (at < arcs.size())
        {
            run.push_back (at);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::PlanSpiral
//
//  The first arc of the run goes to the half or whole track nearest its
//  lowest position, with the lean taken off, since a spiral's arc is read from
//  its track to a half track above it, and each arc after it a
//  half track above the one before. The run is written in pieces of as many
//  arcs as one pass can write, and its half and whole tracks are erased
//  before the first piece, since an erase between pieces could destroy an arc
//  written before it.
//
////////////////////////////////////////////////////////////////////////////////

void RawWriteArcs::PlanSpiral (const std::vector<SpiralArc> & arcs, const std::vector<size_t> & run, size_t turn, double lean, std::vector<RawWriteArcPlan> & outPlans)
{
    const SpiralArc                    & first  = arcs[run.front()];
    double                               lowest = (double) first.positions.front() - lean;
    int                                  base   = (int) std::round (lowest / kHalfTrack) * kHalfTrack;
    size_t                               begin  = outPlans.size();
    std::set<int>                        positions;
    std::vector<RawWriteArcPlan::Arc>    planned;
    RawWriteArcPlan                      piece;
    RawWritePass                         pass;
    int                                  low    = 0;
    int                                  high   = 0;



    for (size_t k = 0; k < run.size(); k++)
    {
        const SpiralArc       & arc = arcs[run[k]];
        RawWriteArcPlan::Arc    each;

        each.position = base + (int) k * kHalfTrack;
        each.start    = (size_t) (arc.angle * (double) turn) % turn;
        each.stream   = arc.stream;
        each.cells    = arc.stream.GetCellCount();

        if (each.position < 0 || each.position > RawWriteStream::kWritablePositions - kHalfTrack)
        {
            break;
        }

        positions.insert (arc.positions.begin(), arc.positions.end());
        planned.push_back (std::move (each));
    }

    if (planned.size() < kMinSpiralArcs)
    {
        return;
    }

    piece.turn = turn;
    piece.lean = lean;
    piece.positions.assign (positions.begin(), positions.end());

    for (RawWriteArcPlan::Arc & each : planned)
    {
        RawWriteArcPlan  trial = piece;

        trial.arcs.push_back (each);

        if (!piece.arcs.empty() && !pass.Build (trial, turn))
        {
            outPlans.push_back (piece);
            trial.arcs = { each };
        }

        piece.arcs = std::move (trial.arcs);
    }

    outPlans.push_back (piece);

    low  = std::min (planned.front().position, piece.positions.front() + piece.positions.front() % kHalfTrack);
    high = std::max (planned.back().position,  piece.positions.back()  - piece.positions.back()  % kHalfTrack);

    for (int position = low; position <= high; position += kHalfTrack)
    {
        outPlans[begin].erased.push_back (position);
    }

    for (size_t at = begin; at < outPlans.size(); at++)
    {
        const RawWriteArcPlan  & before = outPlans[at == begin ? at : at - 1];

        outPlans[at].piece  = at - begin;
        outPlans[at].pieces = outPlans.size() - begin;
        outPlans[at].after  = at == begin ? 0 : (outPlans[at].arcs.front().start + turn - before.arcs.back().start) % turn;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::GetAngleApart
//
//  The parts of a turn between two angles, the shorter way around.
//
////////////////////////////////////////////////////////////////////////////////

double RawWriteArcs::GetAngleApart (double first, double second)
{
    double  apart = std::fabs (first - second);



    return std::min (apart, 1.0 - apart);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteArcs::AreApartInAngle
//
////////////////////////////////////////////////////////////////////////////////

bool RawWriteArcs::AreApartInAngle (const SpiralArc & first, const SpiralArc & second)
{
    double  after  = std::fmod (second.angle - first.angle + 1.0, 1.0);
    double  before = 1.0 - after;



    return after >= first.share && before >= second.share;
}
