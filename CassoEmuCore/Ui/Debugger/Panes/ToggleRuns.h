#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleRuns
//
//  The toggles of a speaker or a cassette output as the sounds they make. A run
//  is a tone while each cycle, two toggles, takes about as long as its first
//  one, and ends when that changes. Toggles with no steady rate are one run up
//  to a pause, or until a tone begins.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class ToggleRuns
{
public:
    static constexpr double  kClockHz = 1020484.0;

    struct Run
    {
        uint64_t  firstCycle = 0;
        uint64_t  lastCycle  = 0;
        size_t    count      = 0;
        bool      isTone     = true;     // every cycle so far is as long as the first
    };

    void    Restart ();
    void    End     () { m_current.reset(); }

    //  The first row of the run a toggle is in, or `index`.
    size_t  Add     (uint64_t cycle, size_t index);

    //  "440 Hz (A4) for 250 ms", or "Toggled 312 times in 40 ms", for the run
    //  of a first row.
    std::wstring  Format (size_t first) const;

    //  The runs, each by its first row, and a run's tone in Hz, or 0 for one
    //  with no steady rate.
    const std::map<size_t, Run> &  GetRuns () const { return m_runs; }
    static double                  GetRate (const Run & run);

    //  "250 ms" or "1.2 s".
    static std::string  FormatLength (uint64_t cycles);

private:
    //  Half a cycle of the lowest tone a run can have, 20 Hz.
    static constexpr uint64_t  kMaxGap      = 25'512;
    static constexpr size_t    kToneToggles = 6;     // the fewest a tone has

    static bool  IsSame (uint64_t period, uint64_t other);

    void  Begin (uint64_t cycle, size_t index);

    std::map<size_t, Run>  m_runs;             // by first row
    std::optional<size_t>  m_current;
    uint64_t               m_previous = 0;     // the toggle before the last
    uint64_t               m_period   = 0;     // the run's first two toggles' cycle, or the last one's of a run that isn't a tone
    size_t                 m_steady   = 0;     // the toggles in a row with the same cycle, in a run that isn't a tone
};
