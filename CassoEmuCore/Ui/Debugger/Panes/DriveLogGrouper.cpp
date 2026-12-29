#include "Pch.h"

#include "Ui/Debugger/Panes/DriveLogGrouper.h"
#include "Core/TextEncoding.h"
#include "Debugger/DeviceEventText.h"
#include "Devices/BlockDevice/BlockDeviceEvent.h"
#include "Devices/Floppy35/Floppy35Event.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/DeviceLogPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveLogGrouper::Restart
//
////////////////////////////////////////////////////////////////////////////////

void DriveLogGrouper::Restart()
{
    m_maps.clear();
    m_files.clear();
    m_blocks.clear();
    m_run.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveLogGrouper::EndGroups
//
//  The disks can have changed in a stretch that can't be rebuilt.
//
////////////////////////////////////////////////////////////////////////////////

void DriveLogGrouper::EndGroups (bool isUnknown)
{
    m_run.reset();

    if (isUnknown)
    {
        m_maps.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveLogGrouper::IsMove
//
//  A 3.5-inch drive's steps, sides and address fields, which it goes past on
//  the way to a sector.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveLogGrouper::IsMove (const IoEvent & event)
{
    Floppy35Op  op = (Floppy35Op) event.reg;



    return event.kind == IoEventKind::Floppy35 && (op == Floppy35Op::Step || op == Floppy35Op::Side || op == Floppy35Op::AddressMark);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveLogGrouper::AddBlocks
//
//  Adds the row's blocks to its drive's map, and returns the first one's file
//  as it is once they are in it.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveLogGrouper::AddBlocks (const IoLogRow & row, size_t index, uint32_t & outFirst, uint32_t & outCount)
{
    const IoEvent  & event    = row.event;
    ProDosFileMap  & map      = m_maps[GetDrive (event)];
    bool             isBlocks = false;
    size_t           have     = (row.data != nullptr) ? row.data->size() / ProDosFileMap::kBlockBytes : 0;



    outFirst = 0;
    outCount = 0;

    if (event.kind == IoEventKind::BlockDrive)
    {
        isBlocks = event.reg == (Byte) BlockDeviceOp::Read || event.reg == (Byte) BlockDeviceOp::Write;
        outFirst = event.block;
        outCount = isBlocks ? std::max<uint32_t> (event.length, 1) : 0;

        if (event.reg == (Byte) BlockDeviceOp::Attach || event.reg == (Byte) BlockDeviceOp::Eject)
        {
            map.Clear();
        }
    }
    else
    {
        isBlocks = event.reg == (Byte) Floppy35Op::DataRead || event.reg == (Byte) Floppy35Op::DataWrite;
        outFirst = isBlocks ? DeviceEventText::GetFloppyBlock (event.value, event.lines, event.command) : 0;
        outCount = isBlocks ? 1 : 0;

        if (event.reg == (Byte) Floppy35Op::Insert || event.reg == (Byte) Floppy35Op::Eject)
        {
            map.Clear();
        }
    }

    for (size_t i = 0; i < std::min<size_t> (have, outCount); i++)
    {
        map.Add (outFirst + (uint32_t) i, std::span<const Byte> (*row.data).subspan (i * ProDosFileMap::kBlockBytes, ProDosFileMap::kBlockBytes));

        m_blocks[index].push_back (map.GetBlock (outFirst + (uint32_t) i).value_or (LogBlock()));
        m_blocks[index].back().place = L"Block " + DebuggerStatusText::FormatCount (outFirst + i);
    }

    return isBlocks ? map.GetName (outFirst) : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveLogGrouper::FindGroup
//
//  Only the entry just before can be extended, so a run is what the drive did
//  with nothing between.
//
////////////////////////////////////////////////////////////////////////////////

size_t DriveLogGrouper::FindGroup (const Rows & rows, size_t index)
{
    const IoEvent  & event   = rows[index].event;
    uint32_t         block   = 0;
    uint32_t         count   = 0;
    std::string      file    = AddBlocks (rows[index], index, block, count);
    bool             isMove  = IsMove (event);
    bool             isSame  = m_run.has_value() && m_run->drive == GetDrive (event) && m_run->isSeek == isMove;
    bool             isBlock = event.kind == IoEventKind::BlockDrive;
    bool             isNext  = false;



    if (!file.empty())
    {
        m_files[index] = file;
    }

    //  A device's error ends a run, so its row has it.
    if (isSame && !isMove && isBlock)
    {
        isNext = event.value == 0 && m_run->op == event.reg && m_run->file == file && (count == 0 || block == m_run->next);
    }

    if (!isSame || (!isMove && !isNext))
    {
        m_run = Run { index, GetDrive (event), event.reg, block + count, file, isMove };
    }

    m_run->next = block + count;

    if (isBlock && event.value != 0)
    {
        m_run.reset();
        return index;
    }

    return m_run->first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveLogGrouper::GetBlocks
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LogBlock> DriveLogGrouper::GetBlocks (const Rows & rows, size_t index) const
{
    std::map<size_t, std::vector<LogBlock>>::const_iterator  found = m_blocks.find (index);



    (void) rows;

    return (found != m_blocks.end()) ? found->second : std::vector<LogBlock>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveLogGrouper::GetFile
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveLogGrouper::GetFile (size_t index) const
{
    std::map<size_t, std::string>::const_iterator  found = m_files.find (index);



    return (found != m_files.end()) ? found->second : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveLogGrouper::AddRowCells
//
////////////////////////////////////////////////////////////////////////////////

void DriveLogGrouper::AddRowCells (const Rows & rows, size_t index, Cells & out) const
{
    (void) rows;

    out[DeviceLogPane::kFile].text = TextEncoding::NarrowToWide (GetFile (index));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveLogGrouper::AddGroupCells
//
////////////////////////////////////////////////////////////////////////////////

void DriveLogGrouper::AddGroupCells (const Rows & rows, size_t first, Cells & out) const
{
    const IoEvent  & event  = rows[first].event;
    const IoEvent  & last   = rows[GetLast (first)].event;
    std::wstring   & text   = out[DeviceLogPane::kEvent].text;
    size_t           passed = 0;
    size_t           latest = first;
    bool             isStep = false;



    if (event.kind == IoEventKind::BlockDrive)
    {
        if (event.reg == (Byte) BlockDeviceOp::Read || event.reg == (Byte) BlockDeviceOp::Write)
        {
            text = std::format (L"{} blocks {}-{}", (event.reg == (Byte) BlockDeviceOp::Read) ? L"Read" : L"Write", event.block, last.block + std::max<uint32_t> (last.length, 1) - 1);
        }
        else
        {
            text += std::format (L" ({} times)", DebuggerStatusText::FormatCount (GetCount (first)));
        }

        return;
    }

    for (size_t at = first; at < rows.size(); at = GetNext (at))
    {
        isStep = isStep || rows[at].event.reg == (Byte) Floppy35Op::Step;

        if (rows[at].event.reg == (Byte) Floppy35Op::AddressMark)
        {
            passed++;
            latest = at;
        }
    }

    text = std::format (L"{} track {}, side {}", isStep ? L"Seek to" : L"On", last.value, last.lines);

    if (passed > 0)
    {
        const IoEvent  & mark  = rows[latest].event;
        uint32_t         block = DeviceEventText::GetFloppyBlock (mark.value, mark.lines, mark.command);

        text += (passed == 1) ? std::format (L", block {} passed", block) : std::format (L", {} blocks passed, ending at block {}", passed, block);
    }
}
