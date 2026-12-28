#include "Pch.h"

#include "Ui/Debugger/Panes/DiskLogGrouper.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogGrouper::Restart
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogGrouper::Restart()
{
    m_maps.clear();
    m_files.clear();
    m_run.reset();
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

std::string DiskLogGrouper::AddSector (const Row & row)
{
    const Disk2Event  & event = row.event;
    SectorFileMap     & map   = m_maps[{ event.slot, event.drive }];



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
            map.Add (event.payload.dataMark.track, event.payload.dataMark.sector, *row.data);
        }

        return map.GetName (event.payload.dataMark.track, event.payload.dataMark.sector);

    default:
        return std::string();
    }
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
    std::string         file   = AddSector (rows[index]);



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



    return (found != m_files.end()) ? found->second : std::string();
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
        out[DiskLogPane::kSector].text.clear();
        out[DiskLogPane::kDetail].text = std::format (L"{} address field{} passed, the last of sector {}", fields, (fields == 1) ? L"" : L"s", rows[lastMark].event.payload.addrMark.sector);
        return;
    }

    out[DiskLogPane::kEvent].text  = L"Seek";
    out[DiskLogPane::kTrack].text  = TextEncoding::NarrowToWide (DiskImage::FormatQuarterTrack (to));
    out[DiskLogPane::kDetail].text = std::format (L"from track {}{}", TextEncoding::NarrowToWide (DiskImage::FormatQuarterTrack (from)),
                                                  (fields > 0) ? std::format (L", {} address field{} passed", fields, (fields == 1) ? L"" : L"s") : std::wstring());
}
