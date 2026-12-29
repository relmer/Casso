#include "Pch.h"

#include "Ui/Debugger/Panes/DosLogGrouper.h"
#include "Core/TextEncoding.h"
#include "Debugger/DiskLogicalMap.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/DeviceLogPane.h"
#include "Ui/Debugger/Panes/ToggleRuns.h"





static constexpr Byte  s_kMliOpen    = 0xC8;
static constexpr Byte  s_kMliNewline = 0xC9;
static constexpr Byte  s_kMliWrite   = 0xCB;
static constexpr Byte  s_kMliClose   = 0xCC;
static constexpr Byte  s_kMliLast    = 0xD3;
static constexpr Byte  s_kMliReadBlock = 0x80;
static constexpr Byte  s_kMliBlock   = 0x81;
static constexpr Byte  s_kDosOpen    = 0x01;
static constexpr Byte  s_kDosClose   = 0x02;
static constexpr Byte  s_kDosRead    = 0x03;
static constexpr Byte  s_kDosWrite   = 0x04;
static constexpr Byte  s_kDosPlace   = 0x0A;
static constexpr Byte  s_kRwtsWrite  = 0x02;





////////////////////////////////////////////////////////////////////////////////
//
//  DosLogGrouper::Restart
//
////////////////////////////////////////////////////////////////////////////////

void DosLogGrouper::Restart()
{
    m_calls.clear();
    m_blocks.clear();
    EndGroups (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosLogGrouper::EndGroups
//
////////////////////////////////////////////////////////////////////////////////

void DosLogGrouper::EndGroups (bool isUnknown)
{
    m_open.clear();

    if (isUnknown)
    {
        m_files.clear();
        m_dosFiles.clear();
        m_units.clear();
        m_drives.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosLogGrouper::GetCallKind
//
//  The kind of call an entry is for: the call, or the end of one.
//
////////////////////////////////////////////////////////////////////////////////

IoEventKind DosLogGrouper::GetCallKind (const IoEvent & event)
{
    switch (event.kind)
    {
    case IoEventKind::ProDosError:    return IoEventKind::ProDosCall;
    case IoEventKind::DosFileError:   return IoEventKind::DosFileCall;
    case IoEventKind::DosSectorError: return IoEventKind::DosSectorCall;
    case IoEventKind::DosData:
    case IoEventKind::DosReturn:      return (IoEventKind) event.control;
    default:                          return event.kind;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosLogGrouper::IsWrite
//
//  A write's bytes are in the log at the call, so they aren't its end.
//
////////////////////////////////////////////////////////////////////////////////

bool DosLogGrouper::IsWrite (const IoEvent & event)
{
    switch (GetCallKind (event))
    {
    case IoEventKind::ProDosCall:    return event.command == s_kMliWrite || event.command == s_kMliBlock;
    case IoEventKind::DosFileCall:   return event.command == s_kDosWrite;
    case IoEventKind::DosSectorCall: return event.command == s_kRwtsWrite;
    default:                         return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosLogGrouper::HasFile
//
//  Whether a call is for an open file.
//
////////////////////////////////////////////////////////////////////////////////

bool DosLogGrouper::HasFile (const IoEvent & event)
{
    return (event.kind == IoEventKind::ProDosCall && event.command >= s_kMliNewline && event.command <= s_kMliLast) ||
           (event.kind == IoEventKind::DosFileCall && (event.command == s_kDosRead || event.command == s_kDosWrite || event.command == s_kDosClose || event.command == s_kDosPlace));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosLogGrouper::FindFile
//
////////////////////////////////////////////////////////////////////////////////

std::string DosLogGrouper::FindFile (const IoEvent & call) const
{
    std::map<Byte, std::string>::const_iterator  found = m_files.find (call.reg);



    if (!HasFile (call))
    {
        return std::string();
    }

    if (call.kind == IoEventKind::DosFileCall)
    {
        return (m_dosFiles.size() == 1) ? m_dosFiles.front() : std::string();
    }

    return (found != m_files.end()) ? found->second : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosLogGrouper::AddResult
//
//  An open that worked adds its file, and a close that worked ends one;
//  ProDOS closes every file for reference number 0.
//
////////////////////////////////////////////////////////////////////////////////

void DosLogGrouper::AddResult (const IoLogRow & row, const IoLogRow & callRow, Call & call)
{
    const IoEvent  & event  = row.event;
    std::string      path   = (callRow.data != nullptr) ? std::string (callRow.data->begin(), callRow.data->end()) : std::string();
    bool             isMli  = callRow.event.kind == IoEventKind::ProDosCall;
    bool             isFile = callRow.event.kind == IoEventKind::DosFileCall;



    call.result = event;

    if (event.kind != IoEventKind::DosReturn)
    {
        return;
    }

    if (isMli && event.command == s_kMliOpen)
    {
        m_files[event.reg] = path;
    }
    else if (isMli && event.command == s_kMliClose)
    {
        if (callRow.event.reg == 0)
        {
            m_files.clear();
        }

        m_files.erase (callRow.event.reg);
    }
    else if (isFile && event.command == s_kDosOpen)
    {
        std::erase (m_dosFiles, path);
        m_dosFiles.push_back (path);
    }
    else if (isFile && event.command == s_kDosClose && !m_dosFiles.empty())
    {
        m_dosFiles.pop_back();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosLogGrouper::AddData
//
//  Adds the bytes of a call for a block or a sector to its disk's map, and
//  returns what they are. A file call's are its file's.
//
////////////////////////////////////////////////////////////////////////////////

LogBlock DosLogGrouper::AddData (const IoLogRow & row, const IoEvent & call, const std::string & file)
{
    int       sector = DiskLogicalMap::GetDosPhysical (call.lines);
    LogBlock  block;



    if (call.kind == IoEventKind::DosSectorCall)
    {
        SectorFileMap  & map = m_drives[{ call.slot, call.chip }];

        (void) map.Add (call.reg, sector, *row.data);

        block       = map.GetBlock (call.reg, sector).value_or (LogBlock());
        block.place = std::format (L"Track {}, sector {}", call.reg, call.lines);
    }
    else if (call.kind == IoEventKind::ProDosCall && (call.command == s_kMliReadBlock || call.command == s_kMliBlock))
    {
        ProDosFileMap  & map = m_units[call.reg];

        map.Add (call.block, *row.data);

        block       = map.GetBlock (call.block).value_or (LogBlock());
        block.place = L"Block " + DebuggerStatusText::FormatCount (call.block);
    }
    else if (!file.empty())
    {
        block.structure = BlockStructure::FileData;
        block.path      = file;
    }

    return block;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosLogGrouper::GetBlocks
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LogBlock> DosLogGrouper::GetBlocks (const Rows & rows, size_t index) const
{
    std::map<size_t, LogBlock>::const_iterator  found = m_blocks.find (index);



    (void) rows;

    return (found != m_blocks.end()) ? std::vector<LogBlock> { found->second } : std::vector<LogBlock>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosLogGrouper::FindGroup
//
////////////////////////////////////////////////////////////////////////////////

size_t DosLogGrouper::FindGroup (const Rows & rows, size_t index)
{
    const IoEvent                            & event = rows[index].event;
    IoEventKind                                kind  = GetCallKind (event);
    std::map<IoEventKind, size_t>::iterator    open  = m_open.find (kind);
    size_t                                     first = index;



    if (event.kind == kind)
    {
        m_calls[index] = { FindFile (event), std::nullopt };
        m_open[kind]   = index;
        return index;
    }

    if (open == m_open.end() || rows[open->second].event.address != event.address || rows[open->second].event.command != event.command)
    {
        return index;
    }

    first = open->second;

    if (event.kind == IoEventKind::DosData && rows[index].data != nullptr)
    {
        m_blocks[index] = AddData (rows[index], rows[first].event, m_calls[first].file);
        m_blocks[first] = m_blocks[index];
    }

    if (event.kind != IoEventKind::DosData || !IsWrite (event))
    {
        AddResult (rows[index], rows[first], m_calls[first]);
        m_open.erase (open);
    }

    return first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DosLogGrouper::AddRowCells
//
////////////////////////////////////////////////////////////////////////////////

void DosLogGrouper::AddRowCells (const Rows & rows, size_t index, Cells & out) const
{
    std::map<size_t, Call>::const_iterator    found  = m_calls.find (index);
    const IoEvent                           & event  = rows[index].event;
    std::string                               result;
    std::string                               length;
    size_t                                    at     = 0;



    if (found == m_calls.end())
    {
        return;
    }

    out[DeviceLogPane::kFile].text = TextEncoding::NarrowToWide (found->second.file);

    if (!found->second.result.has_value())
    {
        return;
    }

    const IoEvent  & end = *found->second.result;

    length = ToggleRuns::FormatLength (end.cycle - event.cycle);

    if (end.kind == IoEventKind::DosReturn || end.kind == IoEventKind::DosData)
    {
        result = ", done after " + length;
    }
    else
    {
        //  "OPEN failed: $46, file not found", from "failed" on.
        result = IoEventLog::FormatEvent (end);
        at     = result.find (" failed");
        result = (at != std::string::npos) ? ", failed after " + length + result.substr (at + std::size (" failed") - 1) : ", " + result + " after " + length;
    }

    out[DeviceLogPane::kEvent].text += TextEncoding::NarrowToWide (result);
}
