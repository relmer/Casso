#include "Pch.h"

#include "Ui/Debugger/Panes/SerialLogRuns.h"
#include "Ui/Debugger/Panes/XmodemFrame.h"





static constexpr Byte  s_kLineFeed       = 0x0A;
static constexpr Byte  s_kCarriageReturn = 0x0D;





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::IsByte
//
////////////////////////////////////////////////////////////////////////////////

bool SerialLogRuns::IsByte (const IoEvent & event)
{
    return event.kind == IoEventKind::SerialSent || event.kind == IoEventKind::SerialReceived || event.kind == IoEventKind::SerialOverrun;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::GetCharacter
//
//  Apple firmware sends text with the high bit set.
//
////////////////////////////////////////////////////////////////////////////////

Byte SerialLogRuns::GetCharacter (Byte value)
{
    constexpr Byte  kCharacterMask = 0x7F;



    return static_cast<Byte> (value & kCharacterMask);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::Build
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::Build (
    const Rows  & rows,
    bool          isRestart)
{
    size_t  i = m_next.size();



    if (isRestart || rows.size() < m_next.size())
    {
        m_next.clear();
        m_first.clear();
        m_open.clear();
        m_crcPorts.clear();
        i = 0;
    }

    m_next.resize  (rows.size(), kNone);
    m_first.resize (rows.size(), kNone);

    for (; i < rows.size(); i++)
    {
        if (rows[i].kind != DebugLogRowKind::Event)
        {
            m_open.clear();
        }
        else if (rows[i].event.kind == IoEventKind::SerialConnection)
        {
            ClosePort (rows[i].event.chip);
        }
        else if (IsByte (rows[i].event))
        {
            AddByte (rows[i], i);
        }
    }

    CloseEnded (rows);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::CanExtend
//
//  An XMODEM block begins a run when the other end sent a byte, its ACK or its
//  request for the block, since the last one.
//
////////////////////////////////////////////////////////////////////////////////

bool SerialLogRuns::CanExtend (
    const Run       & run,
    const IoLogRow  & row)
{
    bool  isLater    = row.cycle >= run.lastCycle && row.cycle - run.lastCycle <= kMaxPauseCycles;
    bool  isSameLine = !run.isLineDone && (!run.hasReturn || GetCharacter (row.event.value) == s_kLineFeed);
    bool  isNewBlock = run.turnCount > 0 && XmodemFrame::IsStart (row.event.value);



    if (run.isBlock)
    {
        return isLater && !run.isWhole && row.event.reg == run.errors;
    }

    return isLater && isSameLine && !isNewBlock && run.count < kMaxBytes && run.turnCount <= kMaxTurnBytes && row.event.reg == run.errors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::AddByte
//
//  The byte goes at the end of its port and direction's run, or starts one.
//  Line ends before a run's text are part of it: a modem sends CR and LF on
//  both sides of a result.
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::AddByte (
    const IoLogRow  & row,
    size_t            index)
{
    Key   key       = { row.event.chip, row.event.kind };
    bool  isSent    = row.event.kind == IoEventKind::SerialSent;
    Byte  character = GetCharacter (row.event.value);
    bool  isLineEnd = character == s_kCarriageReturn || character == s_kLineFeed;
    auto  found     = m_open.find (key);



    if (found != m_open.end() && CanExtend (found->second, row))
    {
        m_next[found->second.last] = index;
    }
    else
    {
        found                = m_open.insert_or_assign (key, Run()).first;
        found->second.first  = index;
        found->second.errors  = row.event.reg;
        found->second.isBlock = XmodemFrame::IsStart (row.event.value);
    }

    Run  & run = found->second;

    m_first[index] = run.first;

    run.isLineDone = run.hasText && character == s_kLineFeed;
    run.hasReturn  = run.hasText && character == s_kCarriageReturn;
    run.hasText    = run.hasText || !isLineEnd;
    run.last       = index;
    run.lastCycle  = row.cycle;
    run.turnCount  = 0;
    run.count++;

    AddToBlock (run, row.event.chip, row.event.value);

    for (auto & [otherKey, other] : m_open)
    {
        if (otherKey.first == key.first && (otherKey.second == IoEventKind::SerialSent) != isSent)
        {
            other.turnCount++;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::AddToBlock
//
//  A run whose first bytes turn out not to be an XMODEM block's goes on as
//  any other.
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::AddToBlock (
    Run  & run,
    Byte   port,
    Byte   value)
{
    if (!run.isBlock)
    {
        return;
    }

    run.block.push_back (value);
    run.isBlock = XmodemFrame::IsFrame (run.block, m_crcPorts.contains (port), run.isWhole);

    if (run.isWhole && XmodemFrame::HasCrc (run.block))
    {
        m_crcPorts.insert (port);
    }
    else if (run.isWhole)
    {
        m_crcPorts.erase (port);
    }

    if (!run.isBlock || run.isWhole)
    {
        run.block.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::ClosePort
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::ClosePort (Byte port)
{
    std::erase_if (m_open, [port] (const auto & entry) { return entry.first.first == port; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::CloseEnded
//
//  A run that later bytes cannot extend is closed. The oldest of the others
//  is where the settled rows end.
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::CloseEnded (const Rows & rows)
{
    uint64_t  newest = rows.empty() ? 0 : rows.back().cycle;



    std::erase_if (m_open, [newest] (const auto & entry)
    {
        const Run  & run      = entry.second;
        bool         isPaused = newest > run.lastCycle && newest - run.lastCycle > kMaxPauseCycles;

        if (run.isBlock)
        {
            return isPaused || run.isWhole;
        }

        return isPaused || run.isLineDone || run.count >= kMaxBytes || run.turnCount > kMaxTurnBytes;
    });

    m_settledCount = rows.size();

    for (const auto & [key, run] : m_open)
    {
        m_settledCount = std::min (m_settledCount, run.first);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::GetBytes
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::GetBytes (
    const Rows         & rows,
    size_t               first,
    uint64_t             before,
    std::vector<Byte>  & outBytes) const
{
    size_t  i = first;



    outBytes.clear();

    while (i < rows.size() && i < m_next.size() && rows[i].position < before)
    {
        outBytes.push_back (rows[i].event.value);
        i = m_next[i];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::GetRows
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::GetRows (
    const Rows           & rows,
    size_t                 first,
    uint64_t               before,
    std::vector<size_t>  & outRows) const
{
    size_t  i = first;



    outRows.clear();

    while (i < rows.size() && i < m_next.size() && rows[i].position < before)
    {
        outRows.push_back (i);
        i = m_next[i];
    }
}
