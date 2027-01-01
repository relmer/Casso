#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DiskAssignment.h"
#include "CassoExplorer/Window/DriveTestServices.h"
#include "CassoLink/Diagnostics/IDiskCheckPrompt.h"

class  IDriveTestHost;
struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChooser
//
//  Changes the disk saved runs are on, with the dialog or with a disk that is
//  already picked. The runs and the tree are loaded again after a change, and a
//  change that can't be saved has a message box.
//
////////////////////////////////////////////////////////////////////////////////

class DiskChooser
{
public:
    static constexpr const wchar_t  * kNoIdText = L"This disk doesn't have an ID that Casso Drive Test can read. The test writes one, so Casso Drive Test will recognize the disk next time.";

    using ReloadFn = std::function<void()>;

    DiskChooser (ExplorerContext & context, IDriveTestHost & host, DriveTestServices & services, ReloadFn reload);

    bool  Choose (const std::vector<std::string> & runIds);
    bool  Apply  (const std::vector<std::string> & runIds, const DiskChoice & choice);

    //  The disk a writing test found with no ID on it: a new disk, with the
    //  next scratch disk's label, or one in the catalog. With no disk in the
    //  catalog the answer is a new disk, with no dialog.
    DiskAnswer  ChooseForTest ();

    //  Before a run is saved: puts it under `diskId`, the disk whose page it was
    //  started from. A read of other data has a prompt first, and a run with an
    //  ID from the disk is not changed.
    void  SetPlannedDisk (DiagnosticRun & run, const std::string & diskId);

    //  After the run is saved: a message when the ID on the disk was another
    //  disk's.
    void  ReportOtherDisk (const DiagnosticRun & run, const std::string & diskId);

    //  Which runs move when these runs are changed to the disk of the choice, or
    //  empty when none of them has its disk's ID, or the disk is the same.
    static std::wstring  GetNote (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const std::vector<std::string> & runIds, const DiskChoice & choice);

private:
    ExplorerContext    & m_context;
    IDriveTestHost     & m_host;
    DriveTestServices  & m_services;
    ReloadFn             m_reload;
};
