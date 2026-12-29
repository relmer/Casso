#include "Pch.h"

#include "Ui/Debugger/Panes/SerialLogRuns.h"

#include "Ui/Debugger/Panes/KermitPacket.h"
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
        m_transfers.Clear();
        m_frames.clear();
        i = 0;
    }

    m_next.resize  (rows.size(), kNone);
    m_first.resize (rows.size(), kNone);

    for (; i < rows.size(); i++)
    {
        if (rows[i].kind != DebugLogRowKind::Event)
        {
            m_open.clear();
            m_transfers.Clear();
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
//  A file transfer's frame begins a run when the other end sent a byte, its
//  ACK or its request for the frame, since the last one. ZMODEM's begins with
//  an asterisk and a ZDLE, wherever they are.
//
////////////////////////////////////////////////////////////////////////////////

bool SerialLogRuns::CanExtend (
    const Run       & run,
    const IoLogRow  & row) const
{
    bool  isLater    = row.cycle >= run.lastCycle && row.cycle - run.lastCycle <= kMaxPauseCycles;
    bool  isSameLine = !run.isLineDone && (!run.hasReturn || GetCharacter (row.event.value) == s_kLineFeed);
    bool  isNewFrame = run.turnCount > 0 && (XmodemFrame::IsStart (row.event.value) || KermitPacket::IsStart (row.event.value));



    if (!isLater || row.event.reg != run.errors)
    {
        return false;
    }

    if (run.frame != nullptr)
    {
        return (run.status == ITransferFrame::Status::Whole) ? run.frame->IsTail (row.event.value) : !run.frame->IsRestart (row.event.value);
    }

    if ((IsPadded (run) && row.event.value == ZmodemEscape::kZdle) || IsInReply (run, { row.event.chip, row.event.kind }))
    {
        return true;
    }

    return isSameLine && !isNewFrame && run.count < kMaxBytes && run.turnCount <= kMaxTurnBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::IsInReply
//
//  Whether a run is an ACK or NAK with a block's number to come. The number
//  can have the value of an SOH or a line end, and the other end can be
//  sending blocks at the same time.
//
////////////////////////////////////////////////////////////////////////////////

bool SerialLogRuns::IsInReply (
    const Run  & run,
    const Key  & key) const
{
    constexpr Byte  kAck  = 0x06;
    constexpr Byte  kNak  = 0x15;
    size_t          size  = m_transfers.GetReplySize (key.first, key.second == IoEventKind::SerialSent);
    Byte            first = 0;



    if (run.count == 0 || run.count >= size || run.turnCount > kMaxTurnBytes || key.second == IoEventKind::SerialOverrun)
    {
        return false;
    }

    first = run.tail[run.count - 1].second;

    return first == kAck || first == kNak;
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
    bool  isLost    = row.event.kind == IoEventKind::SerialOverrun;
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
        found->second.errors = row.event.reg;

        std::optional<TransferContext>  context = isLost ? std::nullopt : m_transfers.Begin (row.event.chip, isSent, row.event.value);

        if (context.has_value())
        {
            StartFrame (found->second, *context);
        }
    }

    Run  & run = found->second;

    if (!isLost && IsHeaderStart (run, row.event.chip, isSent, row.event.value))
    {
        StartHeader (run, row.event.chip);
    }

    m_first[index] = run.first;

    run.isLineDone = run.hasText && character == s_kLineFeed;
    run.hasReturn  = run.hasText && character == s_kCarriageReturn;
    run.hasText    = run.hasText || !isLineEnd;
    run.last       = index;
    run.lastCycle  = row.cycle;
    run.turnCount  = 0;
    run.count++;

    std::shift_right (run.tail.begin(), run.tail.end(), 1);
    run.tail[0] = { index, row.event.value };

    if (!isLost)
    {
        AddToFrame (run, row.event.chip, isSent, row.event.value);
    }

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
//  SerialLogRuns::IsHeaderStart
//
//  A ZMODEM header can follow text with no line end, and can follow part of a
//  run of data when the receiver ends it. An asterisk and a ZDLE are data
//  anywhere else.
//
////////////////////////////////////////////////////////////////////////////////

bool SerialLogRuns::IsHeaderStart (
    const Run  & run,
    Byte         port,
    bool         isSent,
    Byte         value) const
{
    constexpr size_t  kMaxPads  = 2;
    bool              isPadded  = run.count > 0 && run.tail[0].second == ZmodemHeader::kPad;
    bool              isInData  = run.frame != nullptr && run.context.kind == TransferContext::Kind::ZmodemData && run.status == ITransferFrame::Status::Partial;
    bool              isAllPads = run.count == 1 || (run.count == kMaxPads && run.tail[1].second == ZmodemHeader::kPad);



    if (!isPadded || value != ZmodemEscape::kZdle)
    {
        return false;
    }

    return run.frame == nullptr || (isInData && (isAllPads || m_transfers.IsDataEnding (port, isSent)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::StartHeader
//
//  A new run from the asterisks at the end of this one, which has the rest.
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::StartHeader (
    Run  & run,
    Byte   port)
{
    size_t  pads   = (run.count > 1 && run.tail[1].second == ZmodemHeader::kPad) ? 2 : 1;
    size_t  before = (run.count > pads) ? run.tail[pads].first : kNone;
    Run     header;



    header.first     = run.tail[pads - 1].first;
    header.last      = run.last;
    header.lastCycle = run.lastCycle;
    header.errors    = run.errors;

    if (before != kNone)
    {
        m_next[before] = kNone;
    }

    StartFrame (header, m_transfers.MakeContext (port, TransferContext::Kind::ZmodemHeader));

    for (size_t i = pads; i-- > 0;)
    {
        m_first[run.tail[i].first] = header.first;
        header.tail[i]             = run.tail[i];
        header.status              = header.frame->Add (ZmodemHeader::kPad);
        header.count++;
    }

    run = std::move (header);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::StartFrame
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::StartFrame (
    Run                    & run,
    const TransferContext  & context)
{
    run.context = context;
    run.frame   = TransferFrame::Make (context);
    run.status  = ITransferFrame::Status::Partial;

    m_frames.insert_or_assign (run.first, context);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::AddToFrame
//
//  A run whose first bytes turn out not to be a frame's goes on as any other.
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::AddToFrame (
    Run  & run,
    Byte   port,
    bool   isSent,
    Byte   value)
{
    bool  wasWhole = run.status == ITransferFrame::Status::Whole;



    if (run.frame == nullptr)
    {
        m_transfers.AddOther (port, isSent, value);
        return;
    }

    run.status = run.frame->Add (value);

    if (run.context.kind == TransferContext::Kind::Xmodem && run.head.size() < kTailRows)
    {
        run.head.push_back (value);
    }

    if (run.status == ITransferFrame::Status::None && run.context.kind == TransferContext::Kind::Xmodem && run.count == run.head.size())
    {
        RetryAsKermit (run, port);
    }

    if (run.status == ITransferFrame::Status::None)
    {
        m_transfers.Fail     (port, isSent);
        m_transfers.AddOther (port, isSent, value);
        m_frames.erase       (run.first);
        run.frame.reset();
    }
    else if (run.status == ITransferFrame::Status::Whole && !wasWhole)
    {
        m_transfers.Finish (port, isSent, *run.frame, run.context);
        m_frames.insert_or_assign (run.first, run.context);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::RetryAsKermit
//
//  A Kermit packet begins with an SOH, as a block does.
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::RetryAsKermit (
    Run  & run,
    Byte   port)
{
    StartFrame (run, m_transfers.MakeContext (port, TransferContext::Kind::Kermit));

    for (Byte value : run.head)
    {
        run.status = (run.status == ITransferFrame::Status::Partial) ? run.frame->Add (value) : run.status;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::GetFrame
//
////////////////////////////////////////////////////////////////////////////////

const TransferContext * SerialLogRuns::GetFrame (size_t first) const
{
    auto  found = m_frames.find (first);



    return (found == m_frames.end()) ? nullptr : &found->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::ClosePort
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::ClosePort (Byte port)
{
    std::erase_if (m_open, [port] (const auto & entry) { return entry.first.first == port; });

    m_transfers.Clear (port);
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



    std::erase_if (m_open, [this, newest] (const auto & entry)
    {
        const Run  & run      = entry.second;
        bool         isPaused = newest > run.lastCycle && newest - run.lastCycle > kMaxPauseCycles;

        if (run.frame != nullptr)
        {
            return isPaused || (run.status == ITransferFrame::Status::Whole && run.frame->IsEnded());
        }

        if (IsPadded (run))
        {
            return isPaused;
        }

        return isPaused || (run.isLineDone && !IsInReply (run, entry.first)) || run.count >= kMaxBytes || run.turnCount > kMaxTurnBytes;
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
