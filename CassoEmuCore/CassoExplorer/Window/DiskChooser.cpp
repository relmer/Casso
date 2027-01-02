#include "Pch.h"

#include "CassoExplorer/Window/DiskChooser.h"

#include "CassoExplorer/Window/DiskChoiceDialog.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IDriveTestHost.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "CassoLink/Diagnostics/DiskMatch.h"
#include "CassoLink/Diagnostics/ReadTestData.h"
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
//  DiskChooser::GetNote
//
//  The other side of a disk may not be in the catalog yet, so it is found by
//  the disk's first side.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskChooser::GetNote (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const std::vector<std::string> & runIds, const DiskChoice & choice)
{
    std::wstring  labels;
    std::wstring  text;
    bool          isOtherSide = false;



    for (const TestDisk * disk : DiskAssignment::ListWholeDisks (catalog, runs, runIds))
    {
        bool  isSameDisk = !choice.diskId.empty() && (disk->id == choice.diskId || DiskAssignment::IsOtherSide (catalog, disk->id, choice.diskId));

        if (!isSameDisk)
        {
            labels += std::format (L"{}\"{}\"", labels.empty() ? L"" : L" and ", TextEncoding::Utf8ToWide (disk->label));
        }

        isOtherSide = isOtherSide || (isSameDisk && disk->side != choice.side);
    }

    if (!labels.empty())
    {
        text = std::format (L"Every run of {} will move.", labels);
    }
    else if (isOtherSide)
    {
        text = (runIds.size() == 1) ? L"Only this run will move." : L"Only the selected runs will move.";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChooser::Choose
//
//  The disk that every one of the runs has is picked at first.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChooser::Choose (const std::vector<std::string> & runIds)
{
    const DiagnosticCatalogData  & catalog  = m_services.store->GetCatalog();
    std::string                    diskId;
    DiskChoice                     choice;
    bool                           isChosen = false;
    bool                           isFirst  = true;
    DiskChoiceDialog::NoteFn       getNote;



    if (runIds.empty())
    {
        return false;
    }

    for (const std::string & runId : runIds)
    {
        const DiagnosticRun  * run  = DiskAssignment::FindRun (m_services.getRuns(), runId);
        std::string            each = (run != nullptr) ? run->diskId : std::string();

        diskId  = (isFirst || each == diskId) ? each : std::string();
        isFirst = false;
    }

    if (!DiskAssignment::ListWholeDisks (catalog, m_services.getRuns(), runIds).empty())
    {
        getNote = [this, &catalog, &runIds] (const DiskChoice & picked) { return GetNote (catalog, m_services.getRuns(), runIds, picked); };
    }

    isChosen = DiskChoiceDialog::Ask (m_host.GetHwnd(), m_context.theme, catalog, getNote, diskId, std::wstring(), choice);

    return isChosen && Apply (runIds, choice);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChooser::ChooseForTest
//
//  The disk is in the catalog before the test writes its ID, so the run is
//  saved under it. When the catalog can't be saved, the test goes ahead and
//  the run's save has a message.
//
////////////////////////////////////////////////////////////////////////////////

DiskAnswer DiskChooser::ChooseForTest()
{
    const DiagnosticCatalogData  & catalog = m_services.store->GetCatalog();
    HRESULT                        hr      = S_OK;
    DiskAnswer                     answer  = { true };
    DiskChoice                     choice;
    DiskChoiceDialog::NoteFn       getNote = [] (const DiskChoice &) { return std::wstring (kNoIdText); };



    BAIL_OUT_IF (catalog.disks.empty(), S_OK);

    answer.isChosen = DiskChoiceDialog::Ask (m_host.GetHwnd(), m_context.theme, catalog, getNote, std::string(),
                                             TextEncoding::Utf8ToWide (DiskAssignment::GetNextLabel (catalog)), choice);
    BAIL_OUT_IF (!answer.isChosen, S_OK);

    hr = DiskAssignment::FindOrAdd (*m_services.store, choice, answer.diskId);
    CHR (hr);

    hr = m_services.store->Save();
    CHR (hr);

Error:
    return answer;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChooser::SetPlannedDisk
//
////////////////////////////////////////////////////////////////////////////////

void DiskChooser::SetPlannedDisk (DiagnosticRun & run, const std::string & diskId)
{
    const TestDisk  * disk      = m_services.store->FindDisk (diskId);
    bool              isAnother = false;
    int               answer    = IDOK;
    std::wstring      label;



    if (disk == nullptr || !run.diskId.empty())
    {
        return;
    }

    for (const DiagnosticReport & report : run.reports)
    {
        ReadTestData  data;
        HRESULT       hr = (report.testId == ReadTestData::kTestId) ? ReadTestData::Decode (report.results, data) : E_FAIL;

        isAnother = isAnother || (SUCCEEDED (hr) && DiskMatch::IsAnotherDisk (disk->id, m_services.getRuns(), data));
    }

    if (isAnother)
    {
        label  = TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDiskLabel (*disk));
        answer = m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme,
                                              std::format (L"The data on this disk doesn't match the last read of \"{}\". Is it the same disk?", label),
                                              L"Read test", MB_YESNO | MB_ICONQUESTION, { L"Same disk", L"Different disk" }, -1);
    }

    if (answer == IDOK || answer == IDYES)
    {
        run.diskId       = disk->id;
        run.isDiskPicked = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChooser::ReportOtherDisk
//
////////////////////////////////////////////////////////////////////////////////

void DiskChooser::ReportOtherDisk (const DiagnosticRun & run, const std::string & diskId)
{
    const TestDisk  * planned = m_services.store->FindDisk (diskId);
    const TestDisk  * found   = m_services.store->FindDisk (run.diskId);
    std::wstring      label;



    if (planned == nullptr || found == nullptr || planned->id == found->id)
    {
        return;
    }

    label = TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDiskLabel (*found));

    m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme,
                                 std::format (L"The disk in the drive is \"{}\", not \"{}\". The results are saved under \"{}\".", label, TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDiskLabel (*planned)), label),
                                 L"Read test", MB_OK | MB_ICONINFORMATION, {}, -1);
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
        m_context.messageBoxes.Show (m_host.GetHwnd(), m_context.theme, L"The change couldn't be saved.", L"Casso Drive Test", MB_OK | MB_ICONERROR, {}, -1);
    }

    m_reload();

    return SUCCEEDED (hr);
}
