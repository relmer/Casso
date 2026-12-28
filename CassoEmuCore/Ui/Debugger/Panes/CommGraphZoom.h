#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom
//
//  The part of the serial or network log its graph covers: a span of cycles
//  that either moves with the list's row or the newest one, or starts at a
//  fixed cycle after a zoom or a pan. Each zoom is a state that back and
//  forward move through.
//
////////////////////////////////////////////////////////////////////////////////

class CommGraphZoom
{
public:
    static constexpr uint64_t  kDefaultSpan = 20'000;
    static constexpr uint64_t  kMinSpan     = 500;
    static constexpr uint64_t  kMaxSpan     = 20'000'000;

    //  With no first cycle, the span moves with the row.
    struct State
    {
        uint64_t                 span = kDefaultSpan;
        std::optional<uint64_t>  first;

        bool  operator== (const State &) const = default;
    };

    const State  & GetState  () const { return m_state; }

    //  A new state after the current one, dropping those forward of it, or in
    //  place of it. A push of the current state adds nothing.
    void           Push      (const State & state);
    void           Replace   (const State & state) { m_state = state; }

    bool           GoBack    ();
    bool           GoForward ();

    //  The state with `scale` times as many cycles as the range, `cycle` at
    //  the same place across the graph; the state `cycles` later than the
    //  range; and the state from one cycle to another. Each is within the
    //  span's limits, and none starts before cycle 0.
    static State   ZoomAround (const State & range, uint64_t cycle, double scale);
    static State   Pan        (const State & range, double cycles);
    static State   FitRange   (uint64_t first, uint64_t last);

private:
    static constexpr size_t  kMaxStates = 100;

    static State   MakeState (double first, double span);

    State               m_state;
    std::vector<State>  m_back;
    std::vector<State>  m_forward;
};
