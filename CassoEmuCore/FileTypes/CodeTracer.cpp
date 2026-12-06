#include "Pch.h"

#include "FileTypes/CodeTracer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CodeTracer::CodeTracer
//
////////////////////////////////////////////////////////////////////////////////

CodeTracer::CodeTracer (const ICodeTraceTarget & target, uint32_t begin, uint32_t end) :
    m_target  (target),
    m_begin   (begin),
    m_end     ((std::max) (begin, end)),
    m_covered (m_end - m_begin, false)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeTracer::MarkData
//
////////////////////////////////////////////////////////////////////////////////

void CodeTracer::MarkData (uint32_t address, uint32_t length)
{
    for (uint32_t at = address; at < address + length; at++)
    {
        if (IsInRange (at))
        {
            m_covered[at - m_begin] = true;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeTracer::Follow
//
////////////////////////////////////////////////////////////////////////////////

void CodeTracer::Follow (uint32_t start, CodeWidths widths)
{
    Run (start, widths, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeTracer::TryFollow
//
////////////////////////////////////////////////////////////////////////////////

bool CodeTracer::TryFollow (uint32_t start, CodeWidths widths)
{
    return Run (start, widths, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeTracer::FollowGaps
//
//  Trials over the runs on no path yet, again after each pass that finds
//  code, since new code can make a new gap's start.
//
////////////////////////////////////////////////////////////////////////////////

void CodeTracer::FollowGaps (const std::set<uint32_t> & starts)
{
    bool  found = true;



    while (found)
    {
        found = false;

        for (uint32_t start : GetTrialStarts (starts))
        {
            if (!IsCovered (start) && TryFollow (start))
            {
                found = true;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeTracer::IsCovered
//
////////////////////////////////////////////////////////////////////////////////

bool CodeTracer::IsCovered (uint32_t address) const
{
    return IsInRange (address) && m_covered[address - m_begin];
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeTracer::Run
//
//  Follows each path from `start`. A trial's code is added only if every
//  path succeeds; code from a known start is always added.
//
////////////////////////////////////////////////////////////////////////////////

bool CodeTracer::Run (uint32_t start, CodeWidths widths, bool trial)
{
    Trace  trace;



    if (!IsInRange (start))
    {
        return false;
    }

    trace.covered = m_covered;
    trace.pending.push_back (Pending { start, widths });

    while (!trace.pending.empty())
    {
        Pending  from = trace.pending.back();

        trace.pending.pop_back();

        if (!FollowPath (from, trial, trace))
        {
            return false;
        }
    }

    m_covered = std::move (trace.covered);
    m_code.merge (trace.code);
    m_inlineData.merge (trace.inlineData);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeTracer::FollowPath
//
//  Steps from `from` until execution stops, adding each target in range to
//  the pending list. A path fails only in a trial: at the end of the range,
//  at data or the middle of an instruction, or at a step that isn't code or
//  looks like data.
//
////////////////////////////////////////////////////////////////////////////////

bool CodeTracer::FollowPath (const Pending & from, bool trial, Trace & ioTrace) const
{
    uint32_t    at     = from.address;
    CodeWidths  widths = from.widths;



    while (true)
    {
        CodeStep    step;
        CodeWidths  start = widths;
        uint32_t    next  = 0;

        if (!IsInRange (at))
        {
            return !trial;
        }

        if (ioTrace.code.contains (at) || m_code.contains (at))
        {
            return true;
        }

        if (ioTrace.covered[at - m_begin] || m_target.IsNotCode (at) ||
            !m_target.TryStep (at, widths, step) || step.length == 0 || at + step.length > m_end ||
            std::any_of (ioTrace.covered.begin() + (at - m_begin) + 1, ioTrace.covered.begin() + (at - m_begin) + step.length, [] (bool b) { return b; }) ||
            (trial && step.looksLikeData))
        {
            return !trial;
        }

        if (trial && ++ioTrace.count > kMaxTrialSteps)
        {
            return false;
        }

        ioTrace.code.emplace (at, start);
        std::fill_n (ioTrace.covered.begin() + (at - m_begin), step.length, true);
        next = at + step.length;

        for (uint32_t target : step.targets)
        {
            if (IsInRange (target))
            {
                ioTrace.pending.push_back (Pending { target, widths });
            }
        }

        if (step.inlineData > 0)
        {
            uint32_t  end = (std::min) (next + step.inlineData, m_end);

            ioTrace.inlineData.emplace (next, end - next);
            std::fill (ioTrace.covered.begin() + (next - m_begin), ioTrace.covered.begin() + (end - m_begin), true);
            next = end;
        }

        if (step.stops)
        {
            return true;
        }

        at = next;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeTracer::GetTrialStarts
//
//  In each run of bytes on no path yet: its first byte, its first byte that
//  isn't zero, and each of `starts` in it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint32_t> CodeTracer::GetTrialStarts (const std::set<uint32_t> & starts) const
{
    std::vector<uint32_t>  trials;
    uint32_t               at     = m_begin;



    while (at < m_end)
    {
        uint32_t  end     = at;
        uint32_t  nonzero = at;
        Byte      value   = 0;

        if (IsCovered (at))
        {
            at++;
            continue;
        }

        for (; end < m_end && !IsCovered (end); end++)
        {
        }

        for (; nonzero < end && m_target.TryRead (nonzero, value) && value == 0; nonzero++)
        {
        }

        trials.push_back (at);

        if (nonzero != at && nonzero < end)
        {
            trials.push_back (nonzero);
        }

        for (auto start = starts.upper_bound (at); start != starts.end() && *start < end; ++start)
        {
            trials.push_back (*start);
        }

        at = end;
    }

    return trials;
}
