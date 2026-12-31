#include "Pch.h"

#include "CassoExplorer/Model/DriveReportExport.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/HealthReport.h"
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
//  The file name in the picker has the labels of the drive's machine and the
//  drive, and the date of the export. Nothing is written until a path is
//  picked. outPath is the path written. With a run id, the report is built
//  from that run alone, and the file name has the machine, date, and time of
//  the run.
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
    constexpr size_t            kDateChars = 10;   // YYYY-MM-DD
    HRESULT                     hr         = S_OK;
    DriveReportOutcome          outcome    = DriveReportOutcome::Failed;
    const Drive               * drive      = store.FindDrive (driveId);
    std::vector<DiagnosticRun>  runs;
    DiskDiagnosis               diagnosis  = MakeDiagnosis (store);
    size_t                      unreadable = 0;
    std::wstring                when       = DriveTestTreeModel::FormatTimestamp (DriveTestTreeModel::GetLocalTimestamp (madeAt)).substr (0, kDateChars);
    ReportScope                 scope      = runId.empty() ? ReportScope::Drive : ReportScope::Run;
    std::string                 machineId  = (drive != nullptr) ? drive->computerId : std::string();
    const Computer            * machine    = nullptr;
    FileDialogSpec              spec;
    std::filesystem::path       picked;
    bool                        isPicked   = false;
    bool                        hasDrive   = drive != nullptr;
    bool                        hasRun     = false;



    CBR (hasDrive);

    hr = store.ListRuns (driveId, runs, unreadable);
    CHR (hr);

    spec.filters          = { FileDialogFilter { L"HTML files (*.html)", L"*.html" } };
    spec.defaultExtension = L"html";

    if (!runId.empty())
    {
        std::erase_if (runs, [&runId] (const DiagnosticRun & run) { return run.id != runId; });

        hasRun = !runs.empty();
        CBR (hasRun);

        unreadable = 0;
        machineId  = runs.front().computerId;
        when       = DriveTestTreeModel::FormatTimestamp (DriveTestTreeModel::GetLocalTimestamp (runs.front().timestamp));

        std::erase (when, L':');
    }

    machine = store.FindComputer (machineId);

    spec.defaultFileName  = HealthReport::GetDefaultFileName ((machine != nullptr) ? machine->label : std::string(), drive->label, when, scope);
    spec.title            = L"Export report";
    spec.clientGuid       = kPickerGuid;

    hr = dialogs.PickFileToSave (owner, spec, picked, isPicked);
    CHR (hr);

    if (!isPicked)
    {
        outcome = DriveReportOutcome::Canceled;
        BAIL_OUT_IF (true, S_OK);
    }

    hr = fs.WriteAllText (picked.wstring(), HealthReport::Build (store.GetCatalog(), *drive, runs, unreadable, madeAt, version, diagnosis, scope));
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
