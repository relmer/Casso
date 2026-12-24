#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FluxTrack
//
//  One revolution of a WOZ 2.1 flux track, held exactly as the file holds it:
//  one byte per flux transition, giving the time since the previous
//  transition in 125 ns ticks. A 255 adds to the byte after it, so a long gap
//  spans several bytes. The bytes are walked with a cursor rather than
//  expanded, because the timing they record is the whole point of the format.
//
//  Time is absolute and unwrapped: transition k of revolution r falls at
//  r * total + (sum of the bytes up to and including k). The sum of every
//  byte is one revolution.
//
////////////////////////////////////////////////////////////////////////////////

class FluxTrack
{
public:
    // 125 ns ticks. A Disk II bit cell is four CPU cycles of the 45/44 MHz
    // clock, which is 1408/45 = 31.29 ticks, not the format's nominal 32. In
    // units of 1/45 tick a cell is kCellNumerator units, and a tick is
    // kCellDenominator.
    static constexpr uint64_t  kCellNumerator          = 1408;
    static constexpr uint64_t  kCellDenominator        = 45;
    static constexpr uint64_t  kNominalRevolutionCells = 51200;
    static constexpr Byte      kRunByte                = 255;

    // The next transition: its absolute tick and the byte where the run for
    // the transition after it begins.
    struct Cursor
    {
        size_t    nextIndex = 0;
        uint64_t  tick      = 0;
    };

    FluxTrack() = default;

    // False when the bytes cannot be a whole track: the last byte is a 255
    // with nothing after it to end the run.
    static bool             IsValidStream           (const vector<Byte> & bytes);
    static uint64_t         GetCellStartTick        (uint64_t cellIndex);

    void                    Assign                  (const vector<Byte> & bytes);
    void                    AssignBits              (const vector<uint8_t> & bits);
    const vector<Byte>   &  GetBytes                () const { return m_bytes; }
    uint64_t                GetTotalTicks           () const { return m_totalTicks; }
    uint64_t                GetRevolutionTicks      () const;
    size_t                  GetTransitionCount      () const { return m_transitionCount; }
    bool                    HasTransitions          () const { return m_transitionCount > 0; }
    void                    AdvanceCursor           (Cursor & cursor) const;

    // The first transition at or after a tick of the head's revolution, which
    // starts GetIndexTick() ticks into the bytes.
    Cursor                  FindTransitionAtOrAfter (uint64_t tickInRevolution) const;
    uint64_t                GetIndexTick            () const { return m_indexTick; }

    // Puts back a saved index tick. False, with no change, for one that isn't
    // in the first gap.
    bool                    TrySetIndexTick         (uint64_t indexTick);

    // Replaces the stretch starting at startUnits, in units of 1/45 tick from
    // the start of the head's revolution, with the given cells, one transition
    // per 1 bit, at the controller's cell.
    void                    SpliceWrite             (uint64_t startUnits, const vector<uint8_t> & bits);

    // Removes the transitions in a stretch of the head's revolution, in the
    // same units. False when there were none.
    bool                    EraseStretch            (uint64_t startUnits, uint64_t lengthUnits);

    // The tick of every transition in the bytes, in order.
    void                    GetTransitionTicks      (vector<uint64_t> & outTicks) const;

    // The track rebuilt from absolute transition ticks in (0, revolution],
    // the inverse of GetTransitionTicks.
    void                    AssignTransitionTicks   (const vector<uint64_t> & ticks, uint64_t revolution);

private:
    void                    Recount                 ();
    void                    Encode                  (const vector<uint64_t> & ticks, uint64_t revolution);

    // The ticks in the head's revolution of the transitions outside a stretch.
    vector<uint64_t>        GetTicksOutside         (uint64_t startUnits, uint64_t lengthUnits) const;
    size_t                  DecodeGap               (size_t index, uint64_t & outGap) const;

    vector<Byte>      m_bytes;
    uint64_t          m_totalTicks      = 0;
    size_t            m_transitionCount = 0;

    // How far into the bytes the head's revolution starts. It is the time from
    // the last transition to the end of that revolution, and it is always less
    // than the first gap.
    uint64_t          m_indexTick       = 0;
};
