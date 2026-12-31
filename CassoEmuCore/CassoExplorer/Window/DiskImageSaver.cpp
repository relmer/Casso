#include "Pch.h"

#include "CassoExplorer/Window/DiskImageSaver.h"

#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/ICassoExplorerHost.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IDriveTestHost.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/ReadTestData.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/IDiskImage.h"
#include "Seams/IHostDialogs.h"
#include "Seams/IMessageBoxes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSaver::DiskImageSaver
//
////////////////////////////////////////////////////////////////////////////////

DiskImageSaver::DiskImageSaver (ExplorerContext & context, IDriveTestHost & host, DriveTestServices & services, ReloadFn reload)
    : m_context  (context),
      m_host     (host),
      m_services (services),
      m_reload   (std::move (reload))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSaver::Save
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageSaver::Save (const std::string & runId, const BuildFn & build, const ReadCounts & counts)
{
    HRESULT                hr        = S_OK;
    FileDialogSpec         spec;
    std::filesystem::path  picked;
    std::vector<Byte>      image;
    bool                   isChosen  = false;
    bool                   isProDos  = false;



    spec.filters          = { FileDialogFilter { L"DOS-order images (*.dsk, *.do)", L"*.dsk;*.do" },
                              FileDialogFilter { L"ProDOS-order images (*.po)", L"*.po" } };
    spec.defaultExtension = L"dsk";
    spec.defaultFileName  = L"Disk.dsk";
    spec.title            = L"Save disk image";
    spec.content          = FileDialogContent::Images;

    hr = m_context.dialogs.PickFileToSave (m_host.GetHwnd(), spec, picked, isChosen);
    CHR (hr);
    BAIL_OUT_IF (!isChosen, S_OK);

    isProDos = _wcsicmp (picked.extension().c_str(), L".po") == 0;

    hr = build (isProDos ? DiskFormat::Po : DiskFormat::Dsk, image);
    CHR (hr);

    hr = m_context.browser.GetOperations().GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (picked.wstring()), image);
    CHR (hr);

    SavePath (runId, TextEncoding::WideToUtf8 (picked.wstring()));

    if (counts.unreadable + counts.notRead > 0)
    {
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, GetMissingText (counts), L"Save disk image", MB_OK | MB_ICONINFORMATION, {}, -1);
    }

Error:
    if (FAILED (hr))
    {
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, L"The image couldn't be saved.", L"Save disk image", MB_OK | MB_ICONERROR, {}, -1);
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSaver::SavePath
//
//  The image is saved already, so a run that can't be saved has no link to it
//  and no message.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageSaver::SavePath (const std::string & runId, const std::string & path)
{
    const DiagnosticRun  * found = DiskAssignment::FindRun (m_services.getRuns(), runId);
    DiagnosticRun          run;
    HRESULT                hr    = S_OK;



    if (found == nullptr)
    {
        return;
    }

    run           = *found;
    run.imagePath = path;

    hr = m_services.store->SaveRun (run);
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_reload();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSaver::ShowInFolder
//
//  In a new window, since the drive test window is always in front of the one it
//  was opened from.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImageSaver::ShowInFolder (const std::string & path)
{
    CassoExplorerWindowRequest  request;



    request.selectPath = TextEncoding::Utf8ToWide (path);

    if (m_context.app.host != nullptr)
    {
        m_context.app.host->OpenWindow (std::move (request));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSaver::GetLinkText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskImageSaver::GetLinkText (const std::string & path)
{
    return std::format (L"Show \"{}\" in its folder", std::filesystem::path (TextEncoding::Utf8ToWide (path)).filename().wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSaver::GetMissingText
//
//  A stopped test has sectors that were never read, so its image is partial.
//  They are counted apart from the unreadable ones.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskImageSaver::GetMissingText (const ReadCounts & counts)
{
    bool          isPartial = counts.notRead > 0;
    int           missing   = counts.unreadable + counts.notRead;
    std::wstring  sectors;



    if (missing == 0)
    {
        return L"The image is saved.";
    }

    if (counts.unreadable > 0)
    {
        sectors = GetSectorsText (counts.unreadable, L"unreadable");
    }

    if (isPartial)
    {
        sectors += sectors.empty() ? L"" : L" and the ";
        sectors += GetSectorsText (counts.notRead, L"unread");
    }

    return std::format (L"{} The {} {} written as zeros.", isPartial ? L"A partial image is saved." : L"The image is saved.", sectors, missing == 1 ? L"was" : L"were");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSaver::GetSectorsText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskImageSaver::GetSectorsText (int count, const wchar_t * kind)
{
    return (count == 1) ? std::format (L"{} sector", kind) : std::format (L"{} {} sectors", count, kind);
}
