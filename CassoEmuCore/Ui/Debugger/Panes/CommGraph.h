#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"
#include "Debugger/IoEventLog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommLane
//
//  One lane of the serial or network log's graph, over a span of cycles: the
//  segments where its level is other than its rest level, each with the
//  words its tip has, and the data a socket sent and received. A segment
//  covers [first, last).
//
////////////////////////////////////////////////////////////////////////////////

struct CommSegment
{
    uint64_t      first = 0;
    uint64_t      last  = 0;
    int           level = 0;
    std::wstring  note;
    uint32_t      argb  = 0;    // 0 for the lane's color
};

struct CommMark
{
    uint64_t  cycle         = 0;
    bool      isReceived    = false;
    size_t    length        = 0;
    uint64_t  sentTotal     = 0;   // the socket's bytes sent and received up to and with this mark
    uint64_t  receivedTotal = 0;
};

//  What the graph's times are worked out from: entries across the graph, each
//  with its cycle, its time of day as a FILETIME, or 0 for none, and the cycles
//  history counted before the CPU's count began; a serial port's baud rate, or
//  0; and where on the graph the machine's power was turned off and on.
struct CommTime
{
    uint64_t  cycle    = 0;
    uint64_t  wallTime = 0;
    uint64_t  base     = 0;
};

struct CommTimeScale
{
    std::vector<CommTime>  times;
    double                 baud = 0.0;
    std::vector<uint64_t>  powerCycles;
};

//  A level is drawn at its part of `maxLevel` up the lane, and any level over
//  that at the top.
struct CommLane
{
    std::wstring              name;
    std::wstring              label;            // the text beside the lane when it isn't its name
    int                       restLevel = 1;
    int                       maxLevel  = 1;
    std::wstring              restNote;
    bool                      isState   = false;   // each level is a socket's status, drawn as a band
    uint32_t                  argb      = 0;       // 0 for a color by the lane's place in the graph
    std::vector<CommSegment>  segments;
    std::vector<CommMark>     marks;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraph
//
//  The lanes the serial and network logs draw, from their rows.
//
//  The serial graph has TxD and RxD at bit level, each byte laid out by
//  SerialWaveform from the control and command registers it was sent or
//  received with, at the baud rate its control register gives: a byte sent
//  starts at its row's cycle, and a byte received ends there. The line rests
//  at mark. RTS, CTS, DTR, DSR, DCD and IRQ follow the line levels each row
//  of the port has. Data levels are mark (1) and space (0); control lines
//  are on (1) and off (0).
//
//  The network graph has a lane for each W5100 socket, its level the
//  socket's status from each state change, with the host and port at its other
//  end (SocketEndpoints), and a mark for each send and receive with the
//  socket's totals up to it.
//
////////////////////////////////////////////////////////////////////////////////

class CommGraph
{
public:
    enum SerialLane : size_t
    {
        kTxd,
        kRxd,
        kRts,
        kCts,
        kDtr,
        kDsr,
        kDcd,
        kIrq,
        kSerialLaneCount,
    };

    static constexpr size_t    kSocketCount = 4;
    static constexpr uint32_t  kCpuClockHz  = 1022727;

    static void  BuildSerial  (const std::vector<IoLogRow> & rows, Byte port, uint64_t first, uint64_t last, std::vector<CommLane> & outLanes);
    static void  BuildNetwork (const std::vector<IoLogRow> & rows, uint64_t first, uint64_t last, std::vector<CommLane> & outLanes);

    //  Each shown lane's state at `cycle`, a line each: "TxD: space, start bit of $41".
    //  The first line has the time of day, where it is known, and the cycle.
    static std::wstring  GetTip (const std::vector<CommLane> & lanes, const std::vector<bool> & shown, uint64_t cycle, const CommTimeScale & scale = {});

    //  The scale for a span of cycles, with the times of rows across it, since
    //  a pause or a speed other than the machine's separates the two clocks.
    //  The baud rate is of the port's last byte before `last`, or its first
    //  one.
    static CommTimeScale  FindTimeScale (const std::vector<IoLogRow> & rows, bool isNetwork, Byte port, uint64_t first, uint64_t last);

    //  A cycle's time of day as the log's Time column has it, or empty; and
    //  a count of cycles as a time, "19.6 ms", with the bit times in it at a
    //  known baud rate.
    static std::wstring   FormatTime (uint64_t cycle, const CommTimeScale & scale);
    static std::wstring   FormatSpan (uint64_t cycles, const CommTimeScale & scale);

    static const wchar_t  * GetSerialLaneName  (size_t lane);
    static std::wstring     GetSocketStateName (Byte status);

    //  The level a lane's segment covering `cycle` has, or its rest level.
    static const CommSegment *  FindSegment (const CommLane & lane, uint64_t cycle);

private:
    //  A byte is drawn as one low level where its bits would be too narrow.
    static constexpr double  kLeastBit = 1.0 / 4000.0;     // of the graph

    static const CommTime  * FindTime (const CommTimeScale & scale, uint64_t cycle);

    static double  GetBaud       (const IoEvent & event);
    static double  GetBitCycles  (const IoEvent & event);
    static void    AddBits       (CommLane & lane, const IoEvent & event, uint64_t start, uint64_t first, uint64_t last);
    static void    AddLineLevels (std::vector<CommLane> & lanes, const std::vector<std::pair<uint64_t, Byte>> & changes, Byte initial, uint64_t first, uint64_t last);
    static bool    IsSerial      (IoEventKind kind) { return kind < IoEventKind::SocketState; }
};
