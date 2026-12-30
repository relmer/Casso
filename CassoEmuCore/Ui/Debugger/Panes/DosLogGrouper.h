#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogGrouper.h"
#include "Ui/Debugger/Panes/SectorFileMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DosLogGrouper
//
//  Each DOS call with its result and the time it took, and with the name of
//  the file a ProDOS reference number is for, from the call that opened it.
//  DOS 3.3's calls have no such number, so a call has the name of the file
//  that is open when only one is.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class DosLogGrouper : public LogGrouper<IoEvent>
{
public:
    void  AddRowCells   (const Rows & rows, size_t index, Cells & out) const override;
    void  AddGroupCells (const Rows & rows, size_t first, Cells & out) const override { (void) rows; (void) first; (void) out; }

    std::vector<LogBlock>  GetBlocks (const Rows & rows, size_t index) const override;

    //  A call's result is in its row, so there is nothing to open.
    bool  CanOpen       () const override { return false; }

protected:
    void    Restart   () override;
    void    EndGroups (bool isUnknown) override;
    size_t  FindGroup (const Rows & rows, size_t index) override;

private:
    struct Call
    {
        std::string            file;
        std::optional<IoEvent> result;
    };

    static IoEventKind  GetCallKind (const IoEvent & event);
    static bool         IsWrite     (const IoEvent & event);
    static bool         HasFile     (const IoEvent & event);

    std::string  FindFile  (const IoEvent & call) const;
    void         AddResult (const IoLogRow & row, const IoLogRow & callRow, Call & call);
    LogBlock     AddData   (const IoLogRow & row, const IoEvent & call, const std::string & file);

    std::map<size_t, Call>         m_calls;
    std::map<IoEventKind, size_t>  m_open;      // the call in progress of each kind
    std::map<Byte, std::string>    m_files;     // ProDOS's open files, by reference number
    std::vector<std::string>       m_dosFiles;
    std::map<size_t, LogBlock>     m_blocks;    // by a call's row, and by the row of its bytes

    std::map<Byte, ProDosFileMap>                   m_units;       // by a ProDOS unit number
    std::map<std::pair<Byte, Byte>, SectorFileMap>  m_drives;      // by a DOS 3.3 slot and drive
};
