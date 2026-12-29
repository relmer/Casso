#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"
#include "Ui/Debugger/Panes/TransferTracker.h"
#include "Ui/Debugger/Panes/ZmodemHeader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRuns
//
//  The serial log's bytes grouped into runs, one for each row of the list. A
//  run is bytes one port sent, received or lost, one after another, with the
//  same receive errors. Bytes going the other way don't end it, so a line and
//  its echo are two runs and not a run for each byte. It ends:
//
//      after a line of text and its CR, LF or both
//      after kMaxBytes
//      at a pause longer than kMaxPauseCycles
//      once more than kMaxTurnBytes went the other way, an answer and not
//      an echo
//      when the port's connection opens or closes
//      after a file transfer's block, header, or packet, which is one run
//      whatever its length and bytes
//      at a row that is not an event, such as a reset
//
//  A run is identified by the index of its first byte's row. Build continues
//  from the rows of the last call, or starts again.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class SerialLogRuns
{
public:
    using Rows = std::vector<IoLogRow>;

    static constexpr size_t    kMaxBytes       = 64;
    static constexpr uint64_t  kMaxPauseCycles = 512'000;    // half a second at 1 MHz
    static constexpr size_t    kMaxTurnBytes   = 4;

    static bool  IsByte (const IoEvent & event);

    //  With `isRestart`, or fewer rows than before, every run is made again.
    void    Build           (const Rows & rows, bool isRestart);

    //  The rows before the first run a newer row can add a byte to.
    size_t  GetSettledCount () const { return m_settledCount; }

    bool    IsFirst         (size_t index) const { return index < m_first.size() && m_first[index] == index; }

    //  The first byte of the run a byte is in; the index passed in for a row
    //  that is not a byte.
    size_t  GetFirst        (size_t index) const { return (index < m_first.size() && m_first[index] != kNone) ? m_first[index] : index; }

    //  What a run that is a file transfer's frame is, or null.
    const TransferContext *  GetFrame (size_t first) const;

    //  The run's bytes from before the machine's position `before`.
    void    GetBytes        (const Rows & rows, size_t first, uint64_t before, std::vector<Byte> & outBytes) const;

    //  The same bytes' rows.
    void    GetRows         (const Rows & rows, size_t first, uint64_t before, std::vector<size_t> & outRows) const;

private:
    static constexpr size_t  kTailRows = 3;
    static constexpr size_t  kNone     = SIZE_MAX;

    struct Run
    {
        size_t    first      = 0;
        size_t    last       = 0;
        size_t    count      = 0;
        size_t    turnCount  = 0;    // bytes the other way since the last byte
        uint64_t  lastCycle  = 0;
        Byte      errors     = 0;
        bool      hasText    = false;
        bool      hasReturn  = false;    // a CR after text
        bool      isLineDone = false;    // an LF after text

        //  The last rows and their bytes, the newest first.
        std::array<std::pair<size_t, Byte>, kTailRows>  tail = {};

        //  A file transfer's frame, as far as it goes, and its first bytes.
        std::unique_ptr<ITransferFrame>  frame;
        TransferContext                  context;
        ITransferFrame::Status           status = ITransferFrame::Status::None;
        std::vector<Byte>                head;
    };

    using Key = std::pair<Byte, IoEventKind>;    // the port, and which way

    static Byte  GetCharacter (Byte value);
    static bool  IsPadded     (const Run & run) { return run.count > 0 && run.frame == nullptr && run.tail[0].second == ZmodemHeader::kPad; }

    bool  CanExtend      (const Run & run, const IoLogRow & row) const;
    bool  IsInReply      (const Run & run, const Key & key) const;
    bool  IsHeaderStart  (const Run & run, Byte port, bool isSent, Byte value) const;
    void  StartHeader    (Run & run, Byte port);
    void  StartFrame     (Run & run, const TransferContext & context);
    void  AddToFrame     (Run & run, Byte port, bool isSent, Byte value);
    void  RetryAsKermit  (Run & run, Byte port);

    void  AddByte     (const IoLogRow & row, size_t index);
    void  ClosePort   (Byte port);
    void  CloseEnded  (const Rows & rows);

    std::vector<size_t>  m_next;             // each byte's next in its run, or kNone
    std::vector<size_t>  m_first;            // and the first of its run, or kNone
    std::map<Key, Run>   m_open;
    TransferTracker      m_transfers;
    size_t               m_settledCount = 0;

    std::map<size_t, TransferContext>  m_frames;    // by a run's first row
};
