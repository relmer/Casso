#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/Disk2Event.h"
#include "Ui/Debugger/Panes/DriveRuns.h"
#include "Ui/Debugger/Panes/LogGrouper.h"
#include "Ui/Debugger/Panes/SectorFileMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogGrouper
//
//  The disk log's sectors with the files they are in, a Disk II's seek's head
//  steps as one row, and the address fields of a track that pass while a
//  program waits for its sector as another. DriveRuns has the other drives'.
//
//  An address field within kSettle cycles of a step is one the head passed on
//  its way, and is in the seek.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class DiskLogGrouper : public LogGrouper<Disk2Event>
{
public:
    void  AddRowCells   (const Rows & rows, size_t index, Cells & out) const override;
    void  AddGroupCells (const Rows & rows, size_t first, Cells & out) const override;

    std::vector<LogBlock>  GetBlocks (const Rows & rows, size_t index) const override;

    //  The file of a row's sector, or empty.
    std::string  GetFile (size_t index) const;

protected:
    void    Restart   () override;
    void    EndGroups (bool isUnknown) override;
    size_t  FindGroup (const Rows & rows, size_t index) override;

private:
    static constexpr uint64_t  kSettle = 25'000;

    using DriveKey = std::pair<uint8_t, int8_t>;     // the slot and the drive

    struct Run
    {
        size_t    first    = 0;
        DriveKey  drive;
        bool      isSeek   = false;
        uint64_t  lastStep = 0;
        int       track    = 0;     // of a wait's address fields
    };

    //  A sector, and the row with the other half of its ProDOS block.
    struct Sector
    {
        LogBlock               block;
        std::optional<size_t>  other;
    };

    std::string  AddSector (const Row & row, size_t index);
    void         SetSector (const SectorFileMap & map, const Disk2Event & event, size_t index);

    std::map<DriveKey, SectorFileMap>  m_maps;
    std::map<size_t, std::string>      m_files;
    std::map<size_t, Sector>           m_sectors;
    std::optional<Run>                 m_run;
    DriveRuns                          m_drives;
};
