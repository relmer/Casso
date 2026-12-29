#include "Pch.h"

#include "Ui/Debugger/Panes/DiskLogGrouper.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"
#include "Ui/Debugger/Panes/DiskLogText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogGrouper::Restart
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogGrouper::Restart()
{
    m_maps.clear();
    m_files.clear();
    m_sectors.clear();
    m_run.reset();
    m_drives.Restart();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogGrouper::EndGroups
//
//  The disks can have changed in a stretch that can't be rebuilt.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogGrouper::EndGroups (bool isUnknown)
{
    m_run.reset();
    m_drives.EndGroups (isUnknown);

    if (isUnknown)
    {
        m_maps.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogGrouper::AddSector
//
//  Adds a sector's bytes to its disk's map, and returns the file it is in once
//  they are there.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskLogGrouper::AddSector (const Row & row, size_t index)
{
    const Disk2Event       & event = row.event;
    SectorFileMap          & map   = m_maps[{ event.slot, event.drive }];
    std::optional<size_t>    other;



    switch (event.type)
    {
    case Disk2EventType::DiskInserted:
    case Disk2EventType::DiskEjected:
        map.Clear();
        return std::string();

    case Disk2EventType::DataRead:
    case Disk2EventType::DataWrite:
        if (row.data != nullptr)
        {
            other = map.Add (event.payload.dataMark.track, event.payload.dataMark.sector, *row.data, index);
            SetSector (map, event, index);
        }

        if (other.has_value())
        {
            m_sectors[index].other  = other;
            m_sectors[*other].other = index;
        }

        return map.GetName (event.payload.dataMark.track, event.payload.dataMark.sector);

    default:
        return std::string();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogGrouper::SetSector
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogGrouper::SetSector (const SectorFileMap & map, const Disk2Event & event, size_t index)
{
    std::optional<LogBlock>  block = map.GetBlock (event.payload.dataMark.track, event.payload.dataMark.sector);



    if (block.has_value())
    {
        m_sectors[index].block = *block;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogGrouper::GetBlocks
//
//  The half of a block that was read first can be of a structure the map had
//  only once it had the other half, which then has it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LogBlock> DiskLogGrouper::GetBlocks (const Rows & rows, size_t index) const
{
    std::map<size_t, Sector>::const_iterator  found = m_sectors.find (index);
    std::map<size_t, Sector>::const_iterator  other;
    LogBlock                                  block;



    if (rows[index].event.IsOtherDrive())
    {
        return m_drives.GetBlocks (index);
    }

    if (found == m_sectors.end())
    {
        return {};
    }

    block = found->second.block;
    other = found->second.other.has_value() ? m_sectors.find (*found->second.other) : m_sectors.end();

    if (other != m_sectors.end() && block.structure == BlockStructure::None && other->second.block.half != LogBlock::kWhole)
    {
        block      = other->second.block;
        block.half = 1 - block.half;
    }

    if (other != m_sectors.end() && block.half != LogBlock::kWhole && other->first < rows.size())
    {
        block.other = rows[other->first].data;
    }

    block.place = DiskLogText::GetLocation (rows[index].event);

    return { block };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogGrouper::FindGroup
//
////////////////////////////////////////////////////////////////////////////////

size_t DiskLogGrouper::FindGroup (const Rows & rows, size_t index)
{
    const Disk2Event  & event  = rows[index].event;
    DriveKey            drive  = { event.slot, event.drive };
    bool                isStep = event.type == Disk2EventType::HeadStep || event.type == Disk2EventType::HeadBump;
    bool                isMark = event.type == Disk2EventType::AddrMark;
    std::string         file;



    if (event.IsOtherDrive())
    {
        m_run.reset();
        return m_drives.FindGroup (rows, index);
    }

    m_drives.EndRun();

    file = AddSector (rows[index], index);

    if (!file.empty())
    {
        m_files[index] = file;
    }

    if (!isStep && !isMark)
    {
        m_run.reset();
        return index;
    }

    if (m_run.has_value() && (m_run->drive != drive || m_run->isSeek != isStep) && !(isMark && m_run->isSeek && m_run->drive == drive && event.cycle <= m_run->lastStep + kSettle))
    {
        m_run.reset();
    }

    if (m_run.has_value() && !m_run->isSeek && m_run->track != event.payload.addrMark.track)
    {
        m_run.reset();
    }

    if (!m_run.has_value())
    {
        m_run = Run { index, drive, isStep, event.cycle, isMark ? event.payload.addrMark.track : 0 };
    }

    if (isStep)
    {
        m_run->lastStep = event.cycle;
    }

    return m_run->first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogGrouper::GetFile
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskLogGrouper::GetFile (size_t index) const
{
    std::map<size_t, std::string>::const_iterator  found = m_files.find (index);



    return (found != m_files.end()) ? found->second : m_drives.GetFile (index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogGrouper::AddRowCells
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogGrouper::AddRowCells (const Rows & rows, size_t index, Cells & out) const
{
    (void) rows;

    out[DiskLogPane::kFile].text = TextEncoding::NarrowToWide (GetFile (index));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogGrouper::AddGroupCells
//
//  A seek has its last track, and a wait its last sector, which is the one the
//  program reads or writes next.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogGrouper::AddGroupCells (const Rows & rows, size_t first, Cells & out) const
{
    const Disk2Event  & event    = rows[first].event;
    size_t              fields   = 0;
    int                 from     = -1;
    int                 to       = -1;
    size_t              lastMark = first;



    if (event.IsOtherDrive())
    {
        DriveRuns::AddGroupCells (rows, *this, first, out);
        return;
    }

    for (size_t at = first; at < rows.size(); at = GetNext (at))
    {
        const Disk2Event  & each = rows[at].event;

        if (each.type == Disk2EventType::HeadStep)
        {
            from = (from < 0) ? each.payload.step.prevQt : from;
            to   = each.payload.step.newQt;
        }
        else if (each.type == Disk2EventType::HeadBump)
        {
            from = (from < 0) ? each.payload.bump.atQt : from;
            to   = each.payload.bump.atQt;
        }
        else
        {
            lastMark = at;
            fields++;
        }
    }

    if (event.type == Disk2EventType::AddrMark)
    {
        out[DiskLogPane::kLocation].text = std::format (L"Track {}", event.payload.addrMark.track);
        out[DiskLogPane::kDetail].text = std::format (L"{} address field{} passed, ending at sector {}", fields, (fields == 1) ? L"" : L"s", rows[lastMark].event.payload.addrMark.sector);
        return;
    }

    out[DiskLogPane::kEvent].text    = DiskLogText::GetSeekLabel();
    out[DiskLogPane::kLocation].text = L"Track " + TextEncoding::NarrowToWide (DiskImage::FormatQuarterTrack (to));
    out[DiskLogPane::kDetail].text   = std::format (L"from track {}{}", TextEncoding::NarrowToWide (DiskImage::FormatQuarterTrack (from)),
                                                  (fields > 0) ? std::format (L", {} address field{} passed", fields, (fields == 1) ? L"" : L"s") : std::wstring());
}
