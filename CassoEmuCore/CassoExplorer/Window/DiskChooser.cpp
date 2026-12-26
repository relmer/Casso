#include "Pch.h"

#include "CassoExplorer/Window/DiskChooser.h"

#include "CassoExplorer/Window/DiskChoiceDialog.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IDriveTestHost.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "Core/TextEncoding.h"
#include "Seams/IMessageBoxes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChooser::DiskChooser
//
////////////////////////////////////////////////////////////////////////////////

DiskChooser::DiskChooser (ExplorerContext & context, IDriveTestHost & host, DriveTestServices & services, ReloadFn reload)
    : m_context  (context),
      m_host     (host),
      m_services (services),
      m_reload   (std::move (reload))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChooser::Choose
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChooser::Choose (const std::string & runId)
{
    const DiagnosticCatalogData  & catalog  = m_services.store->GetCatalog();
    const DiagnosticRun          * run      = DiskAssignment::FindRun (m_services.getRuns(), runId);
    const TestDisk               * disk     = (run != nullptr) ? m_services.store->FindDisk (run->diskId) : nullptr;
    std::wstring                   note;
    DiskChoice                     choice;
    bool                           isChosen = false;



    if (run == nullptr)
    {
        return false;
    }

    if (DiskAssignment::IsForWholeDisk (catalog, *run))
    {
        note = std::format (L"Every run of \"{}\" moves to the disk you choose.", TextEncoding::Utf8ToWide (disk->label));
    }

    isChosen = DiskChoiceDialog::Ask (m_host.GetHwnd(), m_context.theme, catalog, note, choice);

    return isChosen && Apply (runId, choice);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChooser::Apply
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChooser::Apply (const std::string & runId, const DiskChoice & choice)
{
    HRESULT      hr = S_OK;
    std::string  diskId;



    hr = DiskAssignment::Apply (*m_services.store, m_services.getRuns(), runId, choice, diskId);

    if (FAILED (hr))
    {
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, L"The change couldn't be saved.", L"Drive test", MB_OK | MB_ICONERROR, {}, -1);
    }

    m_reload();

    return SUCCEEDED (hr);
}
