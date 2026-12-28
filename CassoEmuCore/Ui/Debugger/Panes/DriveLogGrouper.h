#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogGrouper.h"
#include "Ui/Debugger/Panes/ProDosFileMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveLogGrouper
//
//  The drive log's blocks with the files they are in, and the reads or
//  writes of a file's blocks one after another as one row. A 3.5-inch drive's
//  head steps and address fields between two sectors are one row too.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class DriveLogGrouper : public LogGrouper<IoEvent>
{
public:
    void  AddRowCells   (const Rows & rows, size_t index, Cells & out) const override;
    void  AddGroupCells (const Rows & rows, size_t first, Cells & out) const override;

    //  The file of a row's first block, or empty.
    std::string  GetFile (size_t index) const;

    //  The block a two-sided 3.5-inch disk's sector is in. The outer tracks
    //  have more sectors than the inner ones, in five zones of 16 tracks.
    static uint32_t  GetFloppyBlock (int track, int side, int sector);

protected:
    void    Restart   () override;
    void    EndGroups (bool isUnknown) override;
    size_t  FindGroup (const Rows & rows, size_t index) override;

private:
    using DriveKey = std::tuple<IoEventKind, Byte, Byte, Byte>;     // the slot, the unit, and the kind of drive

    struct Run
    {
        size_t       first  = 0;
        DriveKey     drive;
        Byte         op     = 0;
        uint32_t     next   = 0;   // the block after the last one
        std::string  file;
        bool         isSeek = false;
    };

    static DriveKey  GetDrive (const IoEvent & event) { return { event.kind, event.slot, event.chip, (event.kind == IoEventKind::BlockDrive) ? event.control : (Byte) 0 }; }
    static bool      IsMove   (const IoEvent & event);

    std::string  AddBlocks (const IoLogRow & row, uint32_t & outFirst, uint32_t & outCount);

    std::map<DriveKey, ProDosFileMap>  m_maps;
    std::map<size_t, std::string>      m_files;     // the file of a row's first block
    std::optional<Run>                 m_run;
};
