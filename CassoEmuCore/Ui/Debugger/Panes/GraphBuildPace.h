#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GraphBuildPace
//
//  How often a log's graph is built from its rows while new ones come in. A
//  graph of many rows takes longer to build, so it is built less often, and the
//  builds take no more than a small part of the time. One of few rows is built
//  every time.
//
////////////////////////////////////////////////////////////////////////////////

class GraphBuildPace
{
public:
    using Clock = std::chrono::steady_clock;

    bool  IsDue (size_t rowCount) const { return rowCount < kFewRows || Clock::now() >= m_next; }
    void  Begin ()                      { m_begun = Clock::now(); }

    void  End ()
    {
        Clock::time_point  now = Clock::now();



        m_next = now + (now - m_begun) * kRests;
    }

private:
    static constexpr int     kRests   = 15;      // the time between builds, in builds
    static constexpr size_t  kFewRows = 4096;

    Clock::time_point  m_begun;
    Clock::time_point  m_next;
};
