#include "Pch.h"

#include "Ui/Debugger/Panes/ToggleRuns.h"
#include "Core/TextEncoding.h"
#include "Debugger/DeviceValueText.h"
#include "Ui/Debugger/DebuggerStatusText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleRuns::Restart
//
////////////////////////////////////////////////////////////////////////////////

void ToggleRuns::Restart()
{
    m_runs.clear();
    m_current.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleRuns::IsSame
//
////////////////////////////////////////////////////////////////////////////////

bool ToggleRuns::IsSame (uint64_t period, uint64_t other)
{
    constexpr uint64_t  kFraction = 16;
    constexpr uint64_t  kSlack    = 8;
    uint64_t            apart     = (period > other) ? period - other : other - period;



    return apart <= period / kFraction + kSlack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleRuns::Begin
//
////////////////////////////////////////////////////////////////////////////////

void ToggleRuns::Begin (uint64_t cycle, size_t index)
{
    m_runs[index] = { cycle, cycle, 1, true };
    m_current     = index;
    m_previous    = cycle;
    m_period      = 0;
    m_steady      = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleRuns::Add
//
//  A run that isn't a tone ends once enough toggles in a row have the same
//  cycle, and the tone has a row from there on.
//
////////////////////////////////////////////////////////////////////////////////

size_t ToggleRuns::Add (uint64_t cycle, size_t index)
{
    Run       * run    = m_current.has_value() ? &m_runs[*m_current] : nullptr;
    uint64_t    period = cycle - m_previous;



    if (run == nullptr || cycle < run->lastCycle || cycle - run->lastCycle > kMaxGap)
    {
        Begin (cycle, index);
        return index;
    }

    if (run->count >= 2 && m_period == 0)
    {
        m_period = period;
    }
    else if (run->count >= 2 && !IsSame (m_period, period))
    {
        if (run->isTone && run->count >= kToneToggles)
        {
            Begin (cycle, index);
            return index;
        }

        run->isTone = false;
        m_period    = period;
        m_steady    = 0;
    }
    else if (!run->isTone && ++m_steady >= kToneToggles)
    {
        Begin (cycle, index);
        return index;
    }

    m_previous     = run->lastCycle;
    run->lastCycle = cycle;
    run->count++;

    return *m_current;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleRuns::FormatLength
//
////////////////////////////////////////////////////////////////////////////////

std::string ToggleRuns::FormatLength (uint64_t cycles)
{
    constexpr double  kMsPerSecond = 1000.0;
    constexpr double  kTenth       = 10.0;
    constexpr double  kShortest    = 0.1;
    double            ms           = (double) cycles * kMsPerSecond / kClockHz;



    if (ms >= kMsPerSecond)
    {
        return std::format ("{:.1f} s", ms / kMsPerSecond);
    }

    if (ms < kShortest)
    {
        return std::format ("{} cycles", cycles);
    }

    return (ms >= kTenth) ? std::format ("{:.0f} ms", ms) : std::format ("{:.1f} ms", ms);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleRuns::GetRate
//
//  Two toggles are one cycle of the tone, so its rate is half the toggles'.
//
////////////////////////////////////////////////////////////////////////////////

double ToggleRuns::GetRate (const Run & run)
{
    if (!run.isTone || run.count < kToneToggles || run.lastCycle == run.firstCycle)
    {
        return 0.0;
    }

    return kClockHz * (double) (run.count - 1) / (2.0 * (double) (run.lastCycle - run.firstCycle));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleRuns::Format
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ToggleRuns::Format (size_t first) const
{
    std::map<size_t, Run>::const_iterator  found  = m_runs.find (first);
    uint64_t                               cycles = 0;
    double                                 hz     = 0.0;



    if (found == m_runs.end())
    {
        return std::wstring();
    }

    cycles = found->second.lastCycle - found->second.firstCycle;
    hz     = GetRate (found->second);

    if (hz <= 0.0)
    {
        return std::format (L"Toggled {} times in {}", DebuggerStatusText::FormatCount (found->second.count), TextEncoding::NarrowToWide (FormatLength (cycles)));
    }

    return TextEncoding::NarrowToWide (std::format ("{} for {}", DeviceValueText::FormatTone (hz), FormatLength (cycles + (uint64_t) (kClockHz / (2.0 * hz)))));
}
