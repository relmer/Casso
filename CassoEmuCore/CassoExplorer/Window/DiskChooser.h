#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DiskAssignment.h"
#include "CassoExplorer/Window/DriveTestServices.h"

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
    using ReloadFn = std::function<void()>;

    DiskChooser (ExplorerContext & context, IDriveTestHost & host, DriveTestServices & services, ReloadFn reload);

    bool  Choose (const std::vector<std::string> & runIds);
    bool  Apply  (const std::vector<std::string> & runIds, const DiskChoice & choice);

private:
    ExplorerContext    & m_context;
    IDriveTestHost     & m_host;
    DriveTestServices  & m_services;
    ReloadFn             m_reload;
};
