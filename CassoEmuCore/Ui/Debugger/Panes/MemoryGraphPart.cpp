#include "Pch.h"

#include "Ui/Debugger/Panes/MemoryGraphPart.h"

#include "Ui/Debugger/Panes/LogLanes.h"





//  The lanes, in the order the soft switches panel has them.
static constexpr LogLanes::Switch  s_kMemoryLanes[] =
{
    { L"RAMRD",      IoEventLog::kMapRamRd     },
    { L"RAMWRT",     IoEventLog::kMapRamWrt    },
    { L"ALTZP",      IoEventLog::kMapAltZp     },
    { L"80STORE",    IoEventLog::kMap80Store   },
    { L"INTCXROM",   IoEventLog::kMapIntCxRom  },
    { L"SLOTC3ROM",  IoEventLog::kMapSlotC3Rom },
    { L"Aux text",   IoEventLog::kMapAuxText   },
    { L"Aux hi-res", IoEventLog::kMapAuxHires  },
    { L"LCREAD",     IoEventLog::kMapLcRead    },
    { L"LCWRITE",    IoEventLog::kMapLcWrite   },
    { L"LCBANK2",    IoEventLog::kMapLcBank2   },
    { L"ROMBANK",    IoEventLog::kMapAltRom    },
};





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryGraphPart::IsGraphRow
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryGraphPart::IsGraphRow (const IoLogRow & row) const
{
    return LogLanes::IsEntry (row, IoLogKind::Memory);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryGraphPart::AddLanes
//
////////////////////////////////////////////////////////////////////////////////

void MemoryGraphPart::AddLanes (
    const Rows             & rows,
    size_t                   anchor,
    uint64_t                 before,
    uint64_t                 first,
    uint64_t                 last,
    std::vector<CommLane>  & outLanes,
    std::vector<bool>      & outShown)
{
    LogLanes::BuildSwitches (rows, IoLogKind::Memory, s_kMemoryLanes, anchor, before, first, last, outLanes);

    if (rows.empty())
    {
        m_seen = kAlwaysShown;
    }

    for (size_t lane = 0; lane < outLanes.size(); lane++)
    {
        m_seen |= outLanes[lane].segments.empty() ? 0 : s_kMemoryLanes[lane].bit;
        outShown.push_back ((m_seen & s_kMemoryLanes[lane].bit) != 0);
    }
}
