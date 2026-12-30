#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/Disk2Event.h"
#include "Ui/Debugger/Panes/LogGrouper.h"
#include "Ui/Debugger/Panes/ProDosFileMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRuns
//
//  The disk log's blocks of hard disks and 3.5-inch drives, with the files
//  they are in, and the reads or writes of a file's blocks one after another
//  as one row. A 3.5-inch drive's head steps and address fields between two
//  sectors are one row too.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class DriveRuns
{
public:
    using Grouper = LogGrouper<Disk2Event>;
    using Row     = Grouper::Row;
    using Rows    = Grouper::Rows;
    using Cells   = Grouper::Cells;

    void    Restart     ();
    void    EndGroups   (bool isUnknown);

    //  An event of another drive came between.
    void    EndRun      () { m_run.reset(); }

    //  The first row of the run the row is in, or `index` to begin one.
    size_t  FindGroup   (const Rows & rows, size_t index);

    //  The file of a row's first block, or empty.
    std::string            GetFile   (size_t index) const;
    std::vector<LogBlock>  GetBlocks (size_t index) const;

    //  The text of a run's row.
    static void  AddGroupCells (const Rows & rows, const Grouper & grouper, size_t first, Cells & out);

private:
    //  The kind of event, the slot, the unit, and the kind of drive.
    using DriveKey = std::tuple<Disk2EventType, uint8_t, uint8_t, BlockDeviceKind>;

    struct Run
    {
        size_t         first  = 0;
        DriveKey       drive;
        BlockDeviceOp  op     = BlockDeviceOp::Status;
        uint32_t       next   = 0;   // the block after the last one
        std::string    file;
        bool           isSeek = false;
    };

    static DriveKey  GetDrive      (const Disk2Event & event);
    static bool      IsMove        (const Disk2Event & event);
    static void      AddBlockCells (const Rows & rows, const Grouper & grouper, size_t first, Cells & out);
    static void      AddMoveCells  (const Rows & rows, const Grouper & grouper, size_t first, Cells & out);

    std::string  AddBlocks (const Row & row, size_t index, uint32_t & outFirst, uint32_t & outCount);

    std::map<DriveKey, ProDosFileMap>        m_maps;
    std::map<size_t, std::string>            m_files;     // the file of a row's first block
    std::map<size_t, std::vector<LogBlock>>  m_blocks;
    std::optional<Run>                       m_run;
};
