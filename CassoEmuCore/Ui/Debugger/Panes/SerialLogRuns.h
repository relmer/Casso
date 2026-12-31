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
//  run is bytes one port sent, or bytes that arrived at it, one after another.
//  Bytes the port lost are in the run too, so text and blocks are whole. Bytes
//  going the other way don't end it, so a line and its echo are two runs and not
//  a run for each byte. It ends:
//
//      after a line of text and its CR, LF or both
//      after kMaxBytes
//      at a pause longer than kMaxPauseCycles, or for a modem command typed a
//      key at a time, longer than kMaxCommandPauseCycles
//      at a byte with other receive errors, outside a file transfer's block
//      once more than kMaxTurnBytes went the other way, an answer and not
//      an echo
//      when the port's connection opens or closes
//      after a file transfer's block, header, or packet, which is one run
//      whatever its length and bytes
//      before the CANs that cancel a transfer in the middle of ZMODEM data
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

    static constexpr uint64_t  kMaxCommandPauseCycles = 30'000'000;    // half a minute at 1 MHz

    //  How many of a run's bytes were received and lost, and the receive
    //  errors any of them had.
    struct Arrivals
    {
        size_t  received = 0;
        size_t  lost     = 0;
        Byte    errors   = 0;
    };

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

    Arrivals  CountArrivals (const Rows & rows, size_t first, uint64_t before) const;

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

        std::optional<Byte>  errors;     // of the bytes received
        std::string          begin;      // the first characters of its text, in capitals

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

        //  The run before a byte in the middle of it that may be a block's
        //  first. The two are one run again if it isn't.
        std::unique_ptr<Run>             before;
    };

    using Key = std::pair<Byte, IoEventKind>;    // the port, and SerialSent or SerialReceived

    static Key   GetKey       (const IoEvent & event);
    static Byte  GetCharacter (Byte value);
    static bool  IsPadded     (const Run & run) { return run.count > 0 && run.frame == nullptr && run.tail[0].second == ZmodemHeader::kPad; }

    static bool  IsPaused      (const Run & run, uint64_t cycle);
    static bool  IsCommand     (const Run & run, Byte next);
    static bool  IsCancelStart (const Run & run, Byte value);
    static void  Append        (Run & run, const IoLogRow & row, size_t index);

    bool  CanExtend      (const Run & run, const IoLogRow & row) const;
    bool  IsBlockStart   (const Run & run, const IoLogRow & row) const;
    bool  IsInReply      (const Run & run, const Key & key) const;
    bool  IsHeaderStart  (const Run & run, Byte port, bool isSent, Byte value) const;
    void  StartHeader    (Run & run, Byte port);
    void  StartCancel    (Run & run, const Key & key);
    void  StartFrame     (Run & run, const TransferContext & context);
    void  AddToFrame     (const Rows & rows, Run & run, const Key & key, Byte value);
    void  RetryAsKermit  (Run & run, Byte port);
    void  Rejoin         (const Rows & rows, Run & run, const Key & key);

    void  AddByte     (const Rows & rows, size_t index);
    void  CloseAll    (const Rows & rows);
    void  ClosePort   (const Rows & rows, Byte port);
    void  CloseEnded  (const Rows & rows);

    std::vector<size_t>  m_next;             // each byte's next in its run, or kNone
    std::vector<size_t>  m_first;            // and the first of its run, or kNone
    std::map<Key, Run>   m_open;
    TransferTracker      m_transfers;
    size_t               m_settledCount = 0;

    std::map<size_t, TransferContext>  m_frames;    // by a run's first row
};
