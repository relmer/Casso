#include "Pch.h"

#include "CassoExplorer/Model/DriveTestExample.h"
#include "CassoExplorer/Model/DriveRunBuilder.h"
#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DriveSuite.h"
#include "CassoLink/Diagnostics/ReadTest.h"
#include "CassoLink/Diagnostics/ReadTestData.h"
#include "CassoLink/Diagnostics/StepperTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestExample::Build
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestExample::Build (std::chrono::sys_seconds now, Data & outData)
{
    constexpr std::chrono::days  kDetached      { 120 };   // while the spare drive was on the computer
    constexpr std::chrono::days  kAdjusted      { 61 };    // before the speed was adjusted
    constexpr std::chrono::days  kVerified      { 3 };
    constexpr int                kFailedSectors = 5;
    constexpr const char *       kCheckText     = "The disk was checked and track 0 was formatted.";
    constexpr const char *       kResultText    = "Every step passed.";
    HRESULT                      hr             = S_OK;
    DiagnosticReport             speed;
    DiagnosticReport             readWrite;
    Data                         data;



    BuildCatalog (now, data);

    hr = BuildSpeedReport (kGoodNumber, kSlowRpm, speed);
    CHR (hr);

    hr = AddRun (now - kAdjusted, DiagnosticRunKind::Test, kGoodDriveId, { speed }, data);
    CHR (hr);

    hr = BuildSpeedReport (kGoodNumber, kGoodRpm, speed);
    CHR (hr);

    hr = BuildReadWriteReport (kGoodNumber, 0, readWrite);
    CHR (hr);

    hr = AddRun (now - kVerified, DiagnosticRunKind::Suite, kGoodDriveId,
                 { MakeReport (DriveSuite::kCheckTestId, kGoodNumber, kCheckText), speed, BuildStepperReport (kGoodNumber), readWrite,
                   MakeReport (DriveSuite::kResultTestId, kGoodNumber, kResultText) }, data);
    CHR (hr);

    hr = AddRun (now - kVerified + std::chrono::hours (1), DiagnosticRunKind::Test, kGoodDriveId, { BuildAlignmentReport (kGoodNumber) }, data);
    CHR (hr);

    hr = BuildSpeedReport (kSlowNumber, kSlowRpm, speed);
    CHR (hr);

    hr = AddRun (now - std::chrono::hours (26), DiagnosticRunKind::Test, kSlowDriveId, { speed }, data);
    CHR (hr);

    hr = BuildReadWriteReport (kSlowNumber, kFailedSectors, readWrite);
    CHR (hr);

    hr = AddRun (now - std::chrono::hours (25), DiagnosticRunKind::Test, kSlowDriveId, { readWrite }, data);
    CHR (hr);

    hr = AddRun (now - std::chrono::hours (2), DiagnosticRunKind::Test, kGoodDriveId, { BuildReadReport (kGoodNumber) }, data);
    CHR (hr);

    data.runs.back().diskId       = kDiskId;
    data.runs.back().isDiskPicked = true;

    hr = BuildSpeedReport (kSlowNumber, kGoodRpm, speed);
    CHR (hr);

    hr = AddRun (now - kDetached, DiagnosticRunKind::Test, kSpareDriveId, { speed }, data);
    CHR (hr);

    outData = std::move (data);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestExample::BuildCatalog
//
//  The computer is connected through a link that no CassoLink connection has.
//  The spare drive is on no computer.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestExample::BuildCatalog (std::chrono::sys_seconds now, Data & outData)
{
    constexpr Byte  kBothDrives = DriveTestConnections::kFirstDriveBit | DriveTestConnections::kSecondDriveBit;
    Computer        computer;
    Drive           spare;
    TestDisk        disk;



    outData.link.link      = kLink;
    outData.link.model     = kModel;
    outData.link.isReady   = true;
    outData.link.positions = DriveTestConnections::GetDetectedPositions (kModel, DriveController::Iwm, kBothDrives);

    computer.id             = kComputerId;
    computer.label          = "Example Apple //c";
    computer.model          = kModel;
    computer.lastConnection = FormatTime (now);
    computer.lastSeen       = computer.lastConnection;
    computer.isEmulated     = false;

    outData.catalog.computers.push_back (computer);

    for (const DetectedPosition & each : outData.link.positions)
    {
        Drive  drive;
        bool   isBuiltIn = each.position.kind == DrivePositionKind::BuiltIn;

        drive.id         = isBuiltIn ? kGoodDriveId : kSlowDriveId;
        drive.label      = isBuiltIn ? "Built-in" : "External";
        drive.kind       = each.kind;
        drive.isBuiltIn  = isBuiltIn;
        drive.computerId = kComputerId;
        drive.position   = each.position;
        drive.isDetected = true;
        drive.isEmulated = false;

        outData.catalog.drives.push_back (drive);
    }

    spare.id    = kSpareDriveId;
    spare.label = "Spare drive";
    spare.kind  = DriveKind::Apple525;

    outData.catalog.drives.push_back (spare);

    disk.id       = kDiskId;
    disk.label    = "Example disk";
    disk.isByName = true;

    outData.catalog.disks.push_back (disk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestExample::AddRun
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestExample::AddRun (std::chrono::sys_seconds time, DiagnosticRunKind kind, const char * driveId, Reports reports, Data & ioData)
{
    HRESULT        hr = S_OK;
    DiagnosticRun  run;



    run.id         = std::format ("example-run-{}", ioData.runs.size() + 1);
    run.kind       = kind;
    run.timestamp  = FormatTime (time);
    run.computerId = kComputerId;
    run.driveId    = driveId;
    run.status     = DiagnosticStatus::Complete;
    run.reports    = std::move (reports);

    for (DiagnosticReport & report : run.reports)
    {
        report.timestamp        = run.timestamp;
        report.drive.controller = DriveController::Iwm;

        hr = report.Validate();
        CHR (hr);
    }

    ioData.runs.push_back (std::move (run));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestExample::MakeReport
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticReport DriveTestExample::MakeReport (Byte testId, int drive, const std::string & summary)
{
    DiagnosticReport  report;



    report.testId      = testId;
    report.drive.slot  = DriveTestConnections::kDiskSlot;
    report.drive.drive = (Byte) drive;
    report.status      = DiagnosticStatus::Complete;
    report.summary     = summary;

    return report;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestExample::BuildSpeedReport
//
//  Twenty seconds of readings, which vary a little as a real drive's do.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestExample::BuildSpeedReport (int drive, double rpm, DiagnosticReport & outReport)
{
    static constexpr double  kChanges[] = { 0.0, 0.1, 0.0, -0.1, 0.05, -0.05 };
    constexpr int            kSeconds   = 20;
    constexpr int64_t        kMsPerRead = 1000;
    HRESULT                  hr         = S_OK;
    DriveTestPageModel       model;



    model.SetDriveMap (DriveTestConnections::kFirstDriveBit | DriveTestConnections::kSecondDriveBit);
    model.SelectIndex (drive - 1);
    model.SetSlot     (DriveTestConnections::kDiskSlot);
    model.Start();

    for (int second = 0; second <= kSeconds; second++)
    {
        model.AddReading (second * kMsPerRead, rpm + kChanges[(size_t) second % std::size (kChanges)]);
    }

    hr = BuildModelReport (model, DriveTestKind::Speed, outReport);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestExample::BuildReadWriteReport
//
//  One pass over the disk. The sectors that fail are on two tracks near the hub.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestExample::BuildReadWriteReport (int drive, int failedSectors, DiagnosticReport & outReport)
{
    constexpr int                                                kFirstFailedTrack = 29;
    constexpr int                                                kPerTrack         = 3;
    constexpr int                                                kSectorStep       = 4;
    HRESULT                                                      hr                = S_OK;
    DriveTestPageModel                                           model;
    std::array<VerifyResult, TrackVerifyTest::kSectorsPerTrack>  results;
    int                                                          failed            = 0;



    model.SetDriveMap       (DriveTestConnections::kFirstDriveBit | DriveTestConnections::kSecondDriveBit);
    model.SelectIndex       (drive - 1);
    model.SetSlot           (DriveTestConnections::kDiskSlot);
    model.SelectPassIndex   (0);
    model.SelectLeaveFormat (DriveTestKind::Verify, (int) VerifyLeaveFormat::None);
    model.StartVerify();

    for (int track = 0; track < TrackVerifyTest::kTrackCount; track++)
    {
        results.fill (VerifyResult::Pass);

        for (int index = 0; track >= kFirstFailedTrack && index < kPerTrack && failed < failedSectors; index++)
        {
            results[(size_t) (index * kSectorStep + 1)] = VerifyResult::BadDataChecksum;
            failed++;
        }

        model.AddTrackResults (1, track, results);
    }

    hr = BuildModelReport (model, DriveTestKind::Verify, outReport);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestExample::BuildModelReport
//
//  Ends the model's run and returns the report that is saved for it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestExample::BuildModelReport (DriveTestPageModel & model, DriveTestKind kind, DiagnosticReport & outReport)
{
    HRESULT          hr    = S_OK;
    CassoLinkStatus  status;
    DiagnosticRun    run;
    bool             isOne = false;



    status.error = CassoLinkHost::kErrorNone;
    model.Finish (S_OK, status);

    hr = DriveRunBuilder::Build (model, kind, FormatTime (std::chrono::sys_seconds()), run);
    CHR (hr);

    isOne = run.reports.size() == 1;
    CBRA (isOne);

    outReport = std::move (run.reports.front());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestExample::BuildStepperReport
//
//  Every read finds the position it was made at.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticReport DriveTestExample::BuildStepperReport (int drive)
{
    DiagnosticReport  report = MakeReport (StepperTest::kTestId, drive, StepperTest::GetHealthyText());
    StepperRun        run;



    StepperTest::InitRun (run);

    for (std::vector<StepResult> * results : { &run.tracks, &run.positions })
    {
        for (StepResult & result : *results)
        {
            result.isTested = true;
            result.fromAbove.fill (StepRead { true, kGoodFields, result.position });

            if (result.stage == StepperTest::kStageQuarters)
            {
                result.fromBelow.fill (StepRead { true, kGoodFields, result.position });
            }
        }
    }

    run.track0First = StepRead { true, kGoodFields, 0 };
    run.track0Last  = run.track0First;

    StepperTest::BuildResults (run, (Byte) report.status, report.drive.slot, report.drive.drive, report.results);

    return report;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestExample::BuildAlignmentReport
//
//  A centered head: halfway to a neighbor, half of the fields are the neighbor's.
//  Track 0 has no reads below it.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticReport DriveTestExample::BuildAlignmentReport (int drive)
{
    DiagnosticReport  report = MakeReport (AlignmentTest::kTestId, drive, "Alignment is good");
    AlignmentRun      run;
    AlignRead         read;
    int               away   = 0;



    AlignmentTest::InitRun (run);

    for (AlignTrack & track : run.tracks)
    {
        track.isTested = true;

        for (size_t offset = (track.track == 0) ? AlignmentTest::kAtTrack : 0; offset < AlignTrack::kOffsetCount; offset++)
        {
            away = (offset == AlignmentTest::kBelowHalfway || offset == AlignmentTest::kAboveHalfway) ? AlignmentTest::kFullFields / 2 : 0;
            read = AlignRead { true, 0, AlignmentTest::kFullFields - away, 0, 0, AlignmentTest::kFullFields };
            (offset > AlignmentTest::kAtTrack ? read.higherFields : read.lowerFields) = away;

            track.fromBelow[offset] = read;
            track.fromAbove[offset] = read;
        }
    }

    run.track0Last = AlignRead { true, 0, AlignmentTest::kFullFields, 0, 0, AlignmentTest::kFullFields };

    AlignmentTest::BuildResults (run, (Byte) report.status, report.drive.slot, report.drive.drive, report.results);

    return report;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestExample::BuildReadReport
//
//  A disk that reads except for a damaged spot across two tracks.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticReport DriveTestExample::BuildReadReport (int drive)
{
    static constexpr int  kUnreadable[] = { 6, 7 };
    static constexpr int  kWeak[]       = { 5, 8 };
    constexpr Byte        kAllReads     = ReadTest::kReads + ReadTest::kRetries;
    DiagnosticReport      report        = MakeReport (ReadTest::kTestId, drive, std::string());
    ReadTestData          data;
    size_t                at            = 0;



    data.status = report.status;
    data.slot   = report.drive.slot;
    data.drive  = report.drive.drive;
    data.classes.fill (ReadClass::Good);

    for (int track : { kDamagedTrack, kDamagedTrack + 1 })
    {
        for (int sector : kUnreadable)
        {
            at                = ReadTestData::GetIndex (track, sector);
            data.classes[at]  = ReadClass::Unreadable;
            data.failures[at] = kAllReads;
        }

        for (int sector : kWeak)
        {
            at                = ReadTestData::GetIndex (track, sector);
            data.classes[at]  = ReadClass::Weak;
            data.failures[at] = 1;
        }
    }

    report.summary = ReadTest::GetSummaryText (data.GetCounts());
    data.Encode (report.results);

    return report;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestExample::FormatTime
//
//  ISO 8601 in UTC, as DriveTestPageModel::FormatTimestamp has it.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestExample::FormatTime (std::chrono::sys_seconds time)
{
    return std::format ("{:%Y-%m-%dT%H:%M:%SZ}", time);
}





