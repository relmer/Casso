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
            CloseAll (rows);
        }
        else if (rows[i].event.kind == IoEventKind::SerialConnection)
        {
            ClosePort (rows, rows[i].event.chip);
        }
        else if (IsByte (rows[i].event))
        {
            AddByte (rows, i);
        }
    }

    CloseEnded (rows);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::GetKey
//
//  A lost byte arrived with the received ones.
//
////////////////////////////////////////////////////////////////////////////////

SerialLogRuns::Key SerialLogRuns::GetKey (const IoEvent & event)
{
    return { event.chip, (event.kind == IoEventKind::SerialSent) ? IoEventKind::SerialSent : IoEventKind::SerialReceived };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::IsCommand
//
//  Whether a run is the start of a modem command with `next` after it. One typed
//  a key at a time can have long pauses in it.
//
////////////////////////////////////////////////////////////////////////////////

bool SerialLogRuns::IsCommand (
    const Run  & run,
    Byte         next)
{
    static constexpr std::string_view  kAttention = "AT";
    static constexpr std::string_view  kRepeat    = "A/";
    std::string                        text       = run.begin;



    if (text.size() < kAttention.size())
    {
        text += (char) std::toupper (GetCharacter (next));
    }

    return !run.hasReturn && !run.isLineDone && (text == kAttention || text == kRepeat);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::IsPaused
//
////////////////////////////////////////////////////////////////////////////////

bool SerialLogRuns::IsPaused (
    const Run  & run,
    uint64_t     cycle)
{
    return cycle < run.lastCycle || cycle - run.lastCycle > kMaxPauseCycles;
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
    bool  isCommand   = IsCommand (run, row.event.value) && row.cycle >= run.lastCycle && row.cycle - run.lastCycle <= kMaxCommandPauseCycles;
    bool  isSameLine  = !run.isLineDone && (!run.hasReturn || GetCharacter (row.event.value) == s_kLineFeed);
    bool  isNewFrame  = run.turnCount > 0 && (XmodemFrame::IsStart (row.event.value) || KermitPacket::IsStart (row.event.value));
    bool  isOtherwise = row.event.kind == IoEventKind::SerialReceived && run.errors.value_or (row.event.reg) != row.event.reg;



    if (IsPaused (run, row.cycle) && (run.frame != nullptr || !isCommand))
    {
        return false;
    }

    if (run.frame != nullptr)
    {
        return (run.status == ITransferFrame::Status::Whole) ? run.frame->IsTail (row.event.value) : !run.frame->IsRestart (row.event.value);
    }

    if (isOtherwise)
    {
        return false;
    }

    if ((IsPadded (run) && row.event.value == ZmodemEscape::kZdle) || IsInReply (run, GetKey (row.event)))
    {
        return true;
    }

    return isSameLine && !isNewFrame && run.count < kMaxBytes && run.turnCount <= kMaxTurnBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::IsBlockStart
//
//  Whether a byte in the middle of a run may be a block's first, with no byte
//  sent the other way before it. The log may be of a block that begins right
//  after a prompt, or after the echo of the request for it.
//
////////////////////////////////////////////////////////////////////////////////

bool SerialLogRuns::IsBlockStart (
    const Run       & run,
    const IoLogRow  & row) const
{
    Key                             key     = GetKey (row.event);
    std::optional<TransferContext>  context;



    if (run.frame != nullptr || run.count == 0 || !XmodemFrame::IsStart (row.event.value) || IsInReply (run, key))
    {
        return false;
    }

    context = m_transfers.Begin (key.first, key.second == IoEventKind::SerialSent, row.event.value);

    return context.has_value() && context->kind == TransferContext::Kind::Xmodem;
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



    if (run.count == 0 || run.count >= size || run.turnCount > kMaxTurnBytes)
    {
        return false;
    }

    first = run.tail[run.count - 1].second;

    return first == kAck || first == kNak;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::Append
//
//  Line ends before a run's text are part of it: a modem sends CR and LF on
//  both sides of a result.
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::Append (
    Run             & run,
    const IoLogRow  & row,
    size_t            index)
{
    constexpr size_t  kBeginBytes = 2;
    Byte              character   = GetCharacter (row.event.value);
    bool              isLineEnd   = character == s_kCarriageReturn || character == s_kLineFeed;



    if (!isLineEnd && run.begin.size() < kBeginBytes)
    {
        run.begin += (char) std::toupper (character);
    }

    if (row.event.kind == IoEventKind::SerialReceived && !run.errors.has_value())
    {
        run.errors = row.event.reg;
    }

    run.isLineDone = run.hasText && character == s_kLineFeed;
    run.hasReturn  = run.hasText && character == s_kCarriageReturn;
    run.hasText    = run.hasText || !isLineEnd;
    run.last       = index;
    run.lastCycle  = row.cycle;
    run.turnCount  = 0;
    run.count++;

    std::shift_right (run.tail.begin(), run.tail.end(), 1);
    run.tail[0] = { index, row.event.value };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::AddByte
//
//  The byte goes at the end of its port and direction's run, or starts one.
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::AddByte (
    const Rows  & rows,
    size_t        index)
{
    const IoLogRow  & row        = rows[index];
    Key               key        = GetKey (row.event);
    bool              isSent     = key.second == IoEventKind::SerialSent;
    auto              found      = m_open.find (key);
    bool              isExtended = false;
    Run               added;



    if (found != m_open.end() && found->second.before != nullptr && !CanExtend (found->second, row))
    {
        Rejoin (rows, found->second, key);
    }

    isExtended = found != m_open.end() && CanExtend (found->second, row);

    if (isExtended && IsBlockStart (found->second, row))
    {
        added.before = std::make_unique<Run> (std::move (found->second));
        isExtended   = false;
    }

    if (isExtended)
    {
        m_next[found->second.last] = index;
    }
    else
    {
        added.first = index;
        found       = m_open.insert_or_assign (key, std::move (added)).first;

        std::optional<TransferContext>  context = m_transfers.Begin (key.first, isSent, row.event.value);

        if (context.has_value())
        {
            StartFrame (found->second, *context);
        }
    }

    Run  & run = found->second;

    if (IsHeaderStart (run, key.first, isSent, row.event.value))
    {
        StartHeader (run, key.first);
    }
    else if (IsCancelStart (run, row.event.value))
    {
        StartCancel (run, key);
    }

    m_first[index] = run.first;

    Append     (run, row, index);
    AddToFrame (rows, run, key, row.event.value);

    for (auto & [otherKey, other] : m_open)
    {
        if (otherKey.first == key.first && otherKey.second != key.second)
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
//  SerialLogRuns::IsCancelStart
//
//  A CAN in ZMODEM data is a ZDLE, and one is never right after another. Two of
//  them are the start of a cancel.
//
////////////////////////////////////////////////////////////////////////////////

bool SerialLogRuns::IsCancelStart (
    const Run  & run,
    Byte         value)
{
    bool  isInData = run.frame != nullptr && run.context.kind == TransferContext::Kind::ZmodemData && run.status == ITransferFrame::Status::Partial;



    return isInData && run.count > 0 && run.tail[0].second == ZmodemEscape::kZdle && value == ZmodemEscape::kZdle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::StartCancel
//
//  A new run from the CAN at the end of this one, which has the data before it.
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::StartCancel (
    Run        & run,
    const Key  & key)
{
    bool  isSent = key.second == IoEventKind::SerialSent;
    Run   cancel;



    cancel.first     = run.tail[0].first;
    cancel.last      = run.last;
    cancel.lastCycle = run.lastCycle;
    cancel.errors    = run.errors;
    cancel.hasText   = true;
    cancel.count     = 1;
    cancel.tail[0]   = run.tail[0];

    if (run.count > 1)
    {
        m_next[run.tail[1].first] = kNone;
    }
    else
    {
        m_frames.erase (run.first);
    }

    m_first[cancel.first] = cancel.first;

    m_transfers.Fail     (key.first, isSent);
    m_transfers.AddOther (key.first, isSent, ZmodemEscape::kZdle);

    run = std::move (cancel);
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
    const Rows  & rows,
    Run         & run,
    const Key   & key,
    Byte          value)
{
    Byte  port     = key.first;
    bool  isSent   = key.second == IoEventKind::SerialSent;
    bool  wasWhole = run.status == ITransferFrame::Status::Whole;



    if (run.frame == nullptr)
    {
        m_transfers.AddOther (port, isSent, value);
        return;
    }

    run.status = run.frame->Add (value);

    if (run.before != nullptr && run.status == ITransferFrame::Status::None)
    {
        Rejoin (rows, run, key);
        return;
    }

    if (run.before != nullptr && static_cast<const XmodemFrame &> (*run.frame).HasHead())
    {
        run.before.reset();
    }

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
//  SerialLogRuns::Rejoin
//
//  A run that began in the middle of another isn't a block, so its bytes are the
//  other's.
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::Rejoin (
    const Rows  & rows,
    Run         & run,
    const Key   & key)
{
    Run   whole  = std::move (*run.before);
    bool  isSent = key.second == IoEventKind::SerialSent;



    m_next[whole.last] = run.first;
    m_frames.erase   (run.first);
    m_transfers.Fail (key.first, isSent);

    for (size_t i = run.first; i != kNone; i = m_next[i])
    {
        m_first[i] = whole.first;

        Append               (whole, rows[i], i);
        m_transfers.AddOther (key.first, isSent, rows[i].event.value);
    }

    whole.turnCount = run.turnCount;
    run             = std::move (whole);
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
//  SerialLogRuns::CloseAll
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::CloseAll (const Rows & rows)
{
    for (auto & [key, run] : m_open)
    {
        if (run.before != nullptr)
        {
            Rejoin (rows, run, key);
        }
    }

    m_open.clear();
    m_transfers.Clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::ClosePort
//
////////////////////////////////////////////////////////////////////////////////

void SerialLogRuns::ClosePort (
    const Rows  & rows,
    Byte          port)
{
    for (auto & [key, run] : m_open)
    {
        if (key.first == port && run.before != nullptr)
        {
            Rejoin (rows, run, key);
        }
    }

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



    for (auto & [key, run] : m_open)
    {
        if (run.before != nullptr && newest > run.lastCycle && IsPaused (run, newest))
        {
            Rejoin (rows, run, key);
        }
    }

    std::erase_if (m_open, [this, newest] (const auto & entry)
    {
        const Run  & run      = entry.second;
        uint64_t     maxPause = (run.frame == nullptr && (IsCommand (run, 'T') || IsCommand (run, '/'))) ? kMaxCommandPauseCycles : kMaxPauseCycles;
        bool         isPaused = newest > run.lastCycle && newest - run.lastCycle > maxPause;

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
        m_settledCount = std::min (m_settledCount, (run.before != nullptr) ? run.before->first : run.first);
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





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns::CountArrivals
//
////////////////////////////////////////////////////////////////////////////////

SerialLogRuns::Arrivals SerialLogRuns::CountArrivals (
    const Rows  & rows,
    size_t        first,
    uint64_t      before) const
{
    Arrivals  counts;



    for (size_t i = first; i < rows.size() && i < m_next.size() && rows[i].position < before; i = m_next[i])
    {
        counts.lost     += (rows[i].event.kind == IoEventKind::SerialOverrun)  ? 1 : 0;
        counts.received += (rows[i].event.kind == IoEventKind::SerialReceived) ? 1 : 0;
        counts.errors   |= (rows[i].event.kind == IoEventKind::SerialReceived) ? rows[i].event.reg : 0;
    }

    return counts;
}
