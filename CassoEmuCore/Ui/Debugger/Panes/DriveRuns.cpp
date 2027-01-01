#include "Pch.h"

#include "Ui/Debugger/Panes/DriveRuns.h"

#include "Debugger/DeviceEventText.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"
#include "Ui/Debugger/Panes/DiskLogText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRuns::Restart
//
////////////////////////////////////////////////////////////////////////////////

void DriveRuns::Restart()
{
    m_maps.clear();
    m_files.clear();
    m_blocks.clear();
    m_run.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRuns::EndGroups
//
//  The disks can have changed in a stretch that can't be rebuilt.
//
////////////////////////////////////////////////////////////////////////////////

void DriveRuns::EndGroups (bool isUnknown)
{
    m_run.reset();

    if (isUnknown)
    {
        m_maps.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRuns::GetDrive
//
////////////////////////////////////////////////////////////////////////////////

DriveRuns::DriveKey DriveRuns::GetDrive (const Disk2Event & event)
{
    if (event.type == Disk2EventType::BlockDrive)
    {
        return { event.type, event.slot, event.payload.block.unit, event.payload.block.kind };
    }

    return { event.type, event.slot, (uint8_t) event.drive, BlockDeviceKind::Scsi };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRuns::IsMove
//
//  A 3.5-inch drive's steps, sides and address fields, which it goes past on
//  the way to a sector.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveRuns::IsMove (const Disk2Event & event)
{
    Floppy35Op  op = event.payload.floppy35.op;



    return event.type == Disk2EventType::Floppy35 && (op == Floppy35Op::Step || op == Floppy35Op::Side || op == Floppy35Op::AddressMark);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRuns::AddBlocks
//
//  Adds the row's blocks to its drive's map, and returns the first one's file
//  as it is once they are in it.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveRuns::AddBlocks (const Row & row, size_t index, uint32_t & outFirst, uint32_t & outCount)
{
    const Disk2Event                   & event    = row.event;
    const Disk2Event::BlockPayload     & block    = event.payload.block;
    const Disk2Event::Floppy35Payload  & floppy   = event.payload.floppy35;
    ProDosFileMap                      & map      = m_maps[GetDrive (event)];
    bool                                 isBlocks = false;
    bool                                 isSwap   = false;
    size_t                               have     = (row.data != nullptr) ? row.data->size() / ProDosFileMap::kBlockBytes : 0;



    if (event.type == Disk2EventType::BlockDrive)
    {
        isBlocks = block.op == BlockDeviceOp::Read || block.op == BlockDeviceOp::Write;
        isSwap   = block.op == BlockDeviceOp::Attach || block.op == BlockDeviceOp::Eject;
        outFirst = block.block;
        outCount = isBlocks ? std::max<uint32_t> (block.count, 1) : 0;
    }
    else
    {
        isBlocks = floppy.op == Floppy35Op::DataRead || floppy.op == Floppy35Op::DataWrite;
        isSwap   = floppy.op == Floppy35Op::Insert || floppy.op == Floppy35Op::Eject;
        outFirst = isBlocks ? DeviceEventText::GetFloppyBlock (floppy.track, floppy.side, floppy.sector) : 0;
        outCount = isBlocks ? 1 : 0;
    }

    if (isSwap)
    {
        map.Clear();
    }

    for (size_t i = 0; i < std::min<size_t> (have, outCount); i++)
    {
        uint32_t  number = outFirst + (uint32_t) i;



        map.Add (number, std::span<const Byte> (*row.data).subspan (i * ProDosFileMap::kBlockBytes, ProDosFileMap::kBlockBytes));
        m_blocks[index].push_back (map.GetBlock (number).value_or (LogBlock()));
        m_blocks[index].back().place = DiskLogText::FormatBlocks (number, number);
    }

    return isBlocks ? map.GetName (outFirst) : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRuns::FindGroup
//
//  Only the entry just before can be extended, so a run is what the drive did
//  with nothing between.
//
////////////////////////////////////////////////////////////////////////////////

size_t DriveRuns::FindGroup (const Rows & rows, size_t index)
{
    const Disk2Event  & event   = rows[index].event;
    uint32_t            block   = 0;
    uint32_t            count   = 0;
    std::string         file    = AddBlocks (rows[index], index, block, count);
    bool                isMove  = IsMove (event);
    bool                isBlock = event.type == Disk2EventType::BlockDrive;
    BlockDeviceOp       op      = isBlock ? event.payload.block.op : BlockDeviceOp::Status;
    bool                isError = isBlock && event.payload.block.result != 0;
    bool                isSame  = m_run.has_value() && m_run->drive == GetDrive (event) && m_run->isSeek == isMove;
    bool                isNext  = false;



    if (!file.empty())
    {
        m_files[index] = file;
    }

    //  A device's error ends a run, so its row has it.
    if (isSame && isBlock)
    {
        isNext = !isError && m_run->op == op && m_run->file == file && (count == 0 || block == m_run->next);
    }

    if (!isSame || (!isMove && !isNext))
    {
        m_run = Run { index, GetDrive (event), op, block + count, file, isMove };
    }

    m_run->next = block + count;

    if (isError)
    {
        m_run.reset();
        return index;
    }

    return m_run->first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRuns::GetBlocks
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LogBlock> DriveRuns::GetBlocks (size_t index) const
{
    std::map<size_t, std::vector<LogBlock>>::const_iterator  found = m_blocks.find (index);



    return (found != m_blocks.end()) ? found->second : std::vector<LogBlock>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRuns::GetFile
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveRuns::GetFile (size_t index) const
{
    std::map<size_t, std::string>::const_iterator  found = m_files.find (index);



    return (found != m_files.end()) ? found->second : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRuns::AddGroupCells
//
////////////////////////////////////////////////////////////////////////////////

void DriveRuns::AddGroupCells (const Rows & rows, const Grouper & grouper, size_t first, Cells & out)
{
    if (rows[first].event.type == Disk2EventType::BlockDrive)
    {
        AddBlockCells (rows, grouper, first, out);
    }
    else
    {
        AddMoveCells (rows, grouper, first, out);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRuns::AddBlockCells
//
//  A run of blocks has the first and the last, and any other operation the
//  count of times it was repeated.
//
////////////////////////////////////////////////////////////////////////////////

void DriveRuns::AddBlockCells (const Rows & rows, const Grouper & grouper, size_t first, Cells & out)
{
    const Disk2Event::BlockPayload  & event = rows[first].event.payload.block;
    const Disk2Event::BlockPayload  & last  = rows[grouper.GetLast (first)].event.payload.block;
    uint32_t                          end   = last.block + std::max<uint32_t> (last.count, 1);



    if (event.op != BlockDeviceOp::Read && event.op != BlockDeviceOp::Write)
    {
        out[DiskLogPane::kDetail].text = DebuggerStatusText::FormatCount (grouper.GetCount (first)) + L" times";
        return;
    }

    out[DiskLogPane::kLocation].text = DiskLogText::FormatBlocks (event.block, end - 1);
    out[DiskLogPane::kDetail].text   = DebuggerStatusText::FormatCount ((uint64_t) (end - event.block) * ProDosFileMap::kBlockBytes) + L" bytes";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRuns::AddMoveCells
//
////////////////////////////////////////////////////////////////////////////////

void DriveRuns::AddMoveCells (const Rows & rows, const Grouper & grouper, size_t first, Cells & out)
{
    const Disk2Event::Floppy35Payload  & last   = rows[grouper.GetLast (first)].event.payload.floppy35;
    size_t                               passed = 0;
    uint32_t                             block  = 0;
    uint32_t                             start  = 0;
    bool                                 isRun  = true;     // each block is the one after the last
    bool                                 isStep = false;



    for (size_t at = first; at < rows.size(); at = grouper.GetNext (at))
    {
        const Disk2Event::Floppy35Payload  & each = rows[at].event.payload.floppy35;
        uint32_t                             next = 0;



        isStep = isStep || each.op == Floppy35Op::Step;

        if (each.op == Floppy35Op::AddressMark)
        {
            next  = DeviceEventText::GetFloppyBlock (each.track, each.side, each.sector);
            start = (passed == 0) ? next : start;
            isRun = isRun && (passed == 0 || next == block + 1);
            block = next;
            passed++;
        }
    }

    if (isStep)
    {
        out[DiskLogPane::kEvent].text = DiskLogText::GetSeekLabel();
    }

    out[DiskLogPane::kLocation].text = std::format (L"Track {}, side {}", last.track, last.side);
    out[DiskLogPane::kDetail].text   = (passed == 0) ? std::wstring()
                                     : (passed == 1) ? std::format (L"passed block {}", block)
                                     : isRun         ? std::format (L"passed blocks {}-{}", start, block)
                                                     : std::format (L"passed {} blocks, the last was block {}", passed, block);
}
