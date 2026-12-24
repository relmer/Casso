#include "Pch.h"

#include "FluxTrack.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::IsValidStream
//
//  A track that ends inside a run of 255s was cut short: the run says the gap
//  continues, and there is no byte left to end it. An empty track is valid --
//  it holds no transitions, which is what a blank surface is.
//
////////////////////////////////////////////////////////////////////////////////

bool FluxTrack::IsValidStream (const vector<Byte> & bytes)
{
    bool  isEmpty = bytes.empty();



    return isEmpty || bytes.back() != kRunByte;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::GetCellStartTick
//
//  The tick at which bit cell cellIndex starts, counting from cell 0 at tick
//  0. Exact integer arithmetic on the rational cell length, so a long run of
//  cells never drifts.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t FluxTrack::GetCellStartTick (uint64_t cellIndex)
{
    return cellIndex * kCellNumerator / kCellDenominator;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::Assign
//
////////////////////////////////////////////////////////////////////////////////

void FluxTrack::Assign (const vector<Byte> & bytes)
{
    m_bytes     = bytes;
    m_indexTick = 0;
    Recount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::TrySetIndexTick
//
////////////////////////////////////////////////////////////////////////////////

bool FluxTrack::TrySetIndexTick (uint64_t indexTick)
{
    uint64_t  gap       = 0;
    bool      isAllowed = indexTick == 0;



    if (!isAllowed && HasTransitions())
    {
        (void) DecodeGap (0, gap);
        isAllowed = indexTick < gap;
    }

    if (isAllowed)
    {
        m_indexTick = indexTick;
    }

    return isAllowed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::AssignBits
//
//  A whole track from cells, one transition per 1 bit in the middle of its
//  cell at the controller's timing. A track of only 0 bits gets a single
//  transition at the end of the revolution, because the format has no way to
//  record a revolution with none.
//
////////////////////////////////////////////////////////////////////////////////

void FluxTrack::AssignBits (const vector<uint8_t> & bits)
{
    vector<uint64_t>  ticks;
    uint64_t          revolution = GetCellStartTick (bits.size());
    size_t            i          = 0;



    for (i = 0; i < bits.size(); i++)
    {
        if (bits[i] != 0)
        {
            ticks.push_back ((GetCellStartTick (i) + GetCellStartTick (i + 1)) / 2);
        }
    }

    if (ticks.empty() && revolution > 0)
    {
        ticks.push_back (revolution);
    }

    Encode (ticks, revolution);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::GetRevolutionTicks
//
//  One revolution. A track with no data has no length of its own, so it
//  spins for the nominal unformatted length a bit track uses.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t FluxTrack::GetRevolutionTicks() const
{
    return (m_totalTicks > 0) ? m_totalTicks : GetCellStartTick (kNominalRevolutionCells);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::Recount
//
////////////////////////////////////////////////////////////////////////////////

void FluxTrack::Recount()
{
    size_t  i = 0;



    m_totalTicks      = 0;
    m_transitionCount = 0;

    for (i = 0; i < m_bytes.size(); i++)
    {
        m_totalTicks += m_bytes[i];

        if (m_bytes[i] != kRunByte)
        {
            m_transitionCount++;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::DecodeGap
//
//  Sums one transition's run starting at index: every 255, then the byte that
//  ends it. Returns the index just past the run.
//
////////////////////////////////////////////////////////////////////////////////

size_t FluxTrack::DecodeGap (size_t index, uint64_t & outGap) const
{
    size_t  at   = index;
    bool    more = true;



    outGap = 0;

    while (more && at < m_bytes.size())
    {
        outGap += m_bytes[at];
        more    = (m_bytes[at] == kRunByte);
        at++;
    }

    return at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::AdvanceCursor
//
//  Moves to the transition after the cursor's, wrapping into the next
//  revolution after the last one. A track with no transitions parks the
//  cursor at the end of time, so nothing ever falls due.
//
////////////////////////////////////////////////////////////////////////////////

void FluxTrack::AdvanceCursor (Cursor & cursor) const
{
    uint64_t  gap   = 0;
    size_t    index = cursor.nextIndex;



    if (m_transitionCount == 0)
    {
        cursor.tick = UINT64_MAX;
        return;
    }

    if (index >= m_bytes.size())
    {
        index = 0;
    }

    cursor.nextIndex  = DecodeGap (index, gap);
    cursor.tick      += gap;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::FindTransitionAtOrAfter
//
//  The first transition at or after a point in the first revolution. Used
//  when the head lands on the track, so a linear walk is fine. The sum starts
//  m_indexTick below zero and wraps past zero in the first gap.
//
////////////////////////////////////////////////////////////////////////////////

FluxTrack::Cursor FluxTrack::FindTransitionAtOrAfter (uint64_t tickInRevolution) const
{
    Cursor    cursor;
    uint64_t  gap   = 0;
    bool      found = false;



    if (m_transitionCount == 0)
    {
        cursor.tick = UINT64_MAX;
        return cursor;
    }

    cursor.tick = 0 - m_indexTick;

    while (!found && cursor.nextIndex < m_bytes.size())
    {
        cursor.nextIndex  = DecodeGap (cursor.nextIndex, gap);
        cursor.tick      += gap;
        found             = (cursor.tick >= tickInRevolution);
    }

    // The last transition sits at the end of the revolution, so a point past
    // every transition can only be the very end: the first one of the next
    // revolution is the answer.
    if (!found)
    {
        AdvanceCursor (cursor);
    }

    return cursor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::GetTransitionTicks
//
////////////////////////////////////////////////////////////////////////////////

void FluxTrack::GetTransitionTicks (vector<uint64_t> & outTicks) const
{
    size_t    index = 0;
    uint64_t  gap   = 0;
    uint64_t  tick  = 0;



    outTicks.clear();
    outTicks.reserve (m_transitionCount);

    while (index < m_bytes.size())
    {
        index  = DecodeGap (index, gap);
        tick  += gap;
        outTicks.push_back (tick);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::AssignTransitionTicks
//
////////////////////////////////////////////////////////////////////////////////

void FluxTrack::AssignTransitionTicks (const vector<uint64_t> & ticks, uint64_t revolution)
{
    Encode (ticks, revolution);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::Encode
//
//  Rebuilds the bytes from transition ticks in (0, revolution]. The format has
//  no way to record time after the last transition, so when the last one falls
//  short of the end the leftover is added to the first gap instead. That
//  rotates the bytes by the leftover without a change to the length of the
//  revolution, and only happens when a write covered the end of it. The
//  leftover is stored in m_indexTick, so the track under the head doesn't
//  move.
//
////////////////////////////////////////////////////////////////////////////////

void FluxTrack::Encode (const vector<uint64_t> & ticks, uint64_t revolution)
{
    vector<uint64_t>  gaps;
    uint64_t          prev = 0;
    uint64_t          gap  = 0;
    size_t            i    = 0;



    m_bytes.clear();
    m_indexTick = 0;

    for (i = 0; i < ticks.size(); i++)
    {
        gaps.push_back (ticks[i] - prev);
        prev = ticks[i];
    }

    if (!gaps.empty() && prev < revolution)
    {
        m_indexTick  = revolution - prev;
        gaps[0]     += m_indexTick;
    }

    for (i = 0; i < gaps.size(); i++)
    {
        gap = gaps[i];

        while (gap >= kRunByte)
        {
            m_bytes.push_back (kRunByte);
            gap -= kRunByte;
        }

        m_bytes.push_back (static_cast<Byte> (gap));
    }

    Recount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::SpliceWrite
//
//  Puts a write burst into the flux. Every original transition inside the
//  written stretch goes, and one transition per 1 bit takes its place, in the
//  middle of its cell. Everything outside the stretch keeps its recorded
//  timing, and the revolution keeps its length, so a write never moves the
//  rest of the track.
//
//  Each new transition is rounded to a tick from its exact time in units of
//  1/45 tick, so where it lands doesn't depend on how many bursts a write was
//  split into.
//
//  A write longer than a turn goes over its first cells again, so a cell with
//  a later one on top of it is skipped.
//
////////////////////////////////////////////////////////////////////////////////

void FluxTrack::SpliceWrite (uint64_t startUnits, const vector<uint8_t> & bits)
{
    constexpr uint64_t  kHalfCell  = kCellNumerator / 2;
    vector<uint64_t>    merged;
    uint64_t            revolution = GetRevolutionTicks();
    uint64_t            turn       = revolution * kCellDenominator;
    uint64_t            start      = startUnits % turn;
    uint64_t            end        = start + bits.size() * kCellNumerator;
    uint64_t            tick       = 0;
    uint64_t            ticksSoFar = 0;
    size_t              i          = 0;



    if (bits.empty())
    {
        return;
    }

    merged = GetTicksOutside (start, end - start);

    for (i = 0; i < bits.size(); i++)
    {
        if (bits[i] == 0)
        {
            continue;
        }

        ticksSoFar = (start + i * kCellNumerator + kHalfCell) / kCellDenominator;

        if (ticksSoFar * kCellDenominator + turn < end)
        {
            continue;
        }

        tick = ticksSoFar % revolution;

        // Time zero and the end of the revolution are the same point; the
        // format records it as the end.
        merged.push_back ((tick == 0) ? revolution : tick);
    }

    sort (merged.begin(), merged.end());
    merged.erase (unique (merged.begin(), merged.end()), merged.end());

    Encode (merged, revolution);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::EraseStretch
//
////////////////////////////////////////////////////////////////////////////////

bool FluxTrack::EraseStretch (uint64_t startUnits, uint64_t lengthUnits)
{
    vector<uint64_t>  outside  = GetTicksOutside (startUnits, lengthUnits);
    bool              isErased = outside.size() < m_transitionCount;



    if (isErased)
    {
        Encode (outside, GetRevolutionTicks());
    }

    return isErased;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack::GetTicksOutside
//
//  The stretch wraps at the end of the revolution, and one of a turn or more
//  has every transition in it.
//
////////////////////////////////////////////////////////////////////////////////

vector<uint64_t> FluxTrack::GetTicksOutside (uint64_t startUnits, uint64_t lengthUnits) const
{
    vector<uint64_t>  original;
    vector<uint64_t>  outside;
    uint64_t          turn     = GetRevolutionTicks() * kCellDenominator;
    uint64_t          start    = startUnits % turn;
    uint64_t          offset   = 0;
    uint64_t          tick     = 0;
    size_t            i        = 0;



    GetTransitionTicks (original);

    for (i = 0; i < original.size(); i++)
    {
        tick   = original[i] - m_indexTick;
        offset = (tick * kCellDenominator + turn - start) % turn;

        if (offset >= lengthUnits)
        {
            outside.push_back (tick);
        }
    }

    return outside;
}
