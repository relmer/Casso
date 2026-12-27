#include "Pch.h"

#include "CassoExplorer/Model/DriveReportExport.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/HealthReport.h"
#include "Core/TextEncoding.h"
#include "Config/IFileSystem.h"
#include "Seams/IHostDialogs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveReportExport::CanExport
//
////////////////////////////////////////////////////////////////////////////////

bool DriveReportExport::CanExport (const DriveTestSelection & selection)
{
    return selection.kind == DriveTestNodeKind::Drive || selection.kind == DriveTestNodeKind::Run;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveReportExport::GetDriveId
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveReportExport::GetDriveId (const DriveTestSelection & selection)
{
    return CanExport (selection) ? selection.driveId : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveReportExport::Export
//
//  The picker has the drive's label for the file name, and writes nothing
//  until a path is picked. outPath is the path written. With a run id, the
//  report is built from that run alone, and the file name has its date.
//
////////////////////////////////////////////////////////////////////////////////

DriveReportOutcome DriveReportExport::Export (
    DiagnosticStore   & store,
    IHostDialogs      & dialogs,
    IFileSystem       & fs,
    HWND                owner,
    const std::string & driveId,
    const std::string & runId,
    const std::string & madeAt,
    const std::string & version,
    std::wstring      & outPath)
{
    HRESULT                     hr         = S_OK;
    DriveReportOutcome          outcome    = DriveReportOutcome::Failed;
    const Drive               * drive      = store.FindDrive (driveId);
    std::vector<DiagnosticRun>  runs;
    DiskDiagnosis               diagnosis  = MakeDiagnosis (store);
    size_t                      unreadable = 0;
    FileDialogSpec              spec;
    std::filesystem::path       picked;
    bool                        isPicked   = false;
    bool                        hasDrive   = drive != nullptr;
    bool                        hasRun     = false;
    constexpr size_t            kDateChars = 10;   // YYYY-MM-DD



    CBR (hasDrive);

    hr = store.ListRuns (driveId, runs, unreadable);
    CHR (hr);

    spec.filters          = { FileDialogFilter { L"HTML files (*.html)", L"*.html" } };
    spec.defaultExtension = L"html";
    spec.defaultFileName  = HealthReport::GetDefaultFileName (*drive);

    if (!runId.empty())
    {
        std::erase_if (runs, [&runId] (const DiagnosticRun & run) { return run.id != runId; });

        hasRun = !runs.empty();
        CBR (hasRun);

        unreadable           = 0;
        spec.defaultFileName = spec.defaultFileName.substr (0, spec.defaultFileName.size() - std::wstring (L" health report.html").size())
                               + L" " + TextEncoding::Utf8ToWide (DriveTestTreeModel::GetLocalTimestamp (runs.front().timestamp).substr (0, kDateChars)) + L" health report.html";
    }

    spec.title            = L"Export report";
    spec.clientGuid       = kPickerGuid;

    hr = dialogs.PickFileToSave (owner, spec, picked, isPicked);
    CHR (hr);

    if (!isPicked)
    {
        outcome = DriveReportOutcome::Canceled;
        BAIL_OUT_IF (true, S_OK);
    }

    hr = fs.WriteAllText (picked.wstring(), HealthReport::Build (store.GetCatalog(), *drive, runs, unreadable, madeAt, version, diagnosis));
    CHR (hr);

    outPath = picked.wstring();
    outcome = DriveReportOutcome::Saved;

Error:
    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveReportExport::MakeDiagnosis
//
//  The diagnosis from every drive's saved runs. A run or a drive's folder
//  that can't be read is left out.
//
////////////////////////////////////////////////////////////////////////////////

DiskDiagnosis DriveReportExport::MakeDiagnosis (DiagnosticStore & store)
{
    DriveRunsByDrive  runs;



    for (const Drive & drive : store.GetCatalog().drives)
    {
        size_t   unreadable = 0;
        HRESULT  hr         = store.ListRuns (drive.id, runs[drive.id], unreadable);



        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    return DiskDiagnosis::Build (runs, store.GetCatalog());
}
