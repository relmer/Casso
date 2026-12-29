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

bool DiskChooser::Choose (const std::vector<std::string> & runIds)
{
    const DiagnosticCatalogData    & catalog  = m_services.store->GetCatalog();
    std::vector<const TestDisk *>    whole    = DiskAssignment::ListWholeDisks (catalog, m_services.getRuns(), runIds);
    std::wstring                     labels;
    std::wstring                     note;
    DiskChoice                       choice;
    bool                             isChosen = false;



    if (runIds.empty())
    {
        return false;
    }

    for (const TestDisk * disk : whole)
    {
        labels += std::format (L"{}\"{}\"", labels.empty() ? L"" : L" and ", TextEncoding::Utf8ToWide (disk->label));
    }

    if (!whole.empty())
    {
        note = std::format (L"Every run of {} moves to the disk you choose. {} when you choose the other side of the same disk.", labels, (runIds.size() == 1) ? L"Only this run moves" : L"Only the selected runs move");
    }

    isChosen = DiskChoiceDialog::Ask (m_host.GetHwnd(), m_context.theme, catalog, note, choice);

    return isChosen && Apply (runIds, choice);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChooser::Apply
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChooser::Apply (const std::vector<std::string> & runIds, const DiskChoice & choice)
{
    HRESULT      hr = S_OK;
    std::string  diskId;



    hr = DiskAssignment::ApplyAll (*m_services.store, m_services.getRuns(), runIds, choice, diskId);

    if (FAILED (hr))
    {
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, L"The change couldn't be saved.", L"Drive test", MB_OK | MB_ICONERROR, {}, -1);
    }

    m_reload();

    return SUCCEEDED (hr);
}
