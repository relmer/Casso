#include "Pch.h"

#include "Machines/Apple2/Common/ScanlineSwitchTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ScanlineSwitchTable::Reset
//
//  Every line and the current state become `state`. The next update sets the
//  time that later ones are measured from.
//
////////////////////////////////////////////////////////////////////////////////

void ScanlineSwitchTable::Reset (Byte state)
{
    m_lines.fill (state);

    m_current = state;
    m_hasTime = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScanlineSwitchTable::SetState
//
//  A switch access on the given cycle. An access that changes nothing
//  returns after the compare.
//
////////////////////////////////////////////////////////////////////////////////

void ScanlineSwitchTable::SetState (Byte newState, uint32_t cycleInFrame, uint64_t absoluteCycle)
{
    if (newState == m_current)
    {
        return;
    }

    Advance (cycleInFrame, absoluteCycle);

    m_current = newState;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScanlineSwitchTable::Advance
//
//  Writes the current state into the lines whose first displayed cycle came
//  after the last update and no later than this one. The lines come
//  from the cycle in the frame, and the absolute cycle detects a gap of a
//  frame or more, which covers every line. An absolute cycle far behind the
//  last one is a counter that restarted, so the gap is unknown and every line
//  is written.
//
////////////////////////////////////////////////////////////////////////////////

void ScanlineSwitchTable::Advance (uint32_t cycleInFrame, uint64_t absoluteCycle)
{
    bool  isBehind    = m_hasTime && absoluteCycle < m_lastAbsoluteCycle;
    bool  isFullFrame = !m_hasTime;
    int   firstLine   = 0;
    int   endLine     = 0;



    if (isBehind && m_lastAbsoluteCycle - absoluteCycle <= kMaxBackstep)
    {
        return;
    }

    isFullFrame = isFullFrame || isBehind || absoluteCycle - m_lastAbsoluteCycle >= VideoTiming::kCyclesPerFrame;

    if (isFullFrame)
    {
        StampLines (0, kLineCount);
    }
    else
    {
        firstLine = CountLinesStarted (m_lastCycleInFrame);
        endLine   = CountLinesStarted (cycleInFrame);

        if (cycleInFrame >= m_lastCycleInFrame)
        {
            StampLines (firstLine, endLine);
        }
        else
        {
            StampLines (firstLine, kLineCount);
            StampLines (0, endLine);
        }
    }

    m_hasTime           = true;
    m_lastCycleInFrame  = cycleInFrame;
    m_lastAbsoluteCycle = absoluteCycle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScanlineSwitchTable::CountLinesStarted
//
//  How many displayed lines have their first displayed cycle at or before
//  this cycle of the frame.
//
////////////////////////////////////////////////////////////////////////////////

int ScanlineSwitchTable::CountLinesStarted (uint32_t cycleInFrame)
{
    int  count = 0;



    if (cycleInFrame >= kBlankingCyclesPerLine)
    {
        count = static_cast<int> ((cycleInFrame - kBlankingCyclesPerLine) / VideoTiming::kCyclesPerScanline) + 1;
    }

    return std::min (count, kLineCount);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScanlineSwitchTable::StampLines
//
////////////////////////////////////////////////////////////////////////////////

void ScanlineSwitchTable::StampLines (int firstLine, int endLine)
{
    std::fill (m_lines.begin() + firstLine, m_lines.begin() + endLine, m_current);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScanlineSwitchTable::GetLineState
//
////////////////////////////////////////////////////////////////////////////////

Byte ScanlineSwitchTable::GetLineState (int line) const
{
    HRESULT  hr    = S_OK;
    Byte     state = m_current;



    CBRA (line >= 0 && line < kLineCount);

    state = m_lines[static_cast<size_t> (line)];

Error:
    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScanlineSwitchTable::IsUniform
//
//  True when one state covers the whole screen. The current state may differ
//  from it, after a change in vertical blanking.
//
////////////////////////////////////////////////////////////////////////////////

bool ScanlineSwitchTable::IsUniform() const
{
    return std::ranges::all_of (m_lines, [this] (Byte state) { return state == m_lines[0]; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScanlineSwitchTable::GetSignature
//
//  An FNV-1a hash of the lines' states.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ScanlineSwitchTable::GetSignature() const
{
    constexpr uint32_t  kFnvOffset = 2166136261u;
    constexpr uint32_t  kFnvPrime  = 16777619u;
    uint32_t            hash       = kFnvOffset;



    for (Byte state : m_lines)
    {
        hash = (hash ^ state) * kFnvPrime;
    }

    return hash;
}