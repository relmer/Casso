#include "Pch.h"

#include "CassoLink/Session/RawWritePass.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::Build
//
//  Each arc is written after kLeadSyncs sync bytes, and is followed by one
//  more and the stretch's byte, the two self-sync bytes the //c's IWM takes
//  before the drive stops writing. The last wait of the stretch before an
//  arc is as long as puts the arc's first byte at its cell. A stretch's
//  bytes can't cross the end of a page of the stream, so the arc before it
//  gets as many more sync bytes ahead of it as moves them clear.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::Build (const RawWriteArcPlan & plan, size_t turnCells)
{
    return Lay (plan, turnCells, -1, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::BuildAfterMarker
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::BuildAfterMarker (const RawWriteArcPlan & plan, size_t turnCells, int fromPosition, size_t cyclesAfterMarker)
{
    return Lay (plan, turnCells, fromPosition, cyclesAfterMarker);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::Lay
//
//  After a marker, the stream starts with the parts of a stretch not
//  written, as BuildAfterMarker's track stream does: the arm's steps from
//  the marker's position, then a wait as long as puts the first arc's first
//  byte at `cyclesAfterMarker`, then write mode.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::Lay (const RawWriteArcPlan & plan, size_t turnCells, int fromPosition, size_t cyclesAfterMarker)
{
    static constexpr size_t  kPage = 256;



    std::vector<size_t>  order;
    std::vector<size_t>  cells;
    std::vector<Byte>    values;
    std::vector<Byte>    zeros;
    std::vector<Part>    parts;
    std::vector<Part>    partsBefore;
    std::vector<Part>    markerParts;
    size_t               now         = 0;
    size_t               origin      = 0;
    size_t               tokenStore  = 0;
    size_t               stepCycles  = 0;
    size_t               stepsBefore = 0;
    size_t               markerSteps = 0;
    size_t               waited      = 0;
    Byte                 longRounds  = 0;
    Byte                 shortRounds = 0;
    bool                 isAfter     = fromPosition >= 0;



    stream.clear();
    arcs.clear();
    marker.clear();
    count          = 0;
    markerPosition = -1;

    if (!OrderArcs (plan, turnCells, order, cells))
    {
        return false;
    }

    position = plan.arcs[order[0]].position;

    //  The marker's parts take their place now, so the pages are counted
    //  with them, and their waits after the first arc's lead is known.
    if (isAfter)
    {
        ListStepParts (fromPosition / kHalfTrack, (position - fromPosition) / kHalfTrack, markerParts, markerSteps);
        values.resize ((markerParts.size() + 1) * kPartBytes, 0);
        zeros.resize  (values.size(), 0);
    }

    for (size_t k = 0; k < order.size(); k++)
    {
        const RawWriteArcPlan::Arc  & arc      = plan.arcs[order[k]];
        bool                          isLast   = k + 1 == order.size();
        int                           next     = isLast ? arc.position : plan.arcs[order[k + 1]].position;
        size_t                        lead     = kLeadSyncs;
        size_t                        tokenAt  = 0;
        size_t                        end      = 0;
        size_t                        first    = 0;
        size_t                        fixed    = kEntryCycles + stepsBefore + kWriteCycles;
        std::vector<Byte>             arcValues;
        std::vector<Byte>             arcZeros;

        arc.stream.AppendModuleBytes (arcValues, arcZeros);
        ListStepParts (arc.position / kHalfTrack, (next - arc.position) / kHalfTrack, parts, stepCycles);

        tokenAt = values.size() + (k > 0 ? (partsBefore.size() + 1) * kPartBytes : 0) + lead + arcValues.size() + 1;
        end     = tokenAt + (parts.size() + 1) * kPartBytes;

        while (!isLast && (tokenAt / kPage != end / kPage || end % kPage == kPage - 1))
        {
            lead++;
            tokenAt++;
            end++;
        }

        if (k == 0)
        {
            origin = lead * kSyncCycles;

            if (isAfter)
            {
                size_t  markerFixed = kMarkerCycles + markerSteps + kWriteCycles;
                size_t  at          = 0;

                if (cyclesAfterMarker < markerFixed + kLeastWait + origin)
                {
                    return false;
                }

                for (const Part & part : markerParts)
                {
                    GetWait (part.wait, longRounds, shortRounds, waited);
                    values[at++] = longRounds;
                    values[at++] = shortRounds;
                    values[at++] = part.then;
                }

                GetWait (cyclesAfterMarker - origin - markerFixed, longRounds, shortRounds, waited);
                values[at++] = longRounds;
                values[at++] = shortRounds;
                values[at++] = kWrite;
            }
        }
        else
        {
            first = origin + cells[k] * kCellCycles - lead * kSyncCycles;

            if (first < tokenStore + fixed + kLeastWait)
            {
                return false;
            }

            for (const Part & part : partsBefore)
            {
                GetWait (part.wait, longRounds, shortRounds, waited);
                values.insert (values.end(), { longRounds, shortRounds, part.then });
            }

            GetWait (first - tokenStore - fixed, longRounds, shortRounds, waited);
            values.insert (values.end(), { longRounds, shortRounds, kWrite });
            zeros.resize (values.size(), 0);

            now = tokenStore + fixed + waited;
        }

        for (size_t i = 0; i < lead; i++)
        {
            AppendByte (kSync, RawWriteStream::kSyncZeros, values, zeros, now);
        }

        arcs.push_back ({ order[k], arc.position, (now - origin) / kCellCycles, arc.cells });

        for (size_t i = 0; i < arcValues.size(); i++)
        {
            AppendByte (arcValues[i], arcZeros[i], values, zeros, now);
        }

        if (isLast)
        {
            continue;
        }

        AppendByte (kSync, RawWriteStream::kSyncZeros, values, zeros, now);

        tokenStore  = now;
        partsBefore = parts;
        stepsBefore = stepCycles;

        values.push_back (kSync);
        zeros.push_back (kGapZeros);
    }

    if (values.size() > RawWriteStream::kMaxBytes)
    {
        return false;
    }

    count          = values.size();
    markerPosition = isAfter ? fromPosition : -1;

    values.resize (RawWriteStream::kMaxBytes, 0);
    zeros.resize  (RawWriteStream::kMaxBytes, 0);

    stream = std::move (values);
    stream.insert (stream.end(), zeros.begin(), zeros.end());

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::BuildAfterMarker
//
//  The stream starts with the parts of a stretch not written, which the
//  module runs kMarkerCycles after the marker: the arm's steps from the
//  marker's position, then a wait as long as puts the track's first byte at
//  `cyclesAfterMarker`, then write mode, then the track.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::BuildAfterMarker (const RawWriteStream & track, int fromPosition, int toPosition, size_t cyclesAfterMarker)
{
    std::vector<Byte>  values;
    std::vector<Byte>  zeros;
    std::vector<Part>  parts;
    size_t             stepCycles  = 0;
    size_t             fixed       = 0;
    size_t             waited      = 0;
    Byte               longRounds  = 0;
    Byte               shortRounds = 0;



    stream.clear();
    arcs.clear();
    marker.clear();
    count          = 0;
    position       = toPosition;
    markerPosition = -1;

    ListStepParts (fromPosition / kHalfTrack, (toPosition - fromPosition) / kHalfTrack, parts, stepCycles);

    fixed = kMarkerCycles + stepCycles + kWriteCycles;

    if (cyclesAfterMarker < fixed + kLeastWait)
    {
        return false;
    }

    for (const Part & part : parts)
    {
        GetWait (part.wait, longRounds, shortRounds, waited);
        values.insert (values.end(), { longRounds, shortRounds, part.then });
    }

    GetWait (cyclesAfterMarker - fixed, longRounds, shortRounds, waited);
    values.insert (values.end(), { longRounds, shortRounds, kWrite });
    zeros.resize (values.size(), 0);

    track.AppendModuleBytes (values, zeros);

    if (values.size() > RawWriteStream::kMaxBytes)
    {
        return false;
    }

    count          = values.size();
    markerPosition = fromPosition;

    values.resize (RawWriteStream::kMaxBytes, 0);
    zeros.resize  (RawWriteStream::kMaxBytes, 0);

    stream = std::move (values);
    stream.insert (stream.end(), zeros.begin(), zeros.end());

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::TryBuildAligned
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::TryBuildAligned (const RawWriteStream & before, const RawWriteFit & fitBefore, int positionBefore, const RawWriteStream & track, const RawWriteFit & fit, int position, size_t turnCells)
{
    std::vector<Byte>  chosen;
    size_t             cycles = 0;



    if (!TryChooseMarker (before, fitBefore, fit, turnCells, GetLeastAfterMarker (positionBefore, position), chosen, cycles))
    {
        return false;
    }

    if (!BuildAfterMarker (track, positionBefore, position, cycles))
    {
        return false;
    }

    marker = std::move (chosen);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::TryBuildPiece
//
//  The marker is read at the last arc's position, so the arc a half track
//  below it is the one the head reads part of.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::TryBuildPiece (const RawWriteArcPlan & before, const RawWriteArcPlan & plan, size_t turnCells)
{
    static const RawWriteStream  s_kNone;



    std::vector<Byte>               chosen;
    const RawWriteArcPlan::Arc    * last   = nullptr;
    const RawWriteStream          * below  = &s_kNone;
    size_t                          end    = 0;
    size_t                          cycles = 0;
    size_t                          least  = 0;
    bool                            built  = false;



    if (before.arcs.empty() || plan.arcs.empty() || plan.turn == 0 || turnCells == 0)
    {
        return false;
    }

    last = &before.arcs.back();

    for (const RawWriteArcPlan::Arc & arc : before.arcs)
    {
        if (arc.position == last->position - kHalfTrack)
        {
            below = &arc.stream;
        }
    }

    if (!TryChooseArcMarker (last->stream, *below, chosen, end))
    {
        return false;
    }

    least  = GetLeastAfterMarker (last->position, plan.arcs.front().position) + kLeadSyncs * kSyncCycles;
    cycles = GetCyclesToPiece (plan, end, turnCells, least);

    //  A turn later when the first arc's lead is longer than the least.
    built = BuildAfterMarker (plan, turnCells, last->position, cycles)
            || BuildAfterMarker (plan, turnCells, last->position, cycles + turnCells * kCellCycles);

    if (!built)
    {
        return false;
    }

    marker = std::move (chosen);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::TryBuildFirstPiece
//
//  A spiral's arc starts at its angle from the index, so the first arc is
//  treated as a track whose seam is its start in a source of plan.turn cells
//  with no lead.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::TryBuildFirstPiece (const RawWriteStream & before, const RawWriteFit & fitBefore, int positionBefore, const RawWriteArcPlan & plan, size_t turnCells)
{
    std::vector<Byte>  chosen;
    RawWriteFit        fitArc;
    size_t             cycles = 0;
    size_t             least  = 0;
    bool               built  = false;



    if (plan.arcs.empty() || plan.turn == 0)
    {
        return false;
    }

    fitArc.seamCell    = plan.arcs.front().start;
    fitArc.sourceCells = plan.turn;
    fitArc.leadCells   = 0;

    least = GetLeastAfterMarker (positionBefore, plan.arcs.front().position) + kLeadSyncs * kSyncCycles;

    if (!TryChooseMarker (before, fitBefore, fitArc, turnCells, least, chosen, cycles))
    {
        return false;
    }

    built = BuildAfterMarker (plan, turnCells, positionBefore, cycles)
            || BuildAfterMarker (plan, turnCells, positionBefore, cycles + turnCells * kCellCycles);

    if (!built)
    {
        return false;
    }

    marker = std::move (chosen);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::GetCyclesToPiece
//
//  The arc before is written at the drive's cell, so the marker's end is
//  `markerEnd` cells after its first byte on any drive, and the angle
//  between the arcs is a fraction of the drive's turn.
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWritePass::GetCyclesToPiece (const RawWriteArcPlan & plan, size_t markerEnd, size_t turnCells, size_t leastCycles)
{
    size_t     turnCycles = turnCells * kCellCycles;
    long long  apart      = std::llround ((double) (plan.after % plan.turn) / (double) plan.turn * (double) turnCycles);
    long long  cycles     = apart - (long long) (markerEnd * kCellCycles);



    while (cycles < (long long) leastCycles)
    {
        cycles += (long long) turnCycles;
    }

    return (size_t) cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::TryChooseArcMarker
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::TryChooseArcMarker (const RawWriteStream & arc, const RawWriteStream & below, std::vector<Byte> & outMarker, size_t & outEnd)
{
    static constexpr Byte  kNibbleBit = 0x80;



    const std::vector<Byte>  & values = arc.values;
    const std::vector<Byte>  & zeros  = arc.zeros;
    size_t                     n      = values.size();
    size_t                     cell   = 0;
    size_t                     syncs  = 0;
    size_t                     past   = kMarkerSkip + 1;
    bool                       found  = false;



    outMarker.clear();
    outEnd = 0;

    if (n < 2 * kSpliceBytes + kMarkerBytes)
    {
        return false;
    }

    for (size_t at = 0; at + kMarkerBytes + kSpliceBytes <= n; at++)
    {
        bool    isSync   = zeros[at] >= 1 && zeros[at] <= RawWriteStream::kSyncZeros;
        bool    isMarker = at >= kSpliceBytes && (syncs >= RawWriteStream::kSyncRun || past <= kMarkerSkip);
        size_t  end      = cell;

        for (size_t k = 0; isMarker && k < kMarkerBytes; k++)
        {
            isMarker = zeros[at + k] == 0 && values[at + k] != kSync && (values[at + k] & kNibbleBit) != 0;
            end     += RawWriteStream::kBitsPerByte;
        }

        isMarker = isMarker && IsFoundOnce (values, at) && !IsFoundIn (values, at, below.values);

        if (isMarker)
        {
            outMarker.assign (values.begin() + (ptrdiff_t) at, values.begin() + (ptrdiff_t) (at + kMarkerBytes));
            outEnd = end;
            found  = true;
        }

        past   = isSync || zeros[at] != 0 ? kMarkerSkip + 1 : syncs >= RawWriteStream::kSyncRun ? 1 : past + 1;
        syncs  = isSync ? syncs + 1 : 0;
        cell  += RawWriteStream::kBitsPerByte + zeros[at];
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::IsFoundIn
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::IsFoundIn (const std::vector<Byte> & values, size_t at, const std::vector<Byte> & other)
{
    auto  first = values.begin() + (ptrdiff_t) at;



    return std::search (other.begin(), other.end(), first, first + (ptrdiff_t) kMarkerBytes) != other.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::GetLeastAfterMarker
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWritePass::GetLeastAfterMarker (int fromPosition, int toPosition)
{
    std::vector<Part>  parts;
    size_t             stepCycles = 0;



    ListStepParts (fromPosition / kHalfTrack, (toPosition - fromPosition) / kHalfTrack, parts, stepCycles);

    return kMarkerCycles + stepCycles + kLeastWait + kWriteCycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::GetCyclesAfterMarker
//
//  A track written from angle t has its written cell c at t + c / turnCells
//  of a turn, so its first source byte is at t + lead / turnCells, and that
//  byte's source angle is seam / source. The track after starts at the
//  difference of those source angles past the track before, less the marker's
//  end, as a fraction of a turn, and whole turns more until the arm can step
//  and settle.
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWritePass::GetCyclesAfterMarker (
    size_t  seamBefore,
    size_t  sourceBefore,
    size_t  leadBefore,
    size_t  seamAfter,
    size_t  sourceAfter,
    size_t  leadAfter,
    size_t  markerEnd,
    size_t  turnCells,
    size_t  leastCycles)
{
    double  turn       = (double) turnCells;
    size_t  turnCycles = turnCells * kCellCycles;
    double  startAfter = (double) seamAfter / (double) sourceAfter - (double) leadAfter / turn;
    double  start      = (double) seamBefore / (double) sourceBefore - (double) leadBefore / turn;
    double  angle      = startAfter - start - (double) markerEnd / turn;
    size_t  cycles     = 0;



    angle -= std::floor (angle);

    cycles = (size_t) std::llround (angle * (double) turnCycles) % turnCycles;

    while (cycles < leastCycles)
    {
        cycles += turnCycles;
    }

    return cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::TryChooseMarker
//
//  A drive frames bytes after a run of sync bytes from any bit it starts at,
//  so the bytes after one read as written while none has zero bits after it.
//  A marker starts up to kMarkerSkip bytes after the run, past an address
//  field's prolog and volume, which are the same in every sector. The bytes
//  near the start and end are where the end of the write overlaps its start.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::TryChooseMarker (
    const RawWriteStream  & before,
    const RawWriteFit     & fitBefore,
    const RawWriteFit     & fitAfter,
    size_t                  turnCells,
    size_t                  leastCycles,
    std::vector<Byte>     & outMarker,
    size_t                & outCycles)
{
    static constexpr Byte  kNibbleBit = 0x80;     // set in every nibble a drive's latch reads



    const std::vector<Byte>  & values = before.values;
    const std::vector<Byte>  & zeros  = before.zeros;
    size_t                     n      = values.size();
    size_t                     cell   = 0;
    size_t                     syncs  = 0;
    size_t                     past   = kMarkerSkip + 1;
    bool                       found  = false;



    outMarker.clear();
    outCycles = 0;

    if (turnCells == 0 || fitBefore.sourceCells == 0 || fitAfter.sourceCells == 0 || n < 2 * kSpliceBytes + kMarkerBytes)
    {
        return false;
    }

    for (size_t at = 0; at + kMarkerBytes + kSpliceBytes <= n; at++)
    {
        bool    isSync   = zeros[at] >= 1 && zeros[at] <= RawWriteStream::kSyncZeros;
        bool    isMarker = at >= kSpliceBytes && (syncs >= RawWriteStream::kSyncRun || past <= kMarkerSkip);
        size_t  end      = cell;
        size_t  cycles   = 0;

        for (size_t k = 0; isMarker && k < kMarkerBytes; k++)
        {
            isMarker = zeros[at + k] == 0 && values[at + k] != kSync && (values[at + k] & kNibbleBit) != 0;
            end     += RawWriteStream::kBitsPerByte;
        }

        isMarker = isMarker && IsFoundOnce (values, at);

        if (isMarker)
        {
            cycles = GetCyclesAfterMarker (fitBefore.seamCell, fitBefore.sourceCells, fitBefore.leadCells,
                                           fitAfter.seamCell,  fitAfter.sourceCells,  fitAfter.leadCells,
                                           end, turnCells, leastCycles);

            if (!found || cycles < outCycles)
            {
                outMarker.assign (values.begin() + (ptrdiff_t) at, values.begin() + (ptrdiff_t) (at + kMarkerBytes));
                outCycles = cycles;
                found     = true;
            }
        }

        //  The bytes read in frame since the last run of sync bytes.
        past   = isSync || zeros[at] != 0 ? kMarkerSkip + 1 : syncs >= RawWriteStream::kSyncRun ? 1 : past + 1;
        syncs  = isSync ? syncs + 1 : 0;
        cell  += RawWriteStream::kBitsPerByte + zeros[at];
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::DescribeLinedUp
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWritePass::DescribeLinedUp (int positionBefore)
{
    return std::format (" Lined up with track {}.", positionBefore / 4.0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::DescribeMarkerMissed
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWritePass::DescribeMarkerMissed (int positionBefore)
{
    return std::format ("Track {}'s marker wasn't found, so it isn't lined up.", positionBefore / 4.0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::TryBuildLinedUp
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::TryBuildLinedUp (const RawWriteArcPlan * before, const RawWriteStream & whole, const RawWriteFit & fitWhole, int wholeAt, const RawWriteArcPlan & plan, size_t turnCells)
{
    if (plan.pieces <= 1 || plan.arcs.empty())
    {
        return false;
    }

    if (plan.piece > 0)
    {
        return before != nullptr && TryBuildPiece (*before, plan, turnCells);
    }

    return wholeAt >= 0
           && std::abs (plan.arcs.front().position - wholeAt) <= kMarkerReach
           && TryBuildFirstPiece (whole, fitWhole, wholeAt, plan, turnCells);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::DescribePiece
//
////////////////////////////////////////////////////////////////////////////////

std::string RawWritePass::DescribePiece (const RawWriteArcPlan & plan, bool linedUp) const
{
    if (plan.pieces <= 1)
    {
        return std::string();
    }

    if (!linedUp)
    {
        return " It isn't lined up: what's before it has no marker.";
    }

    if (plan.piece == 0)
    {
        return DescribeLinedUp (markerPosition);
    }

    return std::format (" Lined up with the arc at track {}.", markerPosition / 4.0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::IsFoundOnce
//
//  Whether the kMarkerBytes values from `at` are found once around the
//  track, which repeats, and found there by the Apple (rfind), which after a
//  byte that differs starts the marker over at that byte or the next.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::IsFoundOnce (const std::vector<Byte> & values, size_t at)
{
    size_t  n       = values.size();
    size_t  times   = 0;
    size_t  matched = 0;
    bool    isRead  = false;



    for (size_t start = 0; start < n && times < 2; start++)
    {
        size_t  k = 0;

        while (k < kMarkerBytes && values[(start + k) % n] == values[at + k])
        {
            k++;
        }

        times += k == kMarkerBytes ? 1 : 0;
    }

    //  Two turns, so the second starts with the bytes the first ends with.
    for (size_t i = 0; i < 2 * n && !isRead; i++)
    {
        Byte  value = values[i % n];

        if (value == values[at + matched])
        {
            matched++;
        }
        else
        {
            matched = value == values[at] ? 1 : 0;
        }

        if (matched == kMarkerBytes)
        {
            isRead  = (i + 1) % n == (at + kMarkerBytes) % n;
            matched = 0;
        }
    }

    return times == 1 && isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::OrderArcs
//
//  The arcs at the lowest position are written first, in order of angle,
//  then those at the next. The first arc written at a position is the one
//  whose angle comes soonest after the arm has stepped and settled, and the
//  others follow it around the turn.
//
////////////////////////////////////////////////////////////////////////////////

bool RawWritePass::OrderArcs (const RawWriteArcPlan & plan, size_t turnCells, std::vector<size_t> & outOrder, std::vector<size_t> & outCells)
{
    std::map<int, std::vector<size_t>>  byPosition;
    std::vector<size_t>                 angles;
    size_t                              last    = 0;
    size_t                              lastAt  = 0;
    int                                 before  = 0;
    bool                                isFirst = true;



    outOrder.clear();
    outCells.clear();

    if (plan.arcs.empty() || plan.turn == 0 || turnCells == 0)
    {
        return false;
    }

    for (size_t i = 0; i < plan.arcs.size(); i++)
    {
        angles.push_back (plan.arcs[i].start % plan.turn * turnCells / plan.turn);
        byPosition[plan.arcs[i].position].push_back (i);
    }

    for (auto & [position, list] : byPosition)
    {
        size_t  least    = GetLeastStretch (isFirst ? 0 : (position - before) / kHalfTrack) / kCellCycles + 1;
        size_t  earliest = isFirst ? 0 : lastAt + plan.arcs[last].cells + least;
        size_t  best     = 0;
        size_t  bestAt   = 0;

        //  The arc of this position that can be written soonest.
        for (size_t i = 0; i < list.size(); i++)
        {
            size_t  at = isFirst ? angles[list[i]] : lastAt + (angles[list[i]] + turnCells - angles[last]) % turnCells;

            while (at < earliest)
            {
                at += turnCells;
            }

            if (i == 0 || at < bestAt)
            {
                best   = list[i];
                bestAt = at;
            }
        }

        std::sort (list.begin(), list.end(), [&angles, best, turnCells] (size_t one, size_t other)
        {
            return (angles[one] + turnCells - angles[best]) % turnCells < (angles[other] + turnCells - angles[best]) % turnCells;
        });

        for (size_t index : list)
        {
            size_t  at = bestAt + (angles[index] + turnCells - angles[best]) % turnCells;

            if (index != best && at < lastAt + plan.arcs[last].cells + GetLeastStretch (0) / kCellCycles + 1)
            {
                return false;
            }

            outOrder.push_back (index);
            outCells.push_back (at);

            last   = index;
            lastAt = at;
        }

        before  = position;
        isFirst = false;
    }

    //  Cells are counted from the first arc written.
    for (size_t i = outCells.size(); i-- > 0;)
    {
        outCells[i] -= outCells[0];
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::ListStepParts
//
////////////////////////////////////////////////////////////////////////////////

void RawWritePass::ListStepParts (int half, int halfSteps, std::vector<Part> & outParts, size_t & outCycles)
{
    int     direction   = halfSteps < 0 ? -1 : 1;
    size_t  waited      = 0;
    Byte    longRounds  = 0;
    Byte    shortRounds = 0;



    outParts.clear();
    outCycles = 0;

    for (int step = 0; step < std::abs (halfSteps); step++)
    {
        int  next = half + direction;

        outParts.push_back ({ kLeastWait,  (Byte) ((next % kPhases) * kPhaseSwitches + 1) });
        outParts.push_back ({ kStepCycles, (Byte) ((half % kPhases) * kPhaseSwitches) });
        outParts.push_back ({ kLeastWait,  direction > 0 ? kArmUp : kArmDown });

        half = next;
    }

    if (halfSteps != 0)
    {
        outParts.push_back ({ kSettleCycles, (Byte) ((half % kPhases) * kPhaseSwitches) });
    }

    for (const Part & part : outParts)
    {
        GetWait (part.wait, longRounds, shortRounds, waited);

        outCycles += waited + (part.then == kArmUp ? kUpCycles : part.then == kArmDown ? kDownCycles : kPhaseCycles);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::GetLeastStretch
//
//  The stretch's byte and the sync byte before it, the module's code, the
//  arm's steps, the shortest last wait, and the sync bytes ahead of the next
//  arc, with as many more as can be added to move a stretch's bytes clear of
//  the end of a page.
//
////////////////////////////////////////////////////////////////////////////////

size_t RawWritePass::GetLeastStretch (int halfSteps)
{
    std::vector<Part>  parts;
    size_t             stepCycles = 0;



    ListStepParts (0, halfSteps, parts, stepCycles);

    return kSyncCycles + kEntryCycles + stepCycles + kLeastWait + kWriteCycles + (kLeadSyncs + (parts.size() + 1) * kPartBytes + 1) * kSyncCycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::GetWait
//
////////////////////////////////////////////////////////////////////////////////

void RawWritePass::GetWait (size_t cycles, Byte & outLong, Byte & outShort, size_t & outCycles)
{
    static constexpr size_t  kMaxLong = 255;



    size_t  total = cycles + kWaitLess;
    size_t  longs = total > kShortCycles ? (total - kShortCycles) / kLongCycles : 0;
    size_t  ones  = 0;



    longs = std::clamp<size_t> (longs, 1, kMaxLong);
    ones  = total > longs * kLongCycles ? (total - longs * kLongCycles + kShortCycles / 2) / kShortCycles : 1;
    ones  = std::clamp<size_t> (ones, 1, kMaxShort);

    outLong   = (Byte) longs;
    outShort  = (Byte) (ones % kMaxShort);
    outCycles = longs * kLongCycles + ones * kShortCycles - kWaitLess;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RawWritePass::AppendByte
//
////////////////////////////////////////////////////////////////////////////////

void RawWritePass::AppendByte (Byte value, Byte zeros, std::vector<Byte> & ioValues, std::vector<Byte> & ioZeros, size_t & ioCycles)
{
    ioValues.push_back (value);
    ioZeros.push_back (zeros);

    ioCycles += kByteCycles + kCellCycles * zeros;
}
