#pragma once

#include "Pch.h"

#include "Debugger/IoEventLog.h"
#include "Devices/InputEvent.h"
#include "Machines/Apple2/Common/Disk2Event.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugLogKind
//
//  The logs with panes. Those after Input are the IoLogKinds, in the same
//  order.
//
////////////////////////////////////////////////////////////////////////////////

enum class DebugLogKind
{
    Disk,
    Input,
    Video,
    Sound,
    Serial,
    Network,
    Drive,
    Dos,
    Memory,
    Interrupt,
    Device,
};

//  An I/O log's pane, and a pane's I/O log: nullopt for the Disk II and
//  input logs.
inline constexpr DebugLogKind  GetDebugLogKind (IoLogKind kind)
{
    return static_cast<DebugLogKind> (static_cast<int> (DebugLogKind::Video) + static_cast<int> (kind));
}

inline constexpr std::optional<IoLogKind>  TryGetIoLogKind (DebugLogKind kind)
{
    if (kind < DebugLogKind::Video)
    {
        return std::nullopt;
    }

    return static_cast<IoLogKind> (static_cast<int> (kind) - static_cast<int> (DebugLogKind::Video));
}

//  An event log pane's request for the machine's thread: its log opened or
//  closed, the rows before its oldest, or the rows before `from` dropped.
struct DebugLogRequest
{
    enum class Kind { Open, Close, Earlier, DropBefore };

    Kind      kind = Kind::Open;
    uint64_t  from = 0;

    bool  operator== (const DebugLogRequest &) const = default;
};

//  Each log's name in the settings and in the LOG command, and back.
inline constexpr std::pair<DebugLogKind, const char *>  s_kDebugLogNames[] =
{
    { DebugLogKind::Disk,      "disklog"      },
    { DebugLogKind::Input,     "inputlog"     },
    { DebugLogKind::Video,     "videolog"     },
    { DebugLogKind::Sound,     "soundlog"     },
    { DebugLogKind::Serial,    "seriallog"    },
    { DebugLogKind::Network,   "networklog"   },
    { DebugLogKind::Drive,     "drivelog"     },
    { DebugLogKind::Dos,       "doslog"       },
    { DebugLogKind::Memory,    "memorylog"    },
    { DebugLogKind::Interrupt, "interruptlog" },
    { DebugLogKind::Device,    "devicelog"    },
};

inline const char * GetDebugLogName (DebugLogKind kind)
{
    for (const auto & [each, name] : s_kDebugLogNames)
    {
        if (each == kind)
        {
            return name;
        }
    }

    return "";
}

inline bool TryGetDebugLogKind (std::string_view name, DebugLogKind & outKind)
{
    for (const auto & [each, text] : s_kDebugLogNames)
    {
        if (name == text)
        {
            outKind = each;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugLogRowKind
//
//  What one row of an event log is: an event; the start of a stretch whose
//  events cannot be rebuilt; or a reset or power cycle, from the input
//  journal.
//
////////////////////////////////////////////////////////////////////////////////

enum class DebugLogRowKind : uint8_t
{
    Event,
    Unavailable,
    Reset,
    PowerCycle,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebugLogRow
//
//  One row of an event log pane, stamped with the machine's position and
//  cycle, and the host's clock at that cycle (a UTC FILETIME, 0 when
//  unknown), with the event's own bytes, as a sector's, where it has them.
//  An I/O event's cycle is history's count, which goes on through a power
//  cycle; the row's is the CPU's, which starts again at one.
//
////////////////////////////////////////////////////////////////////////////////

template <typename T>
struct DebugLogRow
{
    DebugLogRowKind                           kind     = DebugLogRowKind::Event;
    uint64_t                                  position = 0;
    uint64_t                                  cycle    = 0;
    uint64_t                                  wallTime = 0;
    T                                         event    = {};
    std::shared_ptr<const std::vector<Byte>>  data;
};

using DiskLogRow  = DebugLogRow<Disk2Event>;
using InputLogRow = DebugLogRow<InputEvent>;
using IoLogRow    = DebugLogRow<IoEvent>;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugLogDelta
//
//  What changed in an event log since the pane's last delta, applied in
//  this order: with isReset, every row the pane has is dropped; every row
//  at or after cutFrom is dropped; the older rows go before the pane's
//  oldest row and the newer rows after its newest. The pane's rows then
//  start at heldFrom, which is where history begins when isAtStart is set;
//  while isRebuilding is set, rows from before heldFrom are being rebuilt.
//
////////////////////////////////////////////////////////////////////////////////

template <typename T>
struct DebugLogDelta
{
    static constexpr uint64_t  kNoCut = UINT64_MAX;

    bool                         isReset       = false;
    uint64_t                     cutFrom       = kNoCut;
    std::vector<DebugLogRow<T>>  older;
    std::vector<DebugLogRow<T>>  newer;
    uint64_t                     heldFrom      = 0;
    bool                         isAtStart     = false;
    bool                         isRebuilding  = false;
    bool                         isOlderClosed = false;   // a request for older rows ended in this delta, with rows or without

    bool  IsEmpty() const
    {
        return !isReset && !isOlderClosed && cutFrom == kNoCut && older.empty() && newer.empty();
    }
};

using DiskLogDelta  = DebugLogDelta<Disk2Event>;
using InputLogDelta = DebugLogDelta<InputEvent>;
using IoLogDelta    = DebugLogDelta<IoEvent>;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugLogDeltas
//
//  Every delta made for the event log panes since the window last took
//  them, oldest first, for it to apply in turn.
//
////////////////////////////////////////////////////////////////////////////////

struct DebugLogDeltas
{
    std::vector<DiskLogDelta>                          disk;
    std::vector<InputLogDelta>                         input;
    std::array<std::vector<IoLogDelta>, kIoLogCount>   io;       // by IoLogKind

    //  An I/O log's, by its pane's kind.
    std::vector<IoLogDelta> &  GetIo (DebugLogKind kind)
    {
        return io[static_cast<size_t> (TryGetIoLogKind (kind).value_or (IoLogKind::Video))];
    }

    const std::vector<IoLogDelta> &  GetIo (DebugLogKind kind) const
    {
        return const_cast<DebugLogDeltas *> (this)->GetIo (kind);
    }
};
