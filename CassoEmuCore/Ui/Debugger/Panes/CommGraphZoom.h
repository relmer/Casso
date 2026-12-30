#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom
//
//  The part of a log its graph covers: the whole timeline, which is where it
//  starts, or a span of cycles that either moves with the list's row or the
//  newest one, or starts at a fixed cycle after a zoom or a pan. Each zoom is
//  a state that back and forward move through.
//
////////////////////////////////////////////////////////////////////////////////

class CommGraphZoom
{
public:
    static constexpr uint64_t  kWhole   = 0;
    static constexpr uint64_t  kMinSpan = 500;

    //  The span is kWhole for the whole timeline. With another span and no
    //  first cycle, the span moves with the row.
    struct State
    {
        uint64_t                 span = kWhole;
        std::optional<uint64_t>  first;

        bool  operator== (const State &) const = default;
        bool  IsWhole    () const { return span == kWhole; }
    };

    //  The timeline: its first cycle, and the one after its last.
    struct Extent
    {
        uint64_t  first = 0;
        uint64_t  last  = kMinSpan;

        bool      operator== (const Extent &) const = default;
        uint64_t  GetLength  () const { return last - first; }
    };

    using Range = std::pair<uint64_t, uint64_t>;

    const State  & GetState  () const { return m_state; }

    //  A new state after the current one, dropping those forward of it, or in
    //  place of it. A push of the current state adds nothing.
    void           Push      (const State & state);
    void           Replace   (const State & state) { m_state = state; }
    bool           GoBack    ();
    bool           GoForward ();

    //  The timeline of a log whose entries are from `oldest` to `newest`, with
    //  a little room before and after them.
    static Extent  GetExtent  (uint64_t oldest, uint64_t newest);

    //  The cycles a state covers on a timeline. A span that moves with a row
    //  has the row at its middle, or the newest row near its end.
    static Range   GetRange   (const State & state, const Extent & extent, uint64_t row, bool isAtNewest);

    //  The state with `scale` times as many cycles as the range, `cycle` at
    //  the same place across the graph; the state `cycles` later than the
    //  range; and the state from one cycle to another. Each is within the
    //  timeline, and is the whole of it when it would be as long.
    static State   ZoomAround (const Range & range, uint64_t cycle, double scale, const Extent & extent);
    static State   Pan        (const Range & range, double cycles, const Extent & extent);
    static State   FitRange   (uint64_t first, uint64_t last, const Extent & extent);

    //  A span that moves with the row, half or twice as long, say.
    static State   ScaleSpan  (const Range & range, double scale, const Extent & extent);

private:
    static constexpr size_t    kMaxStates  = 100;
    static constexpr uint64_t  kPastNewest = 20;      // of the span, the part after the newest row
    static constexpr uint64_t  kMarginPart = 50;      // of the timeline, the room at each end

    static State   MakeState (double first, double span, const Extent & extent);

    State               m_state;
    std::vector<State>  m_back;
    std::vector<State>  m_forward;
};
