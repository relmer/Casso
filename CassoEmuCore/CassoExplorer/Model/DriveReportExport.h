#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"

class DiagnosticStore;
class IFileSystem;
class IHostDialogs;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveReportOutcome
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveReportOutcome : Byte
{
    Saved,
    Canceled,
    Failed
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveReportExport
//
//  Export report: the drive's health report written to a file the user picks.
//  The saved runs are read from the store when the command runs, so the report
//  has the runs saved at that time. A drive that is not in the catalog, a
//  picker that fails, and a file that cannot be written fail the export. A
//  picker the user backs out of cancels it, which is not a failure.
//
////////////////////////////////////////////////////////////////////////////////

class DriveReportExport
{
public:
    static constexpr GUID  kPickerGuid = { 0x5d1b7c42, 0x3e8a, 0x4f6d, { 0x9a, 0x27, 0xc4, 0x0e, 0x81, 0xb3, 0x6f, 0x59 } };

    //  Export report is available for a drive and for each of its runs.
    static bool  CanExport (const DriveTestSelection & selection);

    //  The drive id of a drive or run node; empty for any other node.
    static std::string  GetDriveId (const DriveTestSelection & selection);

    static DriveReportOutcome  Export (DiagnosticStore     & store,
                                       IHostDialogs        & dialogs,
                                       IFileSystem         & fs,
                                       HWND                  owner,
                                       const std::string   & driveId,
                                       const std::string   & runId,
                                       const std::string   & madeAt,
                                       const std::string   & version,
                                       std::wstring        & outPath);

private:
    static DiskDiagnosis  MakeDiagnosis (DiagnosticStore & store);
};
