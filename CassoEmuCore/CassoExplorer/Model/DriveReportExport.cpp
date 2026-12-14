#include "Pch.h"

#include "CassoExplorer/Model/DriveReportExport.h"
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
//  The picker has the drive's label for the file name, and writes nothing
//  until a path is picked. outPath is the path written.
//
////////////////////////////////////////////////////////////////////////////////

DriveReportOutcome DriveReportExport::Export (
    DiagnosticStore   & store,
    IHostDialogs      & dialogs,
    IFileSystem       & fs,
    HWND                owner,
    const std::string & driveId,
    const std::string & madeAt,
    const std::string & version,
    std::wstring      & outPath)
{
    HRESULT                     hr         = S_OK;
    DriveReportOutcome          outcome    = DriveReportOutcome::Failed;
    const Drive               * drive      = store.FindDrive (driveId);
    std::vector<DiagnosticRun>  runs;
    size_t                      unreadable = 0;
    FileDialogSpec              spec;
    std::filesystem::path       picked;
    bool                        isPicked   = false;
    bool                        hasDrive   = drive != nullptr;



    CBR (hasDrive);

    hr = store.ListRuns (driveId, runs, unreadable);
    CHR (hr);

    spec.filters          = { FileDialogFilter { L"HTML files (*.html)", L"*.html" } };
    spec.defaultExtension = L"html";
    spec.defaultFileName  = HealthReport::GetDefaultFileName (*drive);
    spec.title            = L"Export report";
    spec.clientGuid       = kPickerGuid;

    hr = dialogs.PickFileToSave (owner, spec, picked, isPicked);
    CHR (hr);

    if (!isPicked)
    {
        outcome = DriveReportOutcome::Canceled;
        BAIL_OUT_IF (true, S_OK);
    }

    hr = fs.WriteAllText (picked.wstring(), HealthReport::Build (store.GetCatalog(), *drive, runs, unreadable, madeAt, version));
    CHR (hr);

    outPath = picked.wstring();
    outcome = DriveReportOutcome::Saved;

Error:
    return outcome;
}





