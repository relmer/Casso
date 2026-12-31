#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"

class DriveTestPageModel;
enum class DriveTestKind;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestExample
//
//  The computer in the drive test window's tour, with two drives, a disk, and
//  their saved runs. The built-in drive is verified, the external drive runs
//  slow and wrote a few sectors that don't read, and the disk has damage on two
//  tracks. A spare drive that was once on the computer is on no computer. The
//  runs have dates before `now`.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestExample
{
public:
    static constexpr const char  * kLink           = "Example on COM3";
    static constexpr const char  * kComputerId     = "example-computer";
    static constexpr const char  * kGoodDriveId    = "example-drive-1";
    static constexpr const char  * kSlowDriveId    = "example-drive-2";
    static constexpr const char  * kSpareDriveId   = "example-drive-3";
    static constexpr const char  * kDiskId         = "E0E0E0E0E0E0E0E0E0E0E0E0E0E0E0E0";
    static constexpr const char  * kReadWriteRunId = "example-run-5";

    struct Data
    {
        DiagnosticCatalogData       catalog;
        std::vector<DiagnosticRun>  runs;
        DriveTestLinkInfo           link;
    };

    static HRESULT  Build (std::chrono::sys_seconds now, Data & outData);

private:
    static constexpr const char  * kModel        = "Apple //c";
    static constexpr int           kGoodNumber   = 1;
    static constexpr int           kSlowNumber   = 2;
    static constexpr double        kGoodRpm      = 299.9;
    static constexpr double        kSlowRpm      = 298.1;
    static constexpr int           kGoodFields   = 16;
    static constexpr int           kDamagedTrack = 20;

    using Reports = std::vector<DiagnosticReport>;

    static void              BuildCatalog         (std::chrono::sys_seconds now, Data & outData);
    static HRESULT           AddRun               (std::chrono::sys_seconds time, DiagnosticRunKind kind, const char * driveId, Reports reports, Data & ioData);
    static DiagnosticReport  MakeReport           (Byte testId, int drive, const std::string & summary);
    static HRESULT           BuildSpeedReport     (int drive, double rpm, DiagnosticReport & outReport);
    static HRESULT           BuildReadWriteReport (int drive, int failedSectors, DiagnosticReport & outReport);
    static HRESULT           BuildModelReport     (DriveTestPageModel & model, DriveTestKind kind, DiagnosticReport & outReport);
    static DiagnosticReport  BuildStepperReport   (int drive);
    static DiagnosticReport  BuildAlignmentReport (int drive);
    static DiagnosticReport  BuildReadReport      (int drive);
    static std::string       FormatTime           (std::chrono::sys_seconds time);
};





