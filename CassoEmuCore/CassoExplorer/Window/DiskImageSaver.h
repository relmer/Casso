#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveTestServices.h"

class  IDriveTestHost;
struct ExplorerContext;
struct ReadCounts;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSaver
//
//  Saves a disk image of the data that a read test or a recovery scan read, and
//  opens the folder of one. The image's path is saved with the run, so the run's
//  page has a link to it.
//
////////////////////////////////////////////////////////////////////////////////

class DiskImageSaver
{
public:
    static constexpr const wchar_t  * kButtonText = L"Save disk image...";

    using BuildFn  = DriveTestServices::BuildImageFn;
    using ReloadFn = std::function<void()>;

    DiskImageSaver (ExplorerContext & context, IDriveTestHost & host, DriveTestServices & services, ReloadFn reload);

    //  The image goes where the user picks, and a message has the count of its
    //  sectors that weren't read. `runId` is empty for a run that isn't saved.
    void  Save         (const std::string & runId, const BuildFn & build, const ReadCounts & counts);
    void  ShowInFolder (const std::string & path);

    //  The count of sectors with zeros in a saved image.
    static std::wstring  GetMissingText (const ReadCounts & counts);
    static std::wstring  GetLinkText    (const std::string & path);

private:
    void                 SavePath       (const std::string & runId, const std::string & path);
    static std::wstring  GetSectorsText (int count, const wchar_t * kind);

    ExplorerContext    & m_context;
    IDriveTestHost     & m_host;
    DriveTestServices  & m_services;
    ReloadFn             m_reload;
};
